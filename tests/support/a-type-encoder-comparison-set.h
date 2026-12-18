// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-comparison-set.h: the real-time engine's comparison and stress sets and the
// input range's edge (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md,
// Task 6; design docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md
// §5a and §6.1).
//
// Models:
//   - an input: segments of a sine (level in dBV RMS, frequency) or silence, phase-continuous
//     (sin(2π·f·n/fs) on the global sample index n), rendered at a rate; time in seconds, so the
//     sample count scales with the rate;
//   - a group: one input at one rate, with the band sets (configurations) it runs through;
//   - the input range's edge (design §5a): with the attenuator at its largest (A = 1), a sine of
//     peak P at f reaches the limiter drive g0·|H_lp·H_band·M|(f)·P; the edge at f is the level
//     where that equals the limiter table's top. A band's edge is the minimum over f in
//     [10 Hz, 0.49·fs] (a 0.2% grid); a band set's edge at f is its bands' minimum;
//   - the sets, per rate:
//     - tone bursts: 50 ms on, 25 ms off, at 100 Hz, 1, 5, 15 kHz and the octave points 20 Hz to
//       20.48 kHz (those below 0.49·fs), at −50, −30, −10, 0 and +9.5 dBV, through every band set
//       (stock, studio trick, all off, each band alone);
//     - stress, loud: 100 ms on, 50 ms off at the octave points, at +9.5, +15 and +20 dBV, through
//       each band alone and stock;
//     - stress, level steps: 200 ms at −50 dBV then 200 ms at +9.5 dBV, and the reverse, at 100 Hz,
//       1 and 10 kHz, stock;
//     - stress, toggles: silence and +9.5 dBV alternating every 1, 10 and 100 ms for 300 ms, at
//       1 and 15 kHz, stock;
//     - the edge: the sine edges of the range's first definition (design §5a, kept as the record),
//       per band alone at the band's edge frequency, 100 ms at edge − 0.5 dB; stock at the whole
//       encoder's edge frequency at its edge − 0.5 dB and at its edge + 0.5 dB. With the limiter
//       extension for iterates (operator, 2026-12-16) all of these run: the converged drive stays
//       inside the table. The range is now judged on the converged drive (design §5a restated: at
//       least +60 dBV), and its failure case is constructed: stock at the whole encoder's edge
//       frequency at +80 dBV (above every band's measured converged-drive edge, +65 to +76 dBV),
//       expected to record limiterDriveBeyondTable.
// Omits: the comparison itself (a-type-encoder-realtime-comparison.h); the fixture's own traces.

#include "primitives/a-type-encoder/a-type-encoder-filter-tables.h"
#include "primitives/a-type-encoder/a-type-encoder-summing-tables.h"
#include "primitives/a-type-encoder/gain-stage.h"
#include "primitives/a-type-encoder/limiter-tables.h"

#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::test_support::a_type_encoder_comparison {

namespace lab = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr std::array<double, 4> kComparisonRatesHz{44100.0, 48000.0, 96000.0, 192000.0};
using BandSet = std::array<bool, 4>;
inline constexpr BandSet kStock{true, true, true, true};

inline std::string bandSetName(const BandSet& on) {
    for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
        bool same = true;
        for (int b = 0; b < 4; ++b) same = same && gen::kLineConfigurationBandsOn[c][b] == on[static_cast<std::size_t>(b)];
        if (same) {
            static const char* const names[] = {"stock", "studio", "off", "band1", "band2", "band3", "band4"};
            return names[c];
        }
    }
    return "unconfigured";
}

inline BandSet alone(int band) {
    BandSet on{};
    on[static_cast<std::size_t>(band - 1)] = true;
    return on;
}

// A sine segment (levelDbv finite) or silence (levelDbv NaN).
struct Segment {
    double seconds;
    double levelDbv;
    double frequencyHz;
};

enum class Expectation { withinRange, beyondRangeFails };

struct Group {
    std::string name;
    double rateHz;
    std::vector<Segment> segments;
    std::vector<BandSet> bandSets;
    Expectation expectation = Expectation::withinRange;
    bool edgeCase = false;
};

inline std::vector<double> render(const std::vector<Segment>& segments, double rateHz) {
    std::vector<double> x;
    std::size_t n = 0;
    for (const Segment& s : segments) {
        const std::size_t count = static_cast<std::size_t>(std::llround(s.seconds * rateHz));
        const double peak = std::isfinite(s.levelDbv) ? std::sqrt(2.0) * std::pow(10.0, s.levelDbv / 20.0) : 0.0;
        for (std::size_t k = 0; k < count; ++k, ++n) {
            x.push_back(peak == 0.0 ? 0.0 : peak * std::sin(2.0 * kPi * s.frequencyHz * static_cast<double>(n) / rateHz));
        }
    }
    return x;
}

// The loudest segment's level and frequency (NaN level for silence only).
inline Segment loudest(const std::vector<Segment>& segments) {
    Segment out{0.0, std::numeric_limits<double>::quiet_NaN(), 0.0};
    for (const Segment& s : segments) {
        if (std::isfinite(s.levelDbv) && !(s.levelDbv <= out.levelDbv)) out = s;
    }
    return out;
}

// --- The input range's edge (design §5a) -------------------------------------------------------

inline const gen::RateFilterTables& filtersAt(double rateHz) {
    for (const gen::RateFilterTables& r : gen::kFilterTables) {
        if (r.sampleRateHz == rateHz) return r;
    }
    throw std::invalid_argument("comparison set: no generated filters at " + std::to_string(rateHz) + " Hz");
}

inline std::complex<double> response(const gen::DigitalFilterTable& f, double w) {
    const std::complex<double> z1 = std::exp(std::complex<double>(0.0, -w));
    std::complex<double> num = 0.0, den = 0.0, zk = 1.0;
    for (int i = 0; i <= f.order; ++i) {
        num += f.b[i] * zk;
        den += f.a[i] * zk;
        zk *= z1;
    }
    return num / den;
}

// The level (dBV RMS) at which a sine at f reaches the limiter table's top in this band, A = 1.
inline double edgeDbvAt(int band, double rateHz, double frequencyHz, const lab::LimiterTables& tables) {
    lab::GainStage g;
    g.prepare(band, rateHz, tables);
    const gen::RateFilterTables& r = filtersAt(rateHz);
    const double w = 2.0 * kPi * frequencyHz / rateHz;
    const double gain = g.g0() * std::abs(response(r.inputLowPass, w) * response(r.bandFilter[band - 1], w) *
                                         response(r.makeup[band - 1], w));
    const double peak = tables.band(band).drive.back() / gain;
    return 20.0 * std::log10(peak / std::sqrt(2.0));
}

inline double edgeDbvAt(const BandSet& on, double rateHz, double frequencyHz, const lab::LimiterTables& tables) {
    double edge = std::numeric_limits<double>::infinity();
    for (int b = 1; b <= 4; ++b) {
        if (on[static_cast<std::size_t>(b - 1)]) edge = std::fmin(edge, edgeDbvAt(b, rateHz, frequencyHz, tables));
    }
    return edge;
}

struct Edge {
    double levelDbv, frequencyHz;
};

inline Edge bandEdge(int band, double rateHz, const lab::LimiterTables& tables) {
    Edge e{std::numeric_limits<double>::infinity(), 0.0};
    for (double f = 10.0; f < 0.49 * rateHz; f *= 1.002) {
        const double level = edgeDbvAt(band, rateHz, f, tables);
        if (level < e.levelDbv) e = Edge{level, f};
    }
    return e;
}

inline Edge wholeEdge(double rateHz, const lab::LimiterTables& tables) {
    Edge e{std::numeric_limits<double>::infinity(), 0.0};
    for (int b = 1; b <= 4; ++b) {
        const Edge be = bandEdge(b, rateHz, tables);
        if (be.levelDbv < e.levelDbv) e = be;
    }
    return e;
}

// --- The sets ----------------------------------------------------------------------------------

inline std::vector<double> octavePoints(double rateHz) {
    std::vector<double> f;
    for (double v = 20.0; v <= 20480.0 && v < 0.49 * rateHz; v *= 2.0) f.push_back(v);
    return f;
}

inline std::string levelName(double dbv) {
    char s[32];
    std::snprintf(s, sizeof s, "%+.1f dBV", dbv);
    return s;
}

inline std::string groupName(const char* kind, double rateHz, double frequencyHz, const std::string& detail) {
    char s[96];
    std::snprintf(s, sizeof s, "%s %.1f kHz: %.0f Hz %s", kind, rateHz / 1000.0, frequencyHz, detail.c_str());
    return s;
}

inline std::vector<BandSet> everyBandSet() {
    std::vector<BandSet> sets;
    for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
        BandSet on{};
        for (int b = 0; b < 4; ++b) on[static_cast<std::size_t>(b)] = gen::kLineConfigurationBandsOn[c][b];
        sets.push_back(on);
    }
    return sets;
}

inline std::vector<Group> toneBursts(double rateHz) {
    std::vector<double> freqs{100.0, 1000.0, 5000.0, 15000.0};
    for (double f : octavePoints(rateHz)) freqs.push_back(f);
    std::vector<Group> out;
    for (double f : freqs) {
        for (double level : {-50.0, -30.0, -10.0, 0.0, 9.5}) {
            out.push_back(Group{groupName("tone", rateHz, f, levelName(level)), rateHz,
                                {{0.05, level, f}, {0.025, std::nan(""), f}}, everyBandSet()});
        }
    }
    return out;
}

inline std::vector<Group> loudStress(double rateHz) {
    std::vector<Group> out;
    for (double f : octavePoints(rateHz)) {
        for (double level : {9.5, 15.0, 20.0}) {
            out.push_back(Group{groupName("loud", rateHz, f, levelName(level)), rateHz,
                                {{0.1, level, f}, {0.05, std::nan(""), f}},
                                {alone(1), alone(2), alone(3), alone(4), kStock}});
        }
    }
    return out;
}

inline std::vector<Group> stepsAndToggles(double rateHz) {
    std::vector<Group> out;
    for (double f : {100.0, 1000.0, 10000.0}) {
        out.push_back(Group{groupName("step up", rateHz, f, "-50 to +9.5 dBV"), rateHz, {{0.2, -50.0, f}, {0.2, 9.5, f}}, {kStock}});
        out.push_back(Group{groupName("step down", rateHz, f, "+9.5 to -50 dBV"), rateHz, {{0.2, 9.5, f}, {0.2, -50.0, f}}, {kStock}});
    }
    for (double f : {1000.0, 15000.0}) {
        for (double interval : {0.001, 0.01, 0.1}) {
            std::vector<Segment> segs;
            for (double t = 0.0; t < 0.3 - 1e-12; t += 2.0 * interval) {
                segs.push_back({interval, std::nan(""), f});
                segs.push_back({interval, 9.5, f});
            }
            char d[48];
            std::snprintf(d, sizeof d, "silence/+9.5 dBV every %.0f ms", interval * 1000.0);
            out.push_back(Group{groupName("toggle", rateHz, f, d), rateHz, segs, {kStock}});
        }
    }
    return out;
}

// Above every band's measured converged-drive edge (design §5a: +65 to +76 dBV).
inline constexpr double kConvergedBeyondDbv = 80.0;

inline std::vector<Group> edgeCases(double rateHz, const lab::LimiterTables& tables) {
    std::vector<Group> out;
    for (int b = 1; b <= 4; ++b) {
        const Edge e = bandEdge(b, rateHz, tables);
        Group g{groupName("edge inside", rateHz, e.frequencyHz, "band" + std::to_string(b) + " " + levelName(e.levelDbv - 0.5)),
                rateHz, {{0.1, e.levelDbv - 0.5, e.frequencyHz}}, {alone(b)}};
        g.edgeCase = true;
        out.push_back(g);
    }
    const Edge w = wholeEdge(rateHz, tables);
    Group inside{groupName("edge inside", rateHz, w.frequencyHz, "stock " + levelName(w.levelDbv - 0.5)), rateHz,
                 {{0.1, w.levelDbv - 0.5, w.frequencyHz}}, {kStock}};
    inside.edgeCase = true;
    out.push_back(inside);
    Group beyond{groupName("edge beyond", rateHz, w.frequencyHz, "stock " + levelName(w.levelDbv + 0.5)), rateHz,
                 {{0.1, w.levelDbv + 0.5, w.frequencyHz}}, {kStock}};
    beyond.edgeCase = true;
    out.push_back(beyond);
    Group converged{groupName("converged beyond", rateHz, w.frequencyHz, "stock " + levelName(kConvergedBeyondDbv)), rateHz,
                    {{0.1, kConvergedBeyondDbv, w.frequencyHz}}, {kStock}, Expectation::beyondRangeFails, true};
    out.push_back(converged);
    return out;
}

}  // namespace acfx::test_support::a_type_encoder_comparison

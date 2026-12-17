#pragma once

// report-checks.h: the C1-C6 checks built from the runs' results (host-side tool code, not core
// code).
//
// Models: each fixture cell against acfx's value under the approved rules (validation-method.md;
//   README.md rows P9 and P10; plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md,
//   decisions 1, 2 and 4 and the operator's rulings of 2026-12-16):
//   - C1: pin 4 / pin 10 magnitude from each P10 job's accepted level, judged ±0.5 dB for stock,
//     studio trick and the direct path, reported for the band-n series; phase reported only; a job
//     with no accepted level (no agreeing pair, or an unsettled run) is a mismatch with its reason;
//   - C2: relDeg = arg(tp33 / pin 8) and argNOverDDeg = arg(N / D), N = T − D, T the variant's
//     pin 4 / pin 10 at its accepted level, D the all-off pin 4 / pin 10 at the same frequency and
//     level (an unsettled D run is a mismatch); ±3 deg stock, ±2 deg studio trick from 251.785 Hz;
//     nOverTDb reported; errors wrapped into (−180, 180];
//   - C5: the variant's C1 magnitude minus the direct path's, ±0.5 dB;
//   - C3: gain for every series, ±0.5 dB, and boost (variant gain minus the matched all-off gain)
//     where the fixture's boostValid holds; C4: gain, ±0.5 dB for stock and studio trick, the
//     direct path reported; an unsettled run is a mismatch, never dropped; each cell's note gives
//     the TypeScript baseline's Catmull-Rom figure for the same 20 cycles beside the scored one;
//   - C6: compareC6 on each rate's runs, as plausibility-c6.ts's toCheck;
//   - P9: a cell above the band limit at 48 kHz (band-limit-rule.h, the cut-off of its path and
//     configuration) is marked so; summarise() then reports it, not judges it.
//   With `sample` set (the determinism check), cells whose runs were not in the sample are left
//   out; otherwise a missing result throws.
// Omits: the text (report-writer.h).
// Reference: tools/a-type-encoder-research/src/plausibility-ac.ts, plausibility-settled.ts,
//   plausibility-c6.ts (cell ids, notes and tolerance lookups).

#include "a-type-encoder-scoring/band-limit-rule.h"
#include "a-type-encoder-scoring/c6-timing.h"
#include "a-type-encoder-scoring/cell-checks.h"
#include "a-type-encoder-scoring/run-execution.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <map>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

struct ScoringInputs {
    ReferenceFixtures fixtures;
    Fixture c2, c5;
    std::vector<Run> runs;
    std::vector<std::optional<RunResult>> results;
    // All-off small-signal renders at levels the all-off jobs did not reach, keyed (frequency, level).
    std::map<std::pair<double, double>, SmallSignalLevel> extraAllOff;
    FilterBandLimits limits48k;
    bool sample = false;
    // Runs left out because the engine cannot run them (--engine effect: rates the effect does
    // not support); their C6 cells are dropped, as for a sample run.
    bool runsLeftOut = false;
};

inline std::string fixed1(double v) {
    char b[64];
    std::snprintf(b, sizeof b, "%.1f", v);
    return b;
}

inline std::string fixed3(double v) {
    char b[64];
    std::snprintf(b, sizeof b, "%.3f", v);
    return b;
}

inline double degreesOf(std::complex<double> z) { return std::arg(z) * 180.0 / std::numbers::pi; }
inline double dbOf(std::complex<double> z) { return 20.0 * std::log10(std::abs(z)); }

namespace detail {

using SeriesKey = std::tuple<std::string, double, double, double>;  // variant/record, a, b, rate

class ResultIndex {
public:
    explicit ResultIndex(const ScoringInputs& in) : in_(in) {
        for (const Run& r : in.runs) {
            if (!in.results[r.index].has_value()) continue;
            if (r.kind == RunKind::smallSignal) small_[{r.variant, r.frequencyHz}] = r.index;
            if (r.kind == RunKind::settled) settled_[{r.criterion, r.variant, r.frequencyHz, r.levelDbv}] = r.index;
            if (r.kind == RunKind::c6Step) {
                c6_[{r.sampleRateHz == kScoringRateHz,
                     r.variant + " " + shortNumber(r.frequencyHz) + " Hz " + r.sequence + "/" + r.step}] = r.index;
            }
        }
    }

    const SmallSignalResult* small(const std::string& variant, double hz) const {
        return find<SmallSignalResult>(small_, std::make_pair(variant, hz), "P10 " + variant + " " + shortNumber(hz) + " Hz");
    }
    const SettledResult* settled(const std::string& criterion, const std::string& variant, double hz,
                                 double level) const {
        return find<SettledResult>(settled_, std::make_tuple(criterion, variant, hz, level),
                                   criterion + " " + variant + " " + shortNumber(hz) + " Hz " + shortNumber(level) + " dBV");
    }
    std::map<std::string, AcfxC6Run> c6Runs(bool at48k) const {
        std::map<std::string, AcfxC6Run> out;
        for (const auto& [key, index] : c6_) {
            if (key.first == at48k) out.emplace(key.second, std::get<C6RunResult>(*in_.results[index]).run);
        }
        return out;
    }

private:
    template <class T, class Map, class Key>
    const T* find(const Map& map, const Key& key, const std::string& name) const {
        const auto it = map.find(key);
        if (it == map.end()) {
            if (in_.sample) return nullptr;
            throw std::runtime_error("scoring report: no result for run " + name);
        }
        return &std::get<T>(*in_.results[it->second]);
    }

    const ScoringInputs& in_;
    std::map<std::pair<std::string, double>, std::size_t> small_;
    std::map<std::tuple<std::string, std::string, double, double>, std::size_t> settled_;
    std::map<std::pair<bool, std::string>, std::size_t> c6_;
};

inline const Tolerance* toleranceWithUnit(const Fixture& f, const std::string& unit) {
    for (const Tolerance& t : f.tolerances) {
        if (t.unit == unit) return &t;
    }
    return nullptr;
}

// A criterion's one tolerance, which must be in dB (C3, C4, C5).
inline double dbTolerance(const Fixture& f, const std::string& name) {
    if (f.tolerances.size() != 1) {
        throw std::runtime_error(name + ": expected one tolerance, found " + std::to_string(f.tolerances.size()));
    }
    if (f.tolerances[0].unit != "dB") {
        throw std::runtime_error(name + ": the tolerance's unit is " + f.tolerances[0].unit + ", not dB");
    }
    return plusMinus(&f.tolerances[0], name);
}

inline const FixtureSeries& seriesOf(const Fixture& f, const std::string& variant) {
    for (const FixtureSeries& s : f.series) {
        if (s.variant == variant) return s;
    }
    throw std::runtime_error(f.curve + " has no " + variant + " series");
}

inline CellCheck mismatch(const std::string& id, std::optional<double> fixture, std::optional<double> tol, bool above,
                          const std::string& reason) {
    return {id, std::nullopt, fixture, std::nullopt, tol, above, reason};
}

inline CellCheck compared(const std::string& id, double acfx, double fixture, std::optional<double> tol, bool above,
                          bool phase, const std::string& note) {
    const double e = acfx - fixture;
    return {id, acfx, fixture, phase ? wrapDegrees(e) : e, tol, above, note};
}

inline std::string levelNote(const SmallSignalResult& r) {
    return "small signal at " + shortNumber(*r.outcome.levelDbv) + " dBV";
}

}  // namespace detail

inline std::vector<CurveCheck> checkC1(const ScoringInputs& in) {
    const detail::ResultIndex idx(in);
    const Fixture& f = in.fixtures.c1;
    const double tol = plusMinus(detail::toleranceWithUnit(f, "dB"), "C1 magnitude");
    CurveCheck mag{"C1", "pin 4 / pin 10 magnitude", "dB", {}};
    CurveCheck phase{"C1", "pin 4 / pin 10 phase (reported only)", "deg", {}};
    for (const FixtureSeries& s : f.series) {
        const bool judged = s.variant == "stock" || s.variant == "studio-trick" || s.variant == "direct-path";
        const double cutoff = bandLimitCutoffHz(MeasuredPath::pin10ToPin4, bandsOnFor(s.variant), in.limits48k);
        const std::vector<double> hz = numbers(s, "hz"), m = numbers(s, "magnitudeDb"), p = numbers(s, "phaseDeg");
        for (std::size_t i = 0; i < hz.size(); ++i) {
            const SmallSignalResult* r = idx.small(s.variant, hz[i]);
            if (r == nullptr) continue;
            const std::string id = s.variant + " " + fixed1(hz[i]) + " Hz";
            const bool above = aboveBandLimit(hz[i], cutoff);
            const std::optional<double> t = judged ? std::optional<double>(tol) : std::nullopt;
            const std::string bandNote =
                judged ? "" : "internal correctness only; the fixture gives no tolerance for band-n series; ";
            if (!r->outcome.accepted) {
                mag.cells.push_back(detail::mismatch(id, m[i], t, above, bandNote + r->outcome.reason));
                phase.cells.push_back(detail::mismatch(id, p[i], std::nullopt, above, r->outcome.reason));
                continue;
            }
            const SmallSignalLevel& l = *r->outcome.measurement;
            mag.cells.push_back(detail::compared(id, l.magnitudeDb, m[i], t, above, false, bandNote + detail::levelNote(*r)));
            phase.cells.push_back(detail::compared(id, degreesOf(l.pin4 / l.pin10), p[i], std::nullopt, above, true,
                                                   "no tolerance (fixture); " + detail::levelNote(*r)));
        }
    }
    return {mag, phase};
}

// The all-off pin 4 / pin 10 transfer at (frequency, level), with its settling; none in a sample
// run when it was not rendered.
inline std::optional<SmallSignalLevel> allOffAt(const ScoringInputs& in, const SmallSignalResult* allOffJob, double hz,
                                                double level) {
    if (allOffJob != nullptr) {
        const auto it = allOffJob->levels.find(level);
        if (it != allOffJob->levels.end()) return it->second;
    }
    const auto it = in.extraAllOff.find({hz, level});
    if (it != in.extraAllOff.end()) return it->second;
    if (in.sample) return std::nullopt;
    throw std::runtime_error("scoring report: no all-off run at " + shortNumber(hz) + " Hz, " + shortNumber(level) + " dBV");
}

inline std::vector<CurveCheck> checkC2(const ScoringInputs& in) {
    const detail::ResultIndex idx(in);
    const Fixture& f = in.c2;
    const Tolerance* stock = nullptr;
    const Tolerance* studio = nullptr;
    for (const Tolerance& t : f.tolerances) {
        if (t.appliesTo.rfind("stock", 0) == 0) stock = &t;
        if (t.appliesTo.rfind("studio trick", 0) == 0) studio = &t;
    }
    const double stockTol = plusMinus(stock, "C2 stock"), studioTol = plusMinus(studio, "C2 studio trick");
    if (studio->appliesTo.find("251.785 Hz") == std::string::npos) {
        throw std::runtime_error("C2 studio-trick tolerance no longer starts at 251.785 Hz");
    }
    CurveCheck rel{"C2", "relDeg = arg(tp33 / pin 8)", "deg", {}};
    CurveCheck nd{"C2", "argNOverDDeg = arg(N / D) at pin 4", "deg", {}};
    CurveCheck nt{"C2", "nOverTDb (reported only)", "dB", {}};
    for (const std::string variant : {"stock", "studio-trick"}) {
        const FixtureSeries& s = detail::seriesOf(f, variant);
        const double cutoff = bandLimitCutoffHz(MeasuredPath::correctionTaps, bandsOnFor(variant), in.limits48k);
        const std::vector<double> hz = numbers(s, "hz"), relF = numbers(s, "relDeg"), ndF = numbers(s, "argNOverDDeg"),
                                  ntF = numbers(s, "nOverTDb");
        for (std::size_t i = 0; i < hz.size(); ++i) {
            const SmallSignalResult* r = idx.small(variant, hz[i]);
            if (r == nullptr) continue;
            const std::optional<double> tol = variant == std::string("stock") ? std::optional<double>(stockTol)
                                              : hz[i] >= 251.785 - 1e-6     ? std::optional<double>(studioTol)
                                                                            : std::nullopt;
            const std::string tolNote = tol.has_value() ? "" : "no tolerance at or below 200 Hz (studio trick); ";
            const std::string id = variant + " " + fixed1(hz[i]) + " Hz";
            const bool above = aboveBandLimit(hz[i], cutoff);
            if (!r->outcome.accepted) {
                rel.cells.push_back(detail::mismatch(id, relF[i], tol, above, tolNote + r->outcome.reason));
                nd.cells.push_back(detail::mismatch(id, ndF[i], tol, above, tolNote + r->outcome.reason));
                nt.cells.push_back(detail::mismatch(id, ntF[i], std::nullopt, above, r->outcome.reason));
                continue;
            }
            const SmallSignalLevel& t = *r->outcome.measurement;
            const double level = *r->outcome.levelDbv;
            rel.cells.push_back(detail::compared(id, degreesOf(t.tp33 / t.pin8), relF[i], tol, above, true,
                                                 tolNote + detail::levelNote(*r)));
            const std::optional<SmallSignalLevel> d = allOffAt(in, idx.small("direct-path", hz[i]), hz[i], level);
            if (!d.has_value()) continue;
            if (!d->settled) {
                const std::string reason = "the all-off run at " + shortNumber(level) + " dBV did not settle";
                nd.cells.push_back(detail::mismatch(id, ndF[i], tol, above, tolNote + reason));
                nt.cells.push_back(detail::mismatch(id, ntF[i], std::nullopt, above, reason));
                continue;
            }
            const std::complex<double> T = t.pin4 / t.pin10, D = d->pin4 / d->pin10, N = T - D;
            nd.cells.push_back(detail::compared(id, degreesOf(N / D), ndF[i], tol, above, true,
                                                tolNote + detail::levelNote(*r)));
            nt.cells.push_back(detail::compared(id, 20.0 * std::log10(std::abs(N) / std::abs(T)), ntF[i], std::nullopt,
                                                above, false, "context, no tolerance; " + detail::levelNote(*r)));
        }
    }
    return {rel, nd, nt};
}

inline std::vector<CurveCheck> checkC5(const ScoringInputs& in) {
    const detail::ResultIndex idx(in);
    const Fixture& f = in.c5;
    const double tol = detail::dbTolerance(f, "C5");
    const double cutoff = bandLimitCutoffHz(MeasuredPath::pin10ToPin4, bandsOnFor("stock"), in.limits48k);
    CurveCheck c{"C5", "boost (variant − direct path), small signal", "dB", {}};
    for (const std::string variant : {"stock", "studio-trick"}) {
        const FixtureSeries& s = detail::seriesOf(f, variant);
        const std::vector<double> hz = numbers(s, "hz"), b = numbers(s, "boostDb");
        for (std::size_t i = 0; i < hz.size(); ++i) {
            const SmallSignalResult* v = idx.small(variant, hz[i]);
            const SmallSignalResult* d = idx.small("direct-path", hz[i]);
            if (v == nullptr || d == nullptr) continue;
            const std::string id = variant + " " + fixed1(hz[i]) + " Hz";
            const bool above = aboveBandLimit(hz[i], cutoff);
            if (!v->outcome.accepted || !d->outcome.accepted) {
                c.cells.push_back(detail::mismatch(id, b[i], tol, above,
                                                   !v->outcome.accepted ? v->outcome.reason
                                                                        : "direct path: " + d->outcome.reason));
                continue;
            }
            c.cells.push_back(detail::compared(id, v->outcome.measurement->magnitudeDb - d->outcome.measurement->magnitudeDb,
                                               b[i], tol, above, false,
                                               detail::levelNote(*v) + ", direct path " + detail::levelNote(*d)));
        }
    }
    return {c};
}

}  // namespace acfx::tools::a_type_encoder_scoring

#include "a-type-encoder-scoring/report-checks-settled.h"

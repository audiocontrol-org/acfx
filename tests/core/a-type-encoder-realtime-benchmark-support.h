// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-realtime-benchmark-support.h: the real-time engine's measurement helpers, shared by
// its cost benchmark (a-type-encoder-realtime-benchmark-test.cpp) and its ceiling pin test
// (a-type-encoder-realtime-ceiling-test.cpp) (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 7; design
// docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md decisions 1, 4, 6
// and §4a).
//
// Models: measurements on one thread (run on an otherwise idle machine) of the whole four-band
//   stock encoder (RealtimeEncoder), as a share of one core (cost ÷ sample period; a block's
//   against 32 sample periods):
//   - the engine path from ACFX_REALTIME_ENGINE_PATH: scalar (the default), vector or automatic
//     (the AVX2 dispatch); the build from the target (ACFX_REALTIME_BUILD);
//   - timeEncoder: an input run 5 times, each from a fresh encoder through process() in blocks of
//     32, each block timed (steady_clock); a block's cost is the median of its 5 repeats (OS jitter
//     suppressed), and the raw maximum is kept beside it; the iterations from the first repeat;
//   - the real-time ceiling (operator, 2026-12-16, replacing the above-+15 dBV rule): the highest
//     input level, in 1 dB steps, at which every 32-sample block stays ≤ 100% of its budget (median
//     of 5), over sines at the octave points and the edge frequencies (edgeCases' frequencies),
//     each an onset from silence (50 ms of silence, then 100 ms of the sine), stock. Every level
//     from −40 to +70 dBV is scanned (review, 2026-12-16); the ceiling is the highest level from
//     which every lower level passes, and levels above it that pass again are reported. When −40
//     dBV itself fails the ceiling is at or below the floor. A level passes when every input's raw
//     worst block is within budget, or, for an input whose raw worst is not, its 5-repeat median
//     worst block is.
//   - measureConfirmedCeiling, the effect's ceiling (core effect plan Task 7, operator amendments
//     2026-12-17): the same definition, for one channel or a stereo instance, unlinked or linked
//     (the engine pair of a-type-encoder-stereo-pair.h, the same input on both channels, or the
//     second 10 dB lower for the linked rows' differing-level material (operator decision M-g,
//     2026-12-18), per sample alternating channels as the effect runs them, both inside each
//     block's timing window), with
//     every failing level confirmed by a 2-of-3 vote before it counts
//     (a-type-encoder-ceiling-search.h). measureCeiling itself, the engine's own recorded
//     ceilings, is unchanged.
// Omits: the gate and the guaranteed worst sample (the benchmark); the recorded ceilings and the
//   load check (the ceiling test).
// Reference: core/primitives/a-type-encoder/realtime-encoder.h, string-tables.h;
//   tests/support/a-type-encoder-comparison-set.h.

#include "primitives/a-type-encoder/realtime-encoder.h"
#include "support/a-type-encoder-comparison-set.h"
#include "core/a-type-encoder-ceiling-search.h"
#include "core/a-type-encoder-stereo-pair.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::test_support::a_type_encoder_realtime_benchmark {

namespace lab = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;
namespace cmp = acfx::test_support::a_type_encoder_comparison;
namespace sp = acfx::test_support::a_type_encoder_stereo_pair;
using Clock = std::chrono::steady_clock;

inline constexpr int kRepeats = 5;
inline constexpr std::size_t kBlock = 32;

// The engine path under measurement (ACFX_REALTIME_ENGINE_PATH; scalar when unset).
inline lab::RealtimeEnginePath enginePath() {
    const char* v = std::getenv("ACFX_REALTIME_ENGINE_PATH");
    const std::string s = v == nullptr ? "scalar" : v;
    if (s == "scalar") return lab::RealtimeEnginePath::scalar;
    if (s == "vector") return lab::RealtimeEnginePath::vector;
    if (s == "automatic") return lab::RealtimeEnginePath::automatic;
    throw std::invalid_argument("ACFX_REALTIME_ENGINE_PATH must be scalar, vector or automatic, not " + s);
}

inline const char* buildName() {
#ifdef ACFX_REALTIME_BUILD
    return ACFX_REALTIME_BUILD;
#else
    return "lab";
#endif
}

inline const lab::LimiterTables& sharedLimiterTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

inline const lab::StringTables& sharedStringTables() {
    static const lab::StringTables tables = [] {
        lab::StringTables t;
        t.build();
        return t;
    }();
    return tables;
}

inline double nsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::nano>(Clock::now() - start).count();
}

inline double median(std::array<double, kRepeats> v) {
    std::sort(v.begin(), v.end());
    return v[kRepeats / 2];
}

// One input's timing: Σ block medians, the worst block median, the raw maximum, the iterations.
struct InputCost {
    double totalNs = 0.0, worstBlockNs = 0.0, rawMaxBlockNs = 0.0;
    std::size_t samples = 0;
    std::int64_t iterations = 0, bandSamples = 0;
    int maxIterations = 0;
    bool ok = true;
};

// What is measured: one channel (the engine's process() over each block, as the engine's own
// ceiling), or a stereo instance, unlinked or linked: a-type-encoder-stereo-pair.h's pair, per
// sample alternating channels as the effect runs them, both inside each block's timing window,
// each engine writing its own taps (operator decision "re-measure both ways", 2026-12-17).
// The second channel's material: the same signal (secondChannelDb 0), or the same signal that many
// dB lower (the linked rows' differing-level material, operator decision M-g, 2026-12-18: −10 dB).
struct Layout {
    int channels = 1;
    bool linked = false;
    double secondChannelDb = 0.0;
};

namespace detail {

inline void addStats(InputCost& out, const lab::RealtimeEncoder& enc) {
    for (int band = 1; band <= 4; ++band) {
        const lab::RealtimeLoopStats& s = enc.compressor(band).stats();
        out.iterations += s.totalIterations;
        out.bandSamples += s.samples;
        out.maxIterations = std::max(out.maxIterations, s.maxIterations);
    }
}

// One repeat over every block, its block times into ns[b][r].
inline void timeRepeat(double rate, const std::vector<double>& pin10, Layout layout, int r, std::vector<std::array<double, kRepeats>>& ns,
                       InputCost& out) {
    const std::size_t blocks = ns.size();
    if (layout.channels == 1) {
        std::vector<double> tp33(pin10.size()), pin8(pin10.size()), pin4(pin10.size());
        lab::RealtimeEncoder enc;
        enc.prepare(rate, cmp::kStock, sharedLimiterTables(), sharedStringTables(), lab::RealtimeNewtonOptions{}, enginePath());
        for (std::size_t b = 0; b < blocks; ++b) {
            const std::size_t at = b * kBlock, len = std::min(kBlock, pin10.size() - at);
            const Clock::time_point start = Clock::now();
            const bool processed = enc.process(acfx::span<const double>(pin10.data() + at, len), acfx::span<double>(tp33.data() + at, len),
                                               acfx::span<double>(pin8.data() + at, len), acfx::span<double>(pin4.data() + at, len));
            ns[b][static_cast<std::size_t>(r)] = nsSince(start);
            out.ok = out.ok && processed;
        }
        out.ok = out.ok && enc.status().ok();
        if (r == 0) addStats(out, enc);
        return;
    }
    std::vector<lab::EncoderTaps> taps0(pin10.size()), taps1(pin10.size());
    // The second channel's input, built outside the timing; the same signal reads pin10 itself.
    std::vector<double> lower;
    if (layout.secondChannelDb != 0.0) {
        const double gain = std::pow(10.0, layout.secondChannelDb / 20.0);
        lower.reserve(pin10.size());
        for (double x : pin10) lower.push_back(x * gain);
    }
    const std::vector<double>& second = layout.secondChannelDb != 0.0 ? lower : pin10;
    const std::unique_ptr<sp::StereoPair> pair = std::make_unique<sp::StereoPair>();
    pair->prepare(rate, cmp::kStock, sharedLimiterTables(), sharedStringTables(), lab::RealtimeNewtonOptions{}, enginePath(), layout.linked);
    for (std::size_t b = 0; b < blocks; ++b) {
        const std::size_t at = b * kBlock, end = std::min(at + kBlock, pin10.size());
        const Clock::time_point start = Clock::now();
        for (std::size_t i = at; i < end; ++i) pair->step(pin10[i], second[i], taps0[i], taps1[i]);
        ns[b][static_cast<std::size_t>(r)] = nsSince(start);
    }
    out.ok = out.ok && pair->ok();
    if (r == 0) {
        addStats(out, pair->engine(0));
        addStats(out, pair->engine(1));
    }
}

}  // namespace detail

inline InputCost timeEncoder(double rate, const std::vector<double>& pin10, int repeats = kRepeats, Layout layout = {}) {
    const std::size_t blocks = (pin10.size() + kBlock - 1) / kBlock;
    std::vector<std::array<double, kRepeats>> ns(blocks);
    InputCost out;
    out.samples = pin10.size();
    for (int r = 0; r < repeats; ++r) detail::timeRepeat(rate, pin10, layout, r, ns, out);
    for (auto& b : ns) {
        for (int r = repeats; r < kRepeats; ++r) b[static_cast<std::size_t>(r)] = b[0];  // fewer repeats: the first's
        const double m = median(b);
        out.totalNs += m;
        out.worstBlockNs = std::max(out.worstBlockNs, m);
        out.rawMaxBlockNs = std::max(out.rawMaxBlockNs, *std::max_element(b.begin(), b.end()));
    }
    return out;
}


inline const char* pathName() {
    switch (enginePath()) {
        case lab::RealtimeEnginePath::scalar: return "scalar";
        case lab::RealtimeEnginePath::vector: return "vector";
        case lab::RealtimeEnginePath::automatic: return lab::vectorPathAvailable() ? "automatic (vector)" : "automatic (scalar)";
    }
    return "?";
}

struct Ceiling {
    double levelDbv = 0.0;
    std::string failingInput;   // the first input over budget at the level above the ceiling
    double failingShare = 0.0;  // its worst block median's share of the budget
    int passingAbove = 0;       // levels above the first failing one that pass again
    double highestPassingAbove = 0.0;
};

// Whether every block of every onset input at this level stays within budget (header); the first
// failing input and its share otherwise.
inline bool levelPasses(double rate, double levelDbv, std::string& failing, double& share, Layout layout = {}) {
    const double budget = kBlock * 1e9 / rate;
    std::set<double> freqs;
    for (double f : cmp::octavePoints(rate)) freqs.insert(f);
    for (const cmp::Group& g : cmp::edgeCases(rate, sharedLimiterTables())) freqs.insert(cmp::loudest(g.segments).frequencyHz);
    for (double f : freqs) {
        const std::vector<double> pin10 = cmp::render({{0.05, std::nan(""), f}, {0.1, levelDbv, f}}, rate);
        if (timeEncoder(rate, pin10, 1, layout).rawMaxBlockNs <= budget) continue;
        const InputCost c = timeEncoder(rate, pin10, kRepeats, layout);
        if (c.worstBlockNs <= budget) continue;
        failing = cmp::groupName("onset", rate, f, cmp::levelName(levelDbv));
        share = c.worstBlockNs / budget;
        return false;
    }
    return true;
}

// The search's floor and top (dBV).
inline constexpr double kCeilingFloorDbv = -40.0, kCeilingTopDbv = 70.0;

// The ceiling (header): every level from the floor to the top scanned in 1 dB steps; the ceiling is
// the highest level from which every lower level passes (−inf when the floor itself fails: at or
// below the floor, not pinned); the failing input is the first level's over it ("none" if every
// level passes). Levels above the ceiling that pass again are counted and the highest reported.
inline Ceiling measureCeiling(double rate) {
    Ceiling c{-std::numeric_limits<double>::infinity(), "none", 0.0};
    bool unbroken = true;
    for (double level = kCeilingFloorDbv; level <= kCeilingTopDbv; level += 1.0) {
        std::string failing;
        double share = 0.0;
        const bool passes = levelPasses(rate, level, failing, share);
        if (passes && unbroken) c.levelDbv = level;
        if (passes && !unbroken) {
            ++c.passingAbove;
            c.highestPassingAbove = level;
        }
        if (!passes && unbroken) {
            unbroken = false;
            c.failingInput = failing;
            c.failingShare = share;
        }
    }
    return c;
}

// The effect's ceiling (core effect plan Task 7, operator amendments 2026-12-17): measureCeiling's
// definition for 1 or 2 channels, with each level confirmed before it counts as failing
// (a-type-encoder-ceiling-search.h); every level that needed confirmation is logged with its vote
// (`log(level, verdict)`).
template <class Log>
Ceiling measureConfirmedCeiling(double rate, Layout layout, Log&& log) {
    namespace cs = acfx::test_support::a_type_encoder_ceiling_search;
    Ceiling c{-std::numeric_limits<double>::infinity(), "none", 0.0};
    bool firstFailure = true;
    const cs::ScanResult r = cs::scanCeiling(kCeilingFloorDbv, kCeilingTopDbv, [&](double level) {
        std::string failing;
        double share = 0.0;
        const cs::LevelVerdict v = cs::confirmLevel([&] {
            std::string f;
            double sh = 0.0;
            const bool passes = levelPasses(rate, level, f, sh, layout);
            if (!passes && failing.empty()) {
                failing = f;
                share = sh;
            }
            return passes;
        });
        if (v.confirmed()) log(level, v);
        if (!v.passes && firstFailure) {
            firstFailure = false;
            c.failingInput = failing;
            c.failingShare = share;
        }
        return v.passes;
    });
    c.levelDbv = r.ceilingDbv;
    c.passingAbove = r.passingAbove;
    c.highestPassingAbove = r.highestPassingAbove;
    return c;
}

inline std::string ceilingText(const Ceiling& c) {
    char t[160];
    if (std::isinf(c.levelDbv)) {
        std::snprintf(t, sizeof t, "at or below the floor (%+.0f dBV fails), not pinned", kCeilingFloorDbv);
    } else {
        std::snprintf(t, sizeof t, "%+.0f dBV", c.levelDbv);
    }
    std::string out = t;
    if (c.passingAbove > 0) {
        std::snprintf(t, sizeof t, "; %d level(s) above it pass again, the highest %+.0f dBV", c.passingAbove, c.highestPassingAbove);
        out += t;
    }
    return out;
}

}  // namespace acfx::test_support::a_type_encoder_realtime_benchmark

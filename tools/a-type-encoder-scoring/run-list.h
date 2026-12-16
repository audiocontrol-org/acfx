#pragma once

// run-list.h: every encoder run the C1-C6 scoring needs, and the order they are scheduled in
// (host-side tool code, not core code).
//
// Models: plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, Task 2, from the
//   vendored fixtures:
//   - P10 (decision 1): one small-signal job per C1 series and grid frequency (7 configurations ×
//     31 points); each job renders −80 and −90 dBV and moves down by the level rule
//     (small-signal.h) within the job; C2 and C5 read the same jobs;
//   - C3: one settled run per series row (stock, studio trick and the direct path = all off, each
//     8 frequencies × 71 levels); a variant's boost takes the all-off run at its frequency and
//     level, which is the direct-path series' own run;
//   - C4: one settled run per series row (3 configurations × 5 levels × 31 points);
//   - C6 (decision 4 (a)): one step run per fixture record, at 48 kHz and at 64 samples per cycle
//     (64 kHz for 1 kHz, 320 kHz for 5 kHz).
//   Each run carries its class (decision 5's benchmark classes), configuration, frequency, level or
//   step, rate, an estimated length in samples and an estimated cost. Length: P10 two renders to
//   the first stop the settling rule tries; C3/C4 one render to that stop; C6 6 s, all two samples
//   past the stop excluded. Cost: length × (bands on + 0.25) × the rate's samples, the 0.25
//   standing for the filters, summing and prepare of every run; it orders the runs (longest
//   first, ties by list index) and is the length the benchmark scales each class's measured cost
//   by (decision 5 (a)). It is a schedule estimate, not a measurement.
// Omits: running anything (run-execution.h); the report (report-checks.h).
// Reference: tools/a-type-encoder-research/src/plausibility-ac.ts, plausibility-settled.ts and
//   plausibility-c6.ts (which runs each check needs).

#include "a-type-encoder-scoring/fixtures.h"
#include "a-type-encoder-scoring/settling.h"
#include "a-type-encoder-scoring/small-signal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

enum class RunKind { smallSignal, settled, c6Step };

using BandsOnArray = std::array<bool, 4>;

// The configuration a fixture variant names (validation-method.md, "Configurations").
inline BandsOnArray bandsOnFor(const std::string& variant) {
    if (variant == "stock") return {true, true, true, true};
    if (variant == "studio-trick") return {false, false, true, true};
    if (variant == "direct-path" || variant == "all-off") return {false, false, false, false};
    if (variant == "band-1") return {true, false, false, false};
    if (variant == "band-2") return {false, true, false, false};
    if (variant == "band-3") return {false, false, true, false};
    if (variant == "band-4") return {false, false, false, true};
    throw std::invalid_argument("no configuration for fixture variant \"" + variant + "\"");
}

struct Run {
    std::size_t index;
    RunKind kind;
    std::string runClass;  // the benchmark class
    std::string criterion;  // C1 (P10 job), C3, C4, C6
    std::string variant;    // the fixture variant (direct-path for the all-off series)
    BandsOnArray bandsOn;
    double frequencyHz;
    double levelDbv;  // settled runs; P10's first level (−80); C6's starting level
    double toDbv;     // C6's level after the step; otherwise equal to levelDbv
    double sampleRateHz;
    std::string sequence;  // C6 only: e.g. "up20"
    std::string step;      // C6 only: "away" or "back"
    double estimatedSamples;
    double estimatedCost;
    std::string name() const;
};

inline std::string Run::name() const {
    if (kind == RunKind::smallSignal) {
        return "P10 " + variant + " " + shortNumber(frequencyHz) + " Hz";
    }
    if (kind == RunKind::c6Step) {
        return "C6 " + variant + " " + shortNumber(frequencyHz) + " Hz " + sequence + "/" + step + " @ " +
               shortNumber(sampleRateHz) + " Hz";
    }
    return criterion + " " + variant + " " + shortNumber(frequencyHz) + " Hz " + shortNumber(levelDbv) + " dBV";
}

inline int bandsOnCount(const BandsOnArray& on) {
    return static_cast<int>(on[0]) + static_cast<int>(on[1]) + static_cast<int>(on[2]) + static_cast<int>(on[3]);
}

// Samples to the first stop the settling rule tries at this frequency, plus the tail.
inline double firstStopSamples(double frequencyHz, double sampleRateHz) {
    const double stop = cycleBoundaryAtOrBefore(stopsFor(frequencyHz).front(), frequencyHz);
    return static_cast<double>(samplesNeededFor(stop, sampleRateHz));
}

inline constexpr double kC6StepSeconds = 2.0;
inline constexpr double kC6StopSeconds = 6.0;
inline constexpr double kScoringRateHz = 48000.0;

// The C6 render: two samples past the stop and two more (plausibility-c6.ts: floor(6·fs) + 4).
inline std::size_t c6RenderSamples(double sampleRateHz) {
    return static_cast<std::size_t>(std::floor(kC6StopSeconds * sampleRateHz)) + 4;
}

namespace detail {

inline std::string classFor(const std::string& criterion, const std::string& variant) {
    const std::string config = variant == "stock" ? "stock" : variant == "studio-trick" ? "studio trick" : "all off";
    return criterion + " " + config;
}

inline void finish(Run& r) {
    r.estimatedCost = r.estimatedSamples * (bandsOnCount(r.bandsOn) + 0.25);
}

}  // namespace detail

struct ReferenceFixtures {
    Fixture c1, c3, c4, c6;
};

inline ReferenceFixtures loadReferenceFixtures(const std::string& dir) {
    return {loadFixture(dir + "/C1.json"), loadFixture(dir + "/C3.json"), loadFixture(dir + "/C4.json"),
            loadFixture(dir + "/C6.json")};
}

inline std::vector<Run> buildRunList(const ReferenceFixtures& f) {
    std::vector<Run> runs;
    auto add = [&](Run r) {
        r.index = runs.size();
        detail::finish(r);
        runs.push_back(std::move(r));
    };
    for (const FixtureSeries& s : f.c1.series) {
        for (double hz : numbers(s, "hz")) {
            add({0, RunKind::smallSignal, "P10 rendered", "C1", s.variant, bandsOnFor(s.variant), hz,
                 kSmallSignalStartDbv, kSmallSignalStartDbv, kScoringRateHz, "", "",
                 2 * firstStopSamples(hz, kScoringRateHz), 0});
        }
    }
    for (const FixtureSeries& s : f.c3.series) {
        const double hz = coordinate(s, "frequencyHz");
        for (double level : numbers(s, "inputDbv")) {
            add({0, RunKind::settled, detail::classFor("C3", s.variant), "C3", s.variant, bandsOnFor(s.variant), hz,
                 level, level, kScoringRateHz, "", "", firstStopSamples(hz, kScoringRateHz), 0});
        }
    }
    for (const FixtureSeries& s : f.c4.series) {
        const double level = coordinate(s, "inputDbv");
        for (double hz : numbers(s, "hz")) {
            add({0, RunKind::settled, detail::classFor("C4", s.variant), "C4", s.variant, bandsOnFor(s.variant), hz,
                 level, level, kScoringRateHz, "", "", firstStopSamples(hz, kScoringRateHz), 0});
        }
    }
    // C6 at 48 kHz, then at 64 samples per cycle.
    for (int pass = 0; pass < 2; ++pass) {
        for (const FixtureSeries& s : f.c6.series) {
            const double hz = coordinate(s, "frequencyHz");
            const double rate = pass == 0 ? kScoringRateHz : 64.0 * hz;
            const std::vector<Cell> sequence = column(s, "sequence");
            const std::vector<Cell> step = column(s, "step");
            const std::vector<double> from = numbers(s, "fromDbv");
            const std::vector<double> to = numbers(s, "toDbv");
            for (std::size_t i = 0; i < s.rows.size(); ++i) {
                const std::string* seq = std::get_if<std::string>(&sequence[i]);
                const std::string* st = std::get_if<std::string>(&step[i]);
                if (seq == nullptr || st == nullptr) {
                    throw std::runtime_error("C6 fixture: series " + s.label + " row " + std::to_string(i) +
                                             " has no sequence or step");
                }
                add({0, RunKind::c6Step, "C6 at " + shortNumber(rate / 1000.0) + " kHz", "C6", s.variant,
                     bandsOnFor(s.variant), hz, from[i], to[i], rate, *seq, *st,
                     static_cast<double>(c6RenderSamples(rate)), 0});
            }
        }
    }
    return runs;
}

// The run order: estimated cost, longest first; ties by list index.
inline std::vector<std::size_t> longestFirstOrder(const std::vector<Run>& runs) {
    std::vector<std::size_t> order(runs.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return runs[a].estimatedCost > runs[b].estimatedCost;
    });
    return order;
}

// Every k-th run of the list (k ≥ 1), in list order: the determinism check's sample.
inline std::vector<std::size_t> everyKth(std::size_t count, std::size_t k) {
    if (k == 0) {
        throw std::invalid_argument("everyKth: the sample step must be at least 1");
    }
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < count; i += k) out.push_back(i);
    return out;
}

}  // namespace acfx::tools::a_type_encoder_scoring

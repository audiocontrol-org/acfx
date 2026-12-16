#pragma once

// small-signal.h: P10, the level rule for C1's rendered small-signal runs (host-side tool code,
// not core code). C2 reads its taps from the same runs and C5 is derived from C1's runs.
//
// Models: validation-method.md, "C1: small-signal frequency response", decided by the operator
//   as P10 (docs/a-type-encoder/research/README.md, row P10), with plan
//   docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, decision 1: each C1 grid
//   frequency is driven at −80 dBV; the run is accepted as small-signal only if the −90 dBV
//   run's magnitude agrees with it within 0.01 dB; otherwise the pair moves down 10 dB (−90
//   against −100), and so on; a frequency whose pairs never agree by −140 dBV (the last pair is
//   −130 against −140) is a mismatch with that reason. The level used is the upper level of the
//   agreeing pair, and its run is the one read. Each level is measured once; a level shared by
//   two pairs is not run twice.
// Omits:
//   - the measurement itself: the single-bin DFT of output against input over the 20 whole
//     cycles ending at the stop. It is not implemented here, pending an operator ruling: the
//     approved rule does not say how the 20 whole cycles are sampled when they are not a whole
//     number of samples (at 48 kHz, every C1 grid frequency but 20 Hz, 200 Hz, 2 kHz and 20 kHz),
//     and the plan's 1e-9 test tolerance rules out the leakage of a sample-grid window and the
//     interpolation error of C6's Catmull-Rom windows;
//   - an unsettled run: the approved rule says the measurement is taken after the C3/C4
//     settling rule holds, but not whether an unsettled run is a mismatch or moves the pair
//     down. It is refused here with an error naming the level, pending that ruling.
// Reference: none in the TypeScript scorer, which scores C1, C2 and C5 on the analog
//   smallSignal (src/plausibility-ac.ts); README.md's P10 row says the rule "has not yet been
//   exercised on a rendered run".

#include <cmath>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

inline constexpr double kSmallSignalStartDbv = -80.0;
inline constexpr double kSmallSignalStepDb = 10.0;
inline constexpr double kSmallSignalLowestDbv = -140.0;
inline constexpr double kSmallSignalAgreementDb = 0.01;

// One pair the rule compared: the upper level, the lower level and |magnitude difference|, dB.
struct LevelPair {
    double upperDbv;
    double lowerDbv;
    double differenceDb;
};

template <class Measurement>
struct SmallSignalOutcome {
    // True when a pair agreed; false is a mismatch with `reason`.
    bool accepted = false;
    // The level used (the upper level of the agreeing pair), when accepted.
    std::optional<double> levelDbv;
    // The run at the level used, when accepted.
    std::optional<Measurement> measurement;
    // Every pair compared, in order.
    std::vector<LevelPair> pairs;
    std::string reason;
};

// The level rule. measureAt(levelDbv) renders one run at that level and returns its
// measurement, which carries `magnitudeDb` (C1's pin 4 / pin 10 magnitude) and `settled`.
template <class Measurement, class MeasureAt>
SmallSignalOutcome<Measurement> applySmallSignalLevelRule(MeasureAt&& measureAt) {
    std::map<double, Measurement> runs;
    auto run = [&](double level) -> const Measurement& {
        const auto it = runs.find(level);
        if (it != runs.end()) {
            return it->second;
        }
        Measurement m = measureAt(level);
        if (!m.settled) {
            throw std::runtime_error("small-signal level rule: the run at " + std::to_string(level) +
                                     " dBV did not settle by the last stop; the approved rule (P10) does not say "
                                     "whether that is a mismatch or moves the pair down (operator ruling needed)");
        }
        if (!std::isfinite(m.magnitudeDb)) {
            throw std::runtime_error("small-signal level rule: the run at " + std::to_string(level) +
                                     " dBV has a non-finite magnitude");
        }
        return runs.emplace(level, std::move(m)).first->second;
    };
    SmallSignalOutcome<Measurement> out;
    for (double upper = kSmallSignalStartDbv; upper - kSmallSignalStepDb >= kSmallSignalLowestDbv;
         upper -= kSmallSignalStepDb) {
        const double lower = upper - kSmallSignalStepDb;
        const double difference = std::fabs(run(upper).magnitudeDb - run(lower).magnitudeDb);
        out.pairs.push_back({upper, lower, difference});
        if (difference <= kSmallSignalAgreementDb) {
            out.accepted = true;
            out.levelDbv = upper;
            out.measurement = run(upper);
            return out;
        }
    }
    out.reason = "small-signal mismatch: no pair of runs 10 dB apart agreed within 0.01 dB in magnitude by −140 dBV";
    return out;
}

}  // namespace acfx::tools::a_type_encoder_scoring

#pragma once

// band-limit-rule.h: P9, the band-limit rule at 44.1 and 48 kHz (host-side tool code, not core
// code).
//
// Models: validation-method.md, "Above the band limit at 44.1 and 48 kHz", decided by the
//   operator as P9 (docs/a-type-encoder/research/README.md, row P9: C1 and C2, extended to C3,
//   C4 and C5). At 44.1 and 48 kHz each check's cut-off is the lowest filter-share band limit
//   among the filter blocks on its measured path; a cell at or below the cut-off is judged, a
//   cell above it is reported, not judged. The paths:
//   - pin 10 to pin 4 (C1, every series; C3, C4 and C5): the input low-pass and the bands on in
//     the configuration;
//   - C2's correction taps and N/D at pin 4: the bands on only (the input low-pass is common to
//     both taps, and to N and D, and cancels).
//   At 88.2 and 96 kHz there is no band limit and every cell is judged. Plan
//   docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, decision 2, applies the
//   rule to every summary; at 48 kHz it gives 12.20 kHz (input low-pass) for C1, C3, C4 and C5,
//   13.00 kHz (band 2) for C2 stock and 13.67 kHz (band 4) for C2's studio trick.
// Omits: the limits themselves. They are the caller's, from the lab's generated
//   kBandLimit48kHz (plan A, Task 2); this header includes nothing from the lab. No 44.1 kHz
//   limits are generated (plan A generates 48, 64 and 320 kHz tables), so a 44.1 kHz caller has
//   none to pass. C6 is not covered by P9 (it runs at 1 and 5 kHz, below every limit).
// Reference: the TypeScript scorer takes the input low-pass limit for C3 and C4
//   (scripts/plausibility.ts, bandLimitHz(inputLowPass(), 48000, 0.1, 1)) and scores C1, C2 and
//   C5 in the analog domain, where the rule does not arise.

#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace acfx::tools::a_type_encoder_scoring {

// The filter-share band limits (0.1 dB / 1 deg) of the filter blocks at one rate, Hz.
struct FilterBandLimits {
    double inputLowPassHz;
    std::array<double, 4> bandHz;
};

using BandsOn = std::array<bool, 4>;

enum class MeasuredPath {
    // pin 10 to pin 4: C1, C3, C4, C5.
    pin10ToPin4,
    // C2: tp33 against pin 8, and N against D at pin 4; the input low-pass cancels.
    correctionTaps,
};

// Whether the rule applies at this rate: 44.1 and 48 kHz yes; 88.2 and 96 kHz no (every cell
// judged). Any other rate is outside validation-method.md's statement and is an error.
inline bool bandLimitRuleApplies(double sampleRateHz) {
    if (sampleRateHz == 44100.0 || sampleRateHz == 48000.0) {
        return true;
    }
    if (sampleRateHz == 88200.0 || sampleRateHz == 96000.0) {
        return false;
    }
    throw std::invalid_argument("bandLimitRuleApplies: validation-method.md states the band-limit rule for 44.1, "
                                "48, 88.2 and 96 kHz only, not " + std::to_string(sampleRateHz) + " Hz");
}

// The cut-off: the lowest filter-share band limit among the filter blocks on the path.
inline double bandLimitCutoffHz(MeasuredPath path, const BandsOn& bandsOn, const FilterBandLimits& limits) {
    double cutoff = std::numeric_limits<double>::infinity();
    if (path == MeasuredPath::pin10ToPin4) {
        cutoff = limits.inputLowPassHz;
    }
    for (std::size_t b = 0; b < bandsOn.size(); ++b) {
        if (bandsOn[b] && limits.bandHz[b] < cutoff) {
            cutoff = limits.bandHz[b];
        }
    }
    if (!std::isfinite(cutoff) || cutoff <= 0) {
        throw std::invalid_argument("bandLimitCutoffHz: no filter block with a finite, positive band limit on the "
                                    "measured path (C2 with every band off has no correction path)");
    }
    return cutoff;
}

// Above the cut-off: reported, not judged.
inline bool aboveBandLimit(double frequencyHz, double cutoffHz) {
    return frequencyHz > cutoffHz;
}

}  // namespace acfx::tools::a_type_encoder_scoring

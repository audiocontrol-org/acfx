// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-level-match.h: the A-type encoder's level-match tracker (design record
// docs/superpowers/specs, level match; plan 2026-12-19-a-type-encoder-level-match, Task 2).
//
// Models: the gain that brings the dry signal to the encoded signal's loudness, so that switching
//   NR out does not change the level. The dry signal and the encoded signal are each measured
//   by a short-term loudness meter (3 s, K-weighted, 100 ms hops: primitives/metering). At the end of
//   a hop, when both readings are at or above -70 LUFS, the target becomes
//   clamp(L_wet - L_dry, -12, +12) dB; otherwise it holds. The gain g moves toward the target
//   per sample: by at most 1 dB per second while the dry signal is audible, and by a one-pole of
//   20 ms when it is not. Both land exactly on the target. A channel whose encoded signal is
//   not measured (failed this block) adds zero to both sums for that sample (the dry channel is not
//   pushed, so its weighting filter does not advance; the wet channel is pushed a zero), so the two
//   sums stay comparable.
// Omits: the switch's 20 ms ramp, the NR in/out decision and the meter feed (the effect's);
//   channel weighting (all 1).
// Real-time: measure, measureDryOnly, endSample and the accessors are noexcept and allocate
//   nothing; one pow per sample while g is moving, none while it is still. prepare may throw.

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "primitives/metering/short-term-loudness.h"

namespace acfx::a_type_encoder_effect {

inline constexpr double kLevelMatchLimitDb = 12.0;
inline constexpr double kLevelMatchGateLufs = -70.0;
inline constexpr double kLevelMatchSlewDbPerSecond = 1.0;
inline constexpr double kLevelMatchFollowSeconds = 0.02;

class LevelMatch {
public:
    // Clears the meters and sets g and the target to 0 dB. Throws std::invalid_argument for a
    // channel count outside 1..2 or a rate that is not positive.
    void prepare(double sampleRate, int channels) {
        if (channels < 1 || channels > 2)
            throw std::invalid_argument("LevelMatch: channel count must be 1 or 2");
        if (!(sampleRate > 0.0))
            throw std::invalid_argument("LevelMatch: sample rate must be positive");
        dry_.prepare(sampleRate, channels);
        wet_.prepare(sampleRate, channels);
        slewStepDb_ = kLevelMatchSlewDbPerSecond / sampleRate;
        followCoefficient_ = 1.0 - std::exp(-1.0 / (kLevelMatchFollowSeconds * sampleRate));
        gainDb_ = 0.0;
        targetDb_ = 0.0;
        gainLinear_ = 1.0;
    }

    // Keeps g, the target and the meters' history (the host's reset is not a new signal).
    void reset() noexcept {}

    void measure(int channel, double dry, double wet) noexcept {
        dry_.push(channel, dry);
        wet_.push(channel, wet);
    }

    // For a channel whose encoded signal is not measured this sample: neither meter hears it.
    // The dry sample is accepted for call-site symmetry with measure() and is not used.
    void measureDryOnly(int channel, double /*dry*/) noexcept {
        wet_.push(channel, 0.0);
    }

    void endSample(bool dryAudible) noexcept {
        dry_.endSample();
        wet_.endSample();
        if (dry_.hopEnded() && dry_.hasReading() && wet_.hasReading()) {
            const double dryLufs = dry_.lufs();
            const double wetLufs = wet_.lufs();
            if (dryLufs >= kLevelMatchGateLufs && wetLufs >= kLevelMatchGateLufs)
                targetDb_ = std::clamp(wetLufs - dryLufs, -kLevelMatchLimitDb, kLevelMatchLimitDb);
        }
        const double gap = targetDb_ - gainDb_;
        if (gap == 0.0) return;
        double next;
        if (dryAudible) {
            next = std::abs(gap) <= slewStepDb_ ? targetDb_ : gainDb_ + std::copysign(slewStepDb_, gap);
        } else {
            next = gainDb_ + followCoefficient_ * gap;
            if (std::abs(targetDb_ - next) <= kSnapDb) next = targetDb_;
        }
        gainDb_ = next;
        gainLinear_ = std::pow(10.0, gainDb_ / 20.0);
    }

    double gainDb() const noexcept { return gainDb_; }
    double gainLinear() const noexcept { return gainLinear_; }
    double targetDb() const noexcept { return targetDb_; }

    // Calls fn(double) on every state value: both meters', then g, the target and g's linear value.
    template <class Fn>
    void visitState(Fn&& fn) const {
        dry_.visitState(fn);
        wet_.visitState(fn);
        fn(gainDb_);
        fn(targetDb_);
        fn(gainLinear_);
    }

private:
    static constexpr double kSnapDb = 1e-9;  // the one-pole's asymptote lands on the target

    metering::ShortTermLoudness<2> dry_;
    metering::ShortTermLoudness<2> wet_;
    double slewStepDb_ = kLevelMatchSlewDbPerSecond / 48000.0;
    double followCoefficient_ = 0.0;
    double gainDb_ = 0.0;
    double targetDb_ = 0.0;
    double gainLinear_ = 1.0;
};

}  // namespace acfx::a_type_encoder_effect

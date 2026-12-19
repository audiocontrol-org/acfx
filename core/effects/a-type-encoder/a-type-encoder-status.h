// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-status.h: the A-type encoder effect's status (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.3, §5, §8).
//
// Models:
//   - reference: true only when the latched configuration has every control with a reference
//     position at it, link independent, bypass off, a band combination of the hardware-reference
//     class (today only all on), and nothing ramping or crossfading (§4.3);
//   - the real-time warning (§5, R4, R5): FS = 20·log10(0.3) − R + G dBV at pin 10 against the
//     pinned ceiling C of this build, rate, path and channel count (the stereo row when two
//     channels run, operator amendment to R5, 2026-12-17): warning when FS > C − 6 dB, within
//     otherwise, unmeasured when no ceiling is pinned;
//   - the sticky failure flag (§8): the first failure's SolveStatus (its sampleIndex counted from
//     that channel's last restore or prepare) and its channel, until cleared or reset; counters of
//     failures, resets (restores at a block boundary) and rescues;
//   - the channel-mismatch flag: a block with a channel count other than the prepared one;
//   - isHardwareReferenceMask: whether a band combination is of the hardware-reference class
//     (the generated line-configuration table).
// Omits: how they are computed (a-type-encoder-effect.h).

#include "primitives/a-type-encoder/a-type-encoder-summing-table-types.h"
#include "primitives/a-type-encoder/solve-status.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace acfx::a_type_encoder_effect {

enum class RealtimeWarning { within, warning, unmeasured };

inline constexpr double kRealtimeWarningMarginDb = 6.0;

inline RealtimeWarning realtimeWarningFor(double fullScaleDbv, double ceilingDbv) noexcept {
    if (!(ceilingDbv == ceilingDbv)) return RealtimeWarning::unmeasured;  // NaN: none pinned
    return fullScaleDbv > ceilingDbv - kRealtimeWarningMarginDb ? RealtimeWarning::warning : RealtimeWarning::within;
}

// True when the band combination is a line configuration of the hardware-reference class.
inline bool isHardwareReferenceMask(const std::array<bool, 4>& mask) noexcept {
    namespace gen = acfx::a_type_encoder::generated;
    for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
        bool same = true;
        for (std::size_t b = 0; b < 4; ++b) same = same && gen::kLineConfigurationBandsOn[c][b] == mask[b];
        if (same) return gen::kLineConfigurationClasses[c] == gen::LineConfigurationClass::hardwareReference;
    }
    return false;
}

struct EffectStatus {
    bool reference = false;
    RealtimeWarning realtime = RealtimeWarning::unmeasured;
    double fullScaleDbv = std::numeric_limits<double>::quiet_NaN();
    double ceilingDbv = std::numeric_limits<double>::quiet_NaN();
    bool vectorPath = false;
    // The build identity the ceilings were looked up for (x86_64, x86_64_v3), nullptr for none.
    const char* build = nullptr;
    bool failed = false;
    int failedChannel = -1;
    // The first failure's record; its sampleIndex counts from the channel's last restore (or
    // prepare), not from the start of the stream.
    acfx::a_type_encoder::SolveStatus failure{};
    std::int64_t failures = 0, resets = 0, rescues = 0;
    // A block whose channel count differed from the prepared one (sticky until clearFailure).
    bool channelMismatch = false;
    int mismatchedChannels = 0;
    std::int64_t channelMismatches = 0;
};

}  // namespace acfx::a_type_encoder_effect

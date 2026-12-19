// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// gain-link.h: the A-type panel's Input/Output gain link (plugin panel plan
// docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 5).
//
// Models: with the link on, moving one of the two gain knobs (the leader) moves the other (the
//   follower) by the opposite amount, so the level out of the plugin stays matched as the level
//   into the encoder changes. Panel only: the DSP has no notion of the link.
// Omits: the knobs, the host parameter writes and the link switch (the editor's). No JUCE.

namespace acfx::plugin {

enum class GainLinkLeader { input, output };

inline constexpr double kGainLimitDb = 24.0;  // the Input and Output gain range: [-24, +24] dB

struct GainLinkResult {
    double inputDb;
    double outputDb;
    bool clamped;  // the follower hit a rail
};

// The leader moves to `leaderTargetDb` (clamped to its range); the follower moves by the opposite
// of the leader's actual change, clamped to [-24, +24]; `clamped` is true when the follower hit a
// rail (it could not follow all the way).
inline GainLinkResult applyGainLink(double inputDb, double outputDb, GainLinkLeader leader,
                                    double leaderTargetDb) noexcept {
    const auto clampGain = [](double v) noexcept {
        return v < -kGainLimitDb ? -kGainLimitDb : v > kGainLimitDb ? kGainLimitDb : v;
    };
    const double leaderOld = leader == GainLinkLeader::input ? inputDb : outputDb;
    const double followerOld = leader == GainLinkLeader::input ? outputDb : inputDb;
    const double leaderNew = clampGain(leaderTargetDb);
    const double wanted = followerOld - (leaderNew - leaderOld);
    const double followerNew = clampGain(wanted);
    const bool clamped = followerNew != wanted;
    return leader == GainLinkLeader::input ? GainLinkResult{leaderNew, followerNew, clamped}
                                           : GainLinkResult{followerNew, leaderNew, clamped};
}

}  // namespace acfx::plugin

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-stereo-pair.h: two real-time engines run as the core effect runs a stereo
// instance, for the stereo ceiling measurement (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7, operator decision
// "re-measure both ways", 2026-12-17; design §5, §7).
//
// Models: per sample, channel 0 then channel 1 (processSample each), as the effect's sample loop
//   does. Unlinked, the engines are independent. Linked (the effect's link fully on, decision 6,
//   R7), before its sample each channel takes the other's committed control voltage of the previous
//   sample on every band (setLinkedControlVolts), and after both samples each commits its own
//   (bandControlVolts), the one-sample lag; at prepare the committed voltages are the rest's, as
//   the effect's setLink takes them. Each engine writes its own taps. At reference positions this
//   is the effect's work, less its gains, ramps and float conversion, and its output is the
//   effect's (a-type-encoder-stereo-pair-test.cpp).
// Omits: the link crossfade (a link switched in or out over 20 ms), failure handling, timing.

#include "primitives/a-type-encoder/realtime-encoder.h"

#include <array>
#include <cstddef>

namespace acfx::test_support::a_type_encoder_stereo_pair {

namespace eng = acfx::a_type_encoder;

class StereoPair {
public:
    void prepare(double rateHz, const std::array<bool, 4>& bandsOn, const eng::LimiterTables& limiterTables,
                 const eng::StringTables& stringTables, const eng::RealtimeNewtonOptions& options, eng::RealtimeEnginePath path,
                 bool linked) {
        linked_ = linked;
        for (std::size_t ch = 0; ch < 2; ++ch) {
            engines_[ch].prepare(rateHz, bandsOn, limiterTables, stringTables, options, path);
            commit(ch);
        }
    }

    // One sample on both channels, channel 0 first.
    void step(double x0, double x1, eng::EncoderTaps& t0, eng::EncoderTaps& t1) noexcept {
        run(0, x0, t0);
        run(1, x1, t1);
        if (linked_) {
            commit(0);
            commit(1);
        }
    }

    eng::RealtimeEncoder& engine(std::size_t ch) noexcept { return engines_[ch]; }
    bool ok() const noexcept { return engines_[0].status().ok() && engines_[1].status().ok(); }

private:
    void run(std::size_t ch, double x, eng::EncoderTaps& t) noexcept {
        if (linked_)
            for (int b = 1; b <= 4; ++b) (void)engines_[ch].setLinkedControlVolts(b, lastVc_[1 - ch][static_cast<std::size_t>(b - 1)]);
        t = engines_[ch].processSample(x);
    }
    void commit(std::size_t ch) noexcept {
        for (int b = 1; b <= 4; ++b) lastVc_[ch][static_cast<std::size_t>(b - 1)] = engines_[ch].bandControlVolts(b);
    }

    std::array<eng::RealtimeEncoder, 2> engines_{};
    std::array<std::array<double, 4>, 2> lastVc_{};
    bool linked_ = false;
};

}  // namespace acfx::test_support::a_type_encoder_stereo_pair

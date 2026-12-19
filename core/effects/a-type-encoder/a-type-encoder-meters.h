// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-meters.h: the A-type encoder effect's per-block meter frame and its accumulation
// (plugin panel plan docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 2).
//
// Models: one MeterFrame per processed block, pushed by the audio thread into the effect's
//   MeterRing (a FrameRing, primitives/metering/frame-ring.h) and drained by a reader (the
//   plugin's panel):
//   - levels: per channel, a running peak and sum of squares of the input before Input gain (x),
//     of the card level (x·g_in, the reference-level meter's input) and of the written output;
//     the frame takes the peak as the maximum over channels and each sum of squares from the
//     louder channel (the larger sum). The level is AES17 (a-type-encoder-calibration.h: a
//     full-scale sine is 0 dBFS RMS): 10·log10(2·sum/samples) dBFS;
//   - band compression: per band, how hard the band's compressor is working, 1 − the attenuator
//     factor at the band's effective control voltage (its own, or its linked one when higher:
//     RealtimeEncoder::bandAttenuatorFactor), read once per channel at the block's end: 0 at rest
//     or on quiet material (the band passes at full enhancement), rising as the compressor clamps,
//     1 clamped hard. Clamped to [0, 1]; the maximum over channels (the more compressed one); 0 for
//     a band that is off, and a channel whose factor is not a number (a failed engine, before its
//     restore) adds nothing;
//   - the status bits after the block: reference, the real-time warning, the failure flag and its
//     channel (-1 when none), and the channel-mismatch flag (EffectStatus, a-type-encoder-status.h);
//   - Level match (plan 2026-12-19-a-type-encoder-level-match): the gain applied to the NR-out side
//     at the block's last sample, in dB (0 while the factor is 1), whether Level match is on
//     (latched), and whether the gain is held at the ±48 dB limit with the measured gap beyond it
//     (Level match on and settled, LevelMatch::atLimit); the effect fills them after frame() or
//     emptyFrame().
// Omits: the effect's loop (a-type-encoder-effect.h) and any ballistics or dB conversion (the reader's).
// Real-time: every member is noexcept and allocates, locks and throws nothing; per sample, a
//   peak and a sum of squares per measured signal; band compression once per block.

#include "effects/a-type-encoder/a-type-encoder-status.h"
#include "primitives/metering/frame-ring.h"

#include <array>
#include <cmath>
#include <cstddef>

namespace acfx::a_type_encoder_effect {

struct MeterFrame {
    int samples;                        // samples this block covers
    float inputPeak;                    // max |x| over channels, before Input gain
    double inputSumSquares;             // sum of x^2, louder channel, before Input gain
    float outputPeak;                   // after Output gain (what the block writes)
    double outputSumSquares;
    double cardSumSquares;              // (x * inputGain)^2, louder channel: the ref-level meter's input
    std::array<float, 4> bandCompression;  // 0..1 per band, max over channels; 0 for a band that is off
    bool reference;                     // EffectStatus::reference after the block
    RealtimeWarning warning;
    bool failed;
    bool channelMismatch;
    int failedChannel;                  // EffectStatus::failedChannel after the block: -1 when none
    float levelMatchDb;                 // the NR-out side's applied gain at the block's end: 0 at unity
    bool levelMatchOn;                  // Level match on (latched)
    bool levelMatchClamped;             // the applied gain held at the ±48 dB limit, the gap beyond it
};

inline constexpr std::size_t kMeterRingCapacity = 1024;
using MeterRing = FrameRing<MeterFrame, kMeterRingCapacity>;

// One block's accumulation, for up to two channels: begin(), then input() and output() per channel
// per sample, then bandFactor() per channel per band, then frame().
class MeterAccumulator {
public:
    void begin() noexcept {
        channels_ = {};
        compression_ = {};
    }

    // x: the channel's input sample before Input gain; xIn: x·g_in (the card level).
    void input(int ch, double x, double xIn) noexcept {
        Channel& c = channels_[static_cast<std::size_t>(ch)];
        const double a = std::fabs(x);
        if (a > c.inputPeak) c.inputPeak = a;
        c.inputSum += x * x;
        c.cardSum += xIn * xIn;
    }

    // y: the sample the block writes.
    void output(int ch, float y) noexcept {
        Channel& c = channels_[static_cast<std::size_t>(ch)];
        const double v = static_cast<double>(y);
        const double a = std::fabs(v);
        if (a > c.outputPeak) c.outputPeak = a;
        c.outputSum += v * v;
    }

    // A channel's attenuator factor for band b (0-3); `on`: the band is summed. Accumulates the
    // compression, 1 − the factor clamped to [0, 1]; a factor that is not a number adds nothing.
    void bandFactor(std::size_t b, bool on, double factor) noexcept {
        if (!on || !(factor == factor)) return;
        const double clamped = factor < 0.0 ? 0.0 : factor > 1.0 ? 1.0 : factor;
        const double compression = 1.0 - clamped;
        if (compression > compression_[b]) compression_[b] = compression;
    }

    MeterFrame frame(int samples, int channels, const EffectStatus& s) const noexcept {
        MeterFrame f = emptyFrame(samples, s);
        double inPeak = 0.0, outPeak = 0.0;
        for (int ch = 0; ch < channels; ++ch) {
            const Channel& c = channels_[static_cast<std::size_t>(ch)];
            if (c.inputPeak > inPeak) inPeak = c.inputPeak;
            if (c.outputPeak > outPeak) outPeak = c.outputPeak;
            if (c.inputSum > f.inputSumSquares) f.inputSumSquares = c.inputSum;
            if (c.cardSum > f.cardSumSquares) f.cardSumSquares = c.cardSum;
            if (c.outputSum > f.outputSumSquares) f.outputSumSquares = c.outputSum;
        }
        f.inputPeak = static_cast<float>(inPeak);
        f.outputPeak = static_cast<float>(outPeak);
        for (std::size_t b = 0; b < 4; ++b) f.bandCompression[b] = static_cast<float>(compression_[b]);
        return f;
    }

    // A frame with no levels and no band compression, the status bits from s (the channel-mismatch
    // block, which runs nothing).
    static MeterFrame emptyFrame(int samples, const EffectStatus& s) noexcept {
        MeterFrame f{};
        f.samples = samples;
        f.reference = s.reference;
        f.warning = s.realtime;
        f.failed = s.failed;
        f.channelMismatch = s.channelMismatch;
        f.failedChannel = s.failed ? s.failedChannel : -1;
        return f;
    }

private:
    struct Channel {
        double inputPeak = 0.0, inputSum = 0.0, cardSum = 0.0, outputPeak = 0.0, outputSum = 0.0;
    };
    std::array<Channel, 2> channels_{};
    std::array<double, 4> compression_{};
};

}  // namespace acfx::a_type_encoder_effect

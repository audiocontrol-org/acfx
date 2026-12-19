// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// meter-display.h: the A-type panel's meter logic (plugin panel plan
// docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 5).
//
// Models: the frames the panel drains from the effect's meter ring each tick, combined into one
//   reading (AES17 dBFS: a full-scale sine is 0 dBFS RMS, level = 10·log10(2·sumSquares/samples),
//   peak = 20·log10(peak)); VU ballistics over a level in dB; the reference-level meter's reading.
// Omits: drawing, the ring's draining and the timer (the editor's). No JUCE.

#include "dsp/span.h"
#include "effects/a-type-encoder/a-type-encoder-meters.h"

#include <array>

namespace acfx::plugin {

struct MeterReading {
    double inputDbfs;       // AES17 RMS before Input gain
    double outputDbfs;      // AES17 RMS of the written output
    double inputPeakDbfs;
    double outputPeakDbfs;
    double cardDbfs;        // AES17 RMS of the card level (x·g_in)
    std::array<double, 4> bandActivity;  // 0..1 per band, max over the frames
    bool reference;
    a_type_encoder_effect::RealtimeWarning warning;
    bool failed;
    int failedChannel;      // the failed channel (0-based), -1 when none
    bool channelMismatch;
    int frames;            // frames combined; 0: nothing arrived, every level is -infinity
};

// Combines every drained frame since the last tick: peaks by max, levels by sum of squares over
// total samples (AES17 dBFS RMS), band activity by max, status from the newest (last) frame.
// frames == 0 means nothing arrived (the reading's levels are -infinity, its status the idle one).
MeterReading combineFrames(span<const a_type_encoder_effect::MeterFrame> frames);

// VU ballistics over a level in dB (dB in, dB out): the standard VU response, modelled as a
// critically damped second-order system, y'' + (2/tau)·y' + y/tau^2 = x/tau^2, stepped exactly
// (closed form, so the response does not depend on the tick length) with the input held over each
// step. tau = 45.19 ms puts 99% of a step at 300 ms (1 - (1 + t/tau)·e^(-t/tau) = 0.99 at
// t/tau = 6.638); a critically damped response never overshoots (the VU allows 1.5%).
// The level is clamped below at kFloorDb (a -infinity level, silence, falls towards the floor).
// The state starts at the floor.
class VuBallistics {
public:
    static constexpr double kFloorDb = -120.0;
    static constexpr double kStepTimeSeconds = 0.300;  // 99% of a step
    // 99% point of the critically damped step, in units of tau: the root of (1+u)·e^-u = 0.01.
    static constexpr double kNinetyNinePercentTau = 6.638352;
    static constexpr double kTauSeconds = kStepTimeSeconds / kNinetyNinePercentTau;

    // Advances by dtSeconds (>= 0) with the input held at levelDb; returns the new reading.
    double step(double levelDb, double dtSeconds) noexcept;
    double value() const noexcept { return y_; }

private:
    double y_ = kFloorDb;
    double v_ = 0.0;  // dy/dt, dB per second
};

// The reference-level meter's reading in VU-style dB: the card level minus the Reference level, so
// 0 when the card level equals the Reference level.
double refMeterReading(double cardDbfs, double referenceDbfs) noexcept;

}  // namespace acfx::plugin

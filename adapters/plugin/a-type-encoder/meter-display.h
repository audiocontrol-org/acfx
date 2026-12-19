// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// meter-display.h: the A-type panel's meter logic (plugin panel plan
// docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 5).
//
// Models: the frames the panel drains from the effect's meter ring each tick, combined into one
//   reading (AES17 dBFS: a full-scale sine is 0 dBFS RMS, level = 10·log10(2·sumSquares/samples),
//   peak = 20·log10(peak)); VU ballistics (on amplitude) over a level in dB; the reference-level meter's reading.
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
    std::array<double, 4> bandCompression;  // 0..1 per band, max over the frames
    bool reference;
    a_type_encoder_effect::RealtimeWarning warning;
    bool failed;
    int failedChannel;      // the failed channel (0-based), -1 when none
    bool channelMismatch;
    float levelMatchDb;     // Level match's applied NR-out gain, dB (0 at unity), from the newest frame
    bool levelMatchOn;      // Level match on, from the newest frame
    bool levelMatchClamped; // the gain held at the ±48 dB limit, the gap beyond it, from the newest frame
    int frames;            // frames combined; 0: nothing arrived, every level is -infinity
};

// Combines every drained frame since the last tick: peaks by max, levels by sum of squares over
// total samples (AES17 dBFS RMS), band compression by max, status and Level match's gain and state
// from the newest (last) frame. frames == 0 means nothing arrived (the reading's levels are
// -infinity, its status the idle one, Level match off at 0 dB).
MeterReading combineFrames(span<const a_type_encoder_effect::MeterFrame> frames);

// VU ballistics over a level in dB (dB in, dB out). A VU needle follows voltage, so the response
// runs on linear amplitude, a = 10^(dB/20), and the reading is 20·log10(a): the standard VU
// response, modelled as a critically damped second-order system, a'' + (2/tau)·a' + a/tau^2 =
// x/tau^2, stepped exactly (closed form, so the response does not depend on the tick length) with
// the input amplitude held over each step. tau = 45.19 ms puts 99% of a step's amplitude at
// 300 ms (1 - (1 + t/tau)·e^(-t/tau) = 0.99 at t/tau = 6.638); a critically damped response never
// overshoots (the VU allows 1.5%). From silence a tone at 0 VU leaves the -20 mark in about
// 24 ms; when it stops the needle passes -20 after about 176 ms.
// Silence (a -infinity level) is amplitude 0; the reading is clamped below at kFloorDb. The state
// starts at silence.
class VuBallistics {
public:
    static constexpr double kFloorDb = -120.0;
    static constexpr double kStepTimeSeconds = 0.300;  // 99% of a step
    // 99% point of the critically damped step, in units of tau: the root of (1+u)·e^-u = 0.01.
    static constexpr double kNinetyNinePercentTau = 6.638352;
    static constexpr double kTauSeconds = kStepTimeSeconds / kNinetyNinePercentTau;

    // Advances by dtSeconds (>= 0) with the input held at levelDb; returns the new reading (dB).
    double step(double levelDb, double dtSeconds) noexcept;
    double value() const noexcept;  // the reading, dB, never below kFloorDb

private:
    double a_ = 0.0;  // amplitude (linear)
    double v_ = 0.0;  // da/dt, per second
};

// The reference-level meter's reading in VU-style dB: the card level minus the Reference level, so
// 0 when the card level equals the Reference level.
double refMeterReading(double cardDbfs, double referenceDbfs) noexcept;

}  // namespace acfx::plugin

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-calibration.h: the A-type encoder effect's level mapping (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5, R3;
// docs/a-type-encoder/research/calibration.md, "The proposed plugin default").
//
// Models, in double:
//   - a sine at L dBFS RMS (AES17: a full-scale sine is 0 dBFS RMS, so a sine of peak sample value
//     A is at 20·log10(A) dBFS) stands for 0.300 × 10^((L − L_ref)/20) V RMS at pin 10. A linear
//     factor on samples therefore carries it: pin 10 = k(L_ref)·x with
//     k(L_ref) = √2 · 0.300 · 10^(−L_ref/20) volts per unit (the √2 the sine's peak over its RMS);
//   - the input sample times the Input gain, then k: pin 10 = (x·g_in)·k; the output pin 4 / k
//     times the Output gain (R3: the same factor, so the card's own gain shows);
//   - full scale: FS = 20·log10(0.300) − R + G dBV RMS at pin 10 (−10.46 − R + G, design §5), for
//     Reference R and Input gain G in dB.
//   - dB to a linear factor, 10^(dB/20) (exactly 1 at 0 dB).
// Omits: the ramps (a-type-encoder-configuration.h); the real-time warning's ceiling
//   (a-type-encoder-status.h).

#include <cmath>

namespace acfx::a_type_encoder_effect {

// The pin-10 RMS voltage of a sine at the Reference level (Dolby Level, calibration.md).
inline constexpr double kDolbyLevelVoltsRms = 0.300;

inline double decibelsToFactor(double db) noexcept {
    return std::pow(10.0, db / 20.0);
}

// Volts at pin 10 per input unit, for Reference refDbfs (dBFS RMS).
inline double voltsPerUnit(double refDbfs) noexcept {
    return std::sqrt(2.0) * kDolbyLevelVoltsRms * std::pow(10.0, -refDbfs / 20.0);
}

// Full scale at pin 10, dBV RMS, for Reference refDbfs and Input gain inputDb.
inline double fullScaleDbv(double refDbfs, double inputDb) noexcept {
    return 20.0 * std::log10(kDolbyLevelVoltsRms) - refDbfs + inputDb;
}

}  // namespace acfx::a_type_encoder_effect

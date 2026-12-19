// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-effect-mix.h: the A-type encoder effect's output mix, NR in against NR out (core
// effect design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §6, §8;
// level match plan 2026-12-19-a-type-encoder-level-match, Task 3).
//
// Models, per channel per sample, with wet the bypass crossfade (1 NR in, 0 NR out) and f the
//   factor Level match applies to the dry (NR-out) side:
//   - a channel that ran: processed at wet = 1, f·x at wet = 0, wet·processed + (1 − wet)·f·x
//     between. The encoded side is never scaled (operator choice A);
//   - a failed channel (§8, operator 2026-12-17): the wet part silenced, the dry part kept,
//     (1 − wet)·f·x, so with bypass fully on the output is exactly f·x;
//   - f = 1 + m·(g − 1), with m the Level match switch's ramp (0 off, 1 on) and g the tracker's
//     linear gain: exactly 1 when m = 0 or g = 1.
//   When f is exactly 1, each mix evaluates the expression it had before Level match, unchanged
//   (no ×1 folded into it: some targets contract these expressions), so the output is
//   bit-identical with Level match off.
// Omits: the gain's measurement and motion (a-type-encoder-level-match.h).
// Real-time: noexcept, no allocation.

namespace acfx::a_type_encoder_effect {

inline double levelMatchFactor(double m, double gainLinear) noexcept { return m == 0.0 ? 1.0 : 1.0 + m * (gainLinear - 1.0); }

inline double mixOutput(double wet, double processed, double x, double f) noexcept {
    if (f == 1.0) return wet == 1.0 ? processed : wet == 0.0 ? x : wet * processed + (1.0 - wet) * x;
    return wet == 1.0 ? processed : wet == 0.0 ? f * x : wet * processed + (1.0 - wet) * f * x;
}

inline double dryOnly(double wet, double x, double f) noexcept {
    if (f == 1.0) return wet == 0.0 ? x : (1.0 - wet) * x;
    return wet == 0.0 ? f * x : (1.0 - wet) * f * x;
}

}  // namespace acfx::a_type_encoder_effect

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// subnormal-flush.h: the real-time engine's flush of subnormal values (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4, operator amendment
// 2026-12-17).
//
// Models: a value whose magnitude is below the smallest normal double (DBL_MIN, about 2.2e-308)
//   becomes a zero of its own sign (v·0). Zero and −0 map to themselves, and every normal value,
//   infinities and NaN pass unchanged, so wherever no subnormal arises the engine is bit for bit
//   what it was. Branch-free, so the compiler vectorizes it over the state arrays. Portable: no
//   FTZ/DAZ mode bits, so every adapter and the CLI get the same behaviour.
// Why: with nothing driving them, the engine's linear filters decay into subnormals (bands 3 and 4
//   after about 11 s of silence at 48 kHz, band 1 after about 25 s), which costs time on most
//   CPUs.
// Omits: the exact lab, which keeps its own arithmetic (it never calls this).

#include <cmath>
#include <limits>

namespace acfx::a_type_encoder {

inline void flushSubnormal(double& v) noexcept {
    v = std::fabs(v) < std::numeric_limits<double>::min() ? v * 0.0 : v;
}

template <class Array>
inline void flushSubnormals(Array& values) noexcept {
    for (double& v : values) flushSubnormal(v);
}

}  // namespace acfx::a_type_encoder

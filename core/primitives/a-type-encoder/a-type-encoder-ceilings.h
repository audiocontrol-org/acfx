// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-ceilings.h: the real-time engine's pinned real-time ceilings, per build, rate and
// path (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7;
// design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5).
//
// Models: a ceiling is the loudest input level (dBV RMS at pin 10) at which every block stays
//   within its real-time budget, for one channel or for a stereo instance (two channels, the same
//   input, run per sample alternating channels as the effect runs them), unlinked or linked
//   (operator amendments to R5, 2026-12-17), as the benchmark's ceiling run measures it on a named
//   build, each failing level confirmed by a 2-of-3 vote before it counts (operator, 2026-12-17).
//   The effect reads the row for its channel count and Stereo link setting (mono rows are
//   unlinked); nothing measures at run time.
// The build identity: a-type-encoder-build-identity.h derives ACFX_A_TYPE_ENCODER_BUILD from the
//   compiler's own macros, only for the measured flags (operator decisions, 2026-12-17); none
//   elsewhere, where real time reads "unmeasured". It names the compiled build; the engine path
//   (scalar or AVX2) is still chosen at run time.
// Written by: the effect benchmark's "write the effect's ceilings" run
//   (tests/core/a-type-encoder-effect-benchmark-test.cpp), per build (the shipping-flag targets
//   x86_64 and x86_64_v3) and path, between the markers below; each row's comment names the
//   machine, the load and the date. kAtOrBelowFloor: the search's floor (−40 dBV) itself fails, so
//   real time always warns there.
// Omits: any build or platform the run has not measured: there the lookup finds nothing and the
//   effect reports real time as unmeasured (design §5), never as a pass.

#include "primitives/a-type-encoder/a-type-encoder-build-identity.h"

#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace acfx::a_type_encoder {

struct RealtimeCeiling {
    const char* build;
    double sampleRateHz;
    bool vectorPath;
    int channels;  // 1 (mono) or 2 (a stereo instance)
    bool linked;   // the Stereo link (false for mono)
    double ceilingDbv;
};

inline constexpr double kAtOrBelowFloor = -std::numeric_limits<double>::infinity();

// clang-format off
inline constexpr std::array<RealtimeCeiling, 84> kRealtimeCeilings{{
// BEGIN PINNED CEILINGS
    {"x86_64", 176400.0, false, 1, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.40, 2026-12-17
    {"x86_64", 176400.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.13, 2026-12-17
    {"x86_64", 176400.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.07, 2026-12-17
    {"x86_64", 176400.0, true, 1, false, -28.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.42, 2026-12-17
    {"x86_64", 176400.0, true, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.26, 2026-12-17
    {"x86_64", 176400.0, true, 2, true, kAtOrBelowFloor},  // same-signal floor (load 1.33, 2026-12-17), differing-level floor (load 1.48, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64", 192000.0, false, 1, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.43, 2026-12-17
    {"x86_64", 192000.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.39, 2026-12-17
    {"x86_64", 192000.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.04, 2026-12-17
    {"x86_64", 192000.0, true, 1, false, -28.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.30, 2026-12-17
    {"x86_64", 192000.0, true, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.28, 2026-12-17
    {"x86_64", 192000.0, true, 2, true, kAtOrBelowFloor},  // same-signal floor (load 1.38, 2026-12-17), differing-level floor (load 1.41, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64", 44100.0, false, 1, false, 36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 0.38, 2026-12-17
    {"x86_64", 44100.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.49, 2026-12-17
    {"x86_64", 44100.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.25, 2026-12-17
    {"x86_64", 44100.0, true, 1, false, 42.0},  // AMD Ryzen 3 3100 4-Core Processor, load 0.76, 2026-12-17
    {"x86_64", 44100.0, true, 2, false, 32.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.47, 2026-12-17
    {"x86_64", 44100.0, true, 2, true, 34.0},  // same-signal +34 dBV (load 1.35, 2026-12-17), differing-level +37 dBV (load 1.49, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64", 48000.0, false, 1, false, 32.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.27, 2026-12-17
    {"x86_64", 48000.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.44, 2026-12-17
    {"x86_64", 48000.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.13, 2026-12-17
    {"x86_64", 48000.0, true, 1, false, 38.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.30, 2026-12-17
    {"x86_64", 48000.0, true, 2, false, 29.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.26, 2026-12-17
    {"x86_64", 48000.0, true, 2, true, 33.0},  // same-signal +33 dBV (load 1.45, 2026-12-17), differing-level +33 dBV (load 1.42, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64", 64000.0, false, 1, false, -40.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.38, 2026-12-17
    {"x86_64", 64000.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.37, 2026-12-17
    {"x86_64", 64000.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.28, 2026-12-17
    {"x86_64", 64000.0, true, 1, false, 34.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.11, 2026-12-17
    {"x86_64", 64000.0, true, 2, false, -37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.25, 2026-12-17
    {"x86_64", 64000.0, true, 2, true, -32.0},  // same-signal -32 dBV (load 1.26, 2026-12-17), differing-level -19 dBV (load 0.30, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64", 88200.0, false, 1, false, -38.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.29, 2026-12-17
    {"x86_64", 88200.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.49, 2026-12-17
    {"x86_64", 88200.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.20, 2026-12-17
    {"x86_64", 88200.0, true, 1, false, 37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.44, 2026-12-17
    {"x86_64", 88200.0, true, 2, false, -36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.36, 2026-12-17
    {"x86_64", 88200.0, true, 2, true, -36.0},  // same-signal -36 dBV (load 1.41, 2026-12-17), differing-level -34 dBV (load 1.00, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64", 96000.0, false, 1, false, -38.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.34, 2026-12-17
    {"x86_64", 96000.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.08, 2026-12-17
    {"x86_64", 96000.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.16, 2026-12-17
    {"x86_64", 96000.0, true, 1, false, 38.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.40, 2026-12-17
    {"x86_64", 96000.0, true, 2, false, -36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.36, 2026-12-17
    {"x86_64", 96000.0, true, 2, true, -36.0},  // same-signal -36 dBV (load 1.49, 2026-12-17), differing-level -35 dBV (load 1.31, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64_v3", 176400.0, false, 1, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.12, 2026-12-17
    {"x86_64_v3", 176400.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.48, 2026-12-17
    {"x86_64_v3", 176400.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.48, 2026-12-17
    {"x86_64_v3", 176400.0, true, 1, false, -27.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.49, 2026-12-17
    {"x86_64_v3", 176400.0, true, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.29, 2026-12-17
    {"x86_64_v3", 176400.0, true, 2, true, kAtOrBelowFloor},  // same-signal floor (load 1.48, 2026-12-17), differing-level floor (load 1.43, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64_v3", 192000.0, false, 1, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.12, 2026-12-17
    {"x86_64_v3", 192000.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.42, 2026-12-17
    {"x86_64_v3", 192000.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.07, 2026-12-17
    {"x86_64_v3", 192000.0, true, 1, false, -29.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.47, 2026-12-17
    {"x86_64_v3", 192000.0, true, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.27, 2026-12-17
    {"x86_64_v3", 192000.0, true, 2, true, kAtOrBelowFloor},  // same-signal floor (load 1.40, 2026-12-17), differing-level: not measured (same-signal already at the floor, so the pinned figure cannot change; operator decision 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64_v3", 44100.0, false, 1, false, 37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.41, 2026-12-17
    {"x86_64_v3", 44100.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.41, 2026-12-17
    {"x86_64_v3", 44100.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.30, 2026-12-17
    {"x86_64_v3", 44100.0, true, 1, false, 41.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.49, 2026-12-17
    {"x86_64_v3", 44100.0, true, 2, false, 32.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.28, 2026-12-17
    {"x86_64_v3", 44100.0, true, 2, true, -28.0},  // same-signal -28 dBV (load 1.31, 2026-12-17), differing-level +37 dBV (load 1.45, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64_v3", 48000.0, false, 1, false, 33.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.15, 2026-12-17
    {"x86_64_v3", 48000.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.19, 2026-12-17
    {"x86_64_v3", 48000.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.16, 2026-12-17
    {"x86_64_v3", 48000.0, true, 1, false, 38.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.26, 2026-12-17
    {"x86_64_v3", 48000.0, true, 2, false, 29.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.27, 2026-12-17
    {"x86_64_v3", 48000.0, true, 2, true, 32.0},  // same-signal +32 dBV (load 1.18, 2026-12-17), differing-level +33 dBV (load 1.44, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64_v3", 64000.0, false, 1, false, -31.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.35, 2026-12-17
    {"x86_64_v3", 64000.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.28, 2026-12-17
    {"x86_64_v3", 64000.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.16, 2026-12-17
    {"x86_64_v3", 64000.0, true, 1, false, 34.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.38, 2026-12-17
    {"x86_64_v3", 64000.0, true, 2, false, -35.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.41, 2026-12-17
    {"x86_64_v3", 64000.0, true, 2, true, -32.0},  // same-signal -32 dBV (load 1.12, 2026-12-17), differing-level -19 dBV (load 1.46, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64_v3", 88200.0, false, 1, false, -37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.19, 2026-12-17
    {"x86_64_v3", 88200.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.13, 2026-12-17
    {"x86_64_v3", 88200.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.14, 2026-12-17
    {"x86_64_v3", 88200.0, true, 1, false, 36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.29, 2026-12-17
    {"x86_64_v3", 88200.0, true, 2, false, -36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.49, 2026-12-17
    {"x86_64_v3", 88200.0, true, 2, true, -36.0},  // same-signal -36 dBV (load 1.22, 2026-12-17), differing-level -34 dBV (load 1.48, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
    {"x86_64_v3", 96000.0, false, 1, false, -36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.48, 2026-12-17
    {"x86_64_v3", 96000.0, false, 2, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.43, 2026-12-17
    {"x86_64_v3", 96000.0, false, 2, true, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.36, 2026-12-17
    {"x86_64_v3", 96000.0, true, 1, false, 37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.33, 2026-12-17
    {"x86_64_v3", 96000.0, true, 2, false, -36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.34, 2026-12-17
    {"x86_64_v3", 96000.0, true, 2, true, -36.0},  // same-signal -36 dBV (load 1.47, 2026-12-17), differing-level -35 dBV (load 1.46, 2026-12-18); AMD Ryzen 3 3100 4-Core Processor
// END PINNED CEILINGS
}};
// clang-format on

// This build's name, or null when the build names none (then nothing is measured for it).
inline const char* thisBuild() noexcept {
#ifdef ACFX_A_TYPE_ENCODER_BUILD
    return ACFX_A_TYPE_ENCODER_BUILD;
#else
    return nullptr;
#endif
}

// The pinned ceiling for a named build at a rate, path, channel count and link; quiet NaN when none
// is pinned.
inline double realtimeCeilingDbv(const char* build, double sampleRateHz, bool vectorPath, int channels, bool linked) noexcept {
    if (build == nullptr) return std::numeric_limits<double>::quiet_NaN();
    for (const RealtimeCeiling& c : kRealtimeCeilings) {
        if (std::strcmp(c.build, build) == 0 && c.sampleRateHz == sampleRateHz && c.vectorPath == vectorPath && c.channels == channels &&
            c.linked == linked)
            return c.ceilingDbv;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

// The pinned ceiling for this build.
inline double realtimeCeilingDbv(double sampleRateHz, bool vectorPath, int channels, bool linked) noexcept {
    return realtimeCeilingDbv(thisBuild(), sampleRateHz, vectorPath, channels, linked);
}

}  // namespace acfx::a_type_encoder

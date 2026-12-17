#pragma once

// a-type-encoder-ceilings.h: the real-time engine's pinned real-time ceilings, per build, rate and
// path (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7;
// design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5).
//
// Models: a ceiling is the loudest input level (dBV RMS at pin 10) at which every block of one
//   channel stays within its real-time budget, as the benchmark's ceiling run measures it on a
//   named build (ACFX_A_TYPE_ENCODER_BUILD, set by the build that the run measured). The effect
//   reads it; nothing measures at run time.
// Written by: the effect benchmark's "write the effect's ceilings" run
//   (tests/core/a-type-encoder-effect-benchmark-test.cpp), per build (the shipping-flag targets
//   x86_64 and x86_64_v3) and path, between the markers below; each row's comment names the
//   machine, the load and the date. kAtOrBelowFloor: the search's floor (−40 dBV) itself fails, so
//   real time always warns there.
// Omits: any build or platform the run has not measured: there the lookup finds nothing and the
//   effect reports real time as unmeasured (design §5), never as a pass.

#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace acfx::a_type_encoder {

struct RealtimeCeiling {
    const char* build;
    double sampleRateHz;
    bool vectorPath;
    double ceilingDbv;
};

inline constexpr double kAtOrBelowFloor = -std::numeric_limits<double>::infinity();

// clang-format off
inline constexpr std::array<RealtimeCeiling, 28> kRealtimeCeilings{{
// BEGIN PINNED CEILINGS
    {"x86_64", 176400.0, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.29, 2026-12-17
    {"x86_64", 176400.0, true, -28.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.30, 2026-12-17
    {"x86_64", 192000.0, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.21, 2026-12-17
    {"x86_64", 192000.0, true, -28.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.18, 2026-12-17
    {"x86_64", 44100.0, false, 36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 0.78, 2026-12-17
    {"x86_64", 44100.0, true, 41.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.29, 2026-12-17
    {"x86_64", 48000.0, false, 32.0},  // AMD Ryzen 3 3100 4-Core Processor, load 0.68, 2026-12-17
    {"x86_64", 48000.0, true, 38.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.44, 2026-12-17
    {"x86_64", 64000.0, false, -40.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.04, 2026-12-17
    {"x86_64", 64000.0, true, 34.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.28, 2026-12-17
    {"x86_64", 88200.0, false, -38.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.27, 2026-12-17
    {"x86_64", 88200.0, true, 37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.22, 2026-12-17
    {"x86_64", 96000.0, false, -39.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.03, 2026-12-17
    {"x86_64", 96000.0, true, 37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.23, 2026-12-17
    {"x86_64_v3", 176400.0, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.30, 2026-12-17
    {"x86_64_v3", 176400.0, true, -29.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.27, 2026-12-17
    {"x86_64_v3", 192000.0, false, kAtOrBelowFloor},  // AMD Ryzen 3 3100 4-Core Processor, load 1.05, 2026-12-17
    {"x86_64_v3", 192000.0, true, -29.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.26, 2026-12-17
    {"x86_64_v3", 44100.0, false, 37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.47, 2026-12-17
    {"x86_64_v3", 44100.0, true, 41.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.38, 2026-12-17
    {"x86_64_v3", 48000.0, false, 33.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.28, 2026-12-17
    {"x86_64_v3", 48000.0, true, 38.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.49, 2026-12-17
    {"x86_64_v3", 64000.0, false, -31.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.21, 2026-12-17
    {"x86_64_v3", 64000.0, true, 34.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.31, 2026-12-17
    {"x86_64_v3", 88200.0, false, -37.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.23, 2026-12-17
    {"x86_64_v3", 88200.0, true, 36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.29, 2026-12-17
    {"x86_64_v3", 96000.0, false, -36.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.34, 2026-12-17
    {"x86_64_v3", 96000.0, true, -5.0},  // AMD Ryzen 3 3100 4-Core Processor, load 1.36, 2026-12-17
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

// The pinned ceiling for a named build at a rate and path; quiet NaN when none is pinned.
inline double realtimeCeilingDbv(const char* build, double sampleRateHz, bool vectorPath) noexcept {
    if (build == nullptr) return std::numeric_limits<double>::quiet_NaN();
    for (const RealtimeCeiling& c : kRealtimeCeilings) {
        if (std::strcmp(c.build, build) == 0 && c.sampleRateHz == sampleRateHz && c.vectorPath == vectorPath) return c.ceilingDbv;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

// The pinned ceiling for this build.
inline double realtimeCeilingDbv(double sampleRateHz, bool vectorPath) noexcept {
    return realtimeCeilingDbv(thisBuild(), sampleRateHz, vectorPath);
}

}  // namespace acfx::a_type_encoder

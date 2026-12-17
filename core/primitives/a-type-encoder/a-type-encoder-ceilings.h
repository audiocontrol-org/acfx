#pragma once

// a-type-encoder-ceilings.h: the real-time engine's pinned real-time ceilings, per build, rate and
// path (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7;
// design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5).
//
// Models: a ceiling is the loudest input level (dBV RMS at pin 10) at which every block of one
//   channel stays within its real-time budget, as the benchmark's ceiling run measures it on a
//   named build (ACFX_A_TYPE_ENCODER_BUILD, set by the build that the run measured). The effect
//   reads it; nothing measures at run time.
// Omits: every entry until Task 7's ceiling run writes this table: until then, and on any build
//   or platform the run has not measured, the lookup finds nothing and the effect reports real
//   time as unmeasured (design §5), never as a pass.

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

inline constexpr std::array<RealtimeCeiling, 0> kRealtimeCeilings{};

// This build's name, or null when the build names none (then nothing is measured for it).
inline const char* thisBuild() noexcept {
#ifdef ACFX_A_TYPE_ENCODER_BUILD
    return ACFX_A_TYPE_ENCODER_BUILD;
#else
    return nullptr;
#endif
}

// The pinned ceiling for this build at a rate and path; quiet NaN when none is pinned.
inline double realtimeCeilingDbv(double sampleRateHz, bool vectorPath) noexcept {
    const char* build = thisBuild();
    if (build == nullptr) return std::numeric_limits<double>::quiet_NaN();
    for (const RealtimeCeiling& c : kRealtimeCeilings) {
        if (std::strcmp(c.build, build) == 0 && c.sampleRateHz == sampleRateHz && c.vectorPath == vectorPath) return c.ceilingDbv;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

}  // namespace acfx::a_type_encoder

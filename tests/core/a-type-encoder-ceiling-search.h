// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-ceiling-search.h: the effect's ceiling search rules, free of any timing (core
// effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5).
//
// Models:
//   - confirm before counting (operator, 2026-12-17): a level that fails one measurement is
//     measured twice more, and it fails only when at least 2 of the 3 runs fail. A level that
//     passes at once takes one run; once 2 runs have failed the third is not taken (it cannot
//     change the outcome);
//   - the scan (unchanged definition): every level from the floor to the top in 1 dB steps; the
//     ceiling is the highest level from which every lower level passes, −inf when the floor itself
//     fails; levels above the first failing one that pass again are counted and the highest kept.
// Omits: what a run measures (a-type-encoder-realtime-benchmark-support.h, measureConfirmedCeiling).

#include <cmath>
#include <limits>

namespace acfx::test_support::a_type_encoder_ceiling_search {

inline constexpr int kVoteRuns = 3;

// Whether a level fails, from the failures among its runs (at most kVoteRuns).
constexpr bool failsByVote(int failures) noexcept { return failures >= 2; }

struct LevelVerdict {
    bool passes = true;
    int runs = 0, failures = 0;
    // The level needed confirmation (its first run failed).
    bool confirmed() const noexcept { return failures > 0; }
};

// runOnce(): one measurement of the level, true when it passes.
template <class RunOnce>
LevelVerdict confirmLevel(RunOnce&& runOnce) {
    LevelVerdict v;
    v.runs = 1;
    if (runOnce()) return v;
    v.failures = 1;
    while (v.runs < kVoteRuns && !failsByVote(v.failures)) {
        ++v.runs;
        if (!runOnce()) ++v.failures;
    }
    v.passes = !failsByVote(v.failures);
    return v;
}

struct ScanResult {
    double ceilingDbv = -std::numeric_limits<double>::infinity();
    double firstFailingDbv = std::numeric_limits<double>::quiet_NaN();
    int passingAbove = 0;
    double highestPassingAbove = 0.0;
};

// passesAt(level): the level's verdict (true: passes).
template <class PassesAt>
ScanResult scanCeiling(double floorDbv, double topDbv, PassesAt&& passesAt) {
    ScanResult r;
    bool unbroken = true;
    for (double level = floorDbv; level <= topDbv; level += 1.0) {
        const bool passes = passesAt(level);
        if (passes && unbroken) r.ceilingDbv = level;
        if (passes && !unbroken) {
            ++r.passingAbove;
            r.highestPassingAbove = level;
        }
        if (!passes && unbroken) {
            unbroken = false;
            r.firstFailingDbv = level;
        }
    }
    return r;
}

}  // namespace acfx::test_support::a_type_encoder_ceiling_search

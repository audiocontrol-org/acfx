// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-ceiling-search-test.cpp: the effect's ceiling search rules, as pure functions
// (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7,
// operator amendment 2026-12-17 "confirm before counting"; design §5).
//
// Models:
//   - the vote: a level that fails is measured twice more and fails only when at least 2 of the 3
//     runs fail (1 of 3 failing passes, 2 or 3 of 3 fail); a level that passes at once is measured
//     once; once 2 runs have failed the third is not run (it cannot change the outcome);
//   - the scan: the ceiling is the highest level from which every lower level passes (unchanged);
//     the floor failing gives −inf; levels above the first failing one that pass are counted and
//     the highest reported; every level is scanned.
// Omits: the timing itself (a-type-encoder-realtime-benchmark-support.h).

#include <doctest/doctest.h>

#include "core/a-type-encoder-ceiling-search.h"

#include <cmath>
#include <cstddef>
#include <vector>

namespace {

namespace cs = acfx::test_support::a_type_encoder_ceiling_search;

// A scripted level: each call returns the next run's outcome (true: passes).
struct Script {
    std::vector<bool> runs;
    std::size_t next = 0;
    bool operator()() { return runs.at(next++); }
};

}  // namespace

TEST_SUITE("a-type-encoder ceiling search") {

TEST_CASE("the vote: a failing level fails only when at least 2 of 3 runs fail") {
    CHECK_FALSE(cs::failsByVote(0));
    CHECK_FALSE(cs::failsByVote(1));
    CHECK(cs::failsByVote(2));
    CHECK(cs::failsByVote(3));
}

TEST_CASE("confirming a level: the runs taken and the verdict") {
    {
        Script s{{true}};
        const cs::LevelVerdict v = cs::confirmLevel(s);
        CHECK(v.passes);
        CHECK(v.runs == 1);
        CHECK(v.failures == 0);
        CHECK_FALSE(v.confirmed());
    }
    {
        Script s{{false, true, true}};
        const cs::LevelVerdict v = cs::confirmLevel(s);
        CHECK(v.passes);  // 1 of 3 failing: passes
        CHECK(v.runs == 3);
        CHECK(v.failures == 1);
        CHECK(v.confirmed());
    }
    {
        Script s{{false, true, false}};
        const cs::LevelVerdict v = cs::confirmLevel(s);
        CHECK_FALSE(v.passes);  // 2 of 3 failing: fails
        CHECK(v.runs == 3);
        CHECK(v.failures == 2);
    }
    {
        Script s{{false, false}};
        const cs::LevelVerdict v = cs::confirmLevel(s);
        CHECK_FALSE(v.passes);
        CHECK(v.runs == 2);  // the third cannot change the outcome
        CHECK(v.failures == 2);
    }
}

TEST_CASE("the scan: the highest level from which every lower level passes") {
    const auto scan = [](auto passesAt) { return cs::scanCeiling(-3.0, 6.0, passesAt); };
    {
        const cs::ScanResult r = scan([](double level) { return level < 2.0 || level == 4.0 || level == 5.0; });
        CHECK(r.ceilingDbv == 1.0);
        CHECK(r.firstFailingDbv == 2.0);
        CHECK(r.passingAbove == 2);
        CHECK(r.highestPassingAbove == 5.0);
    }
    {
        const cs::ScanResult r = scan([](double) { return true; });
        CHECK(r.ceilingDbv == 6.0);
        CHECK(std::isnan(r.firstFailingDbv));
        CHECK(r.passingAbove == 0);
    }
    {
        int calls = 0;
        const cs::ScanResult r = scan([&](double level) {
            ++calls;
            return level == 0.0;
        });
        CHECK(std::isinf(r.ceilingDbv));
        CHECK(r.ceilingDbv < 0.0);
        CHECK(r.firstFailingDbv == -3.0);
        CHECK(r.passingAbove == 1);
        CHECK(calls == 10);  // every level scanned
    }
}

}  // TEST_SUITE

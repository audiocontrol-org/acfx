// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-ceiling-test.cpp: the real-time engine's ceilings pinned (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 7's re-gate; design
// docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md §4a).
//
// Models: the measured ceiling (a-type-encoder-realtime-benchmark-support.h measureCeiling) per
//   rate is not lower than the recorded figure for the build, path and rate minus 1 dB; a figure at
//   or below the search's floor is not pinned. The test refuses to judge when the one-minute load
//   is above 1.5 or unreadable.
// Skipped by default: -tc="*ceiling holds*" --no-skip, in the shipping-flag measurement targets
//   (tests/a-type-encoder-tests.cmake), with ACFX_REALTIME_ENGINE_PATH choosing the path.
// Omits: the cost and the gate (a-type-encoder-realtime-benchmark-test.cpp).
// Reference: core/primitives/a-type-encoder/realtime-encoder.h.

#include <doctest/doctest.h>

#include "core/a-type-encoder-realtime-benchmark-support.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

namespace {

using namespace acfx::test_support::a_type_encoder_realtime_benchmark;

// The highest one-minute load the pin test judges at.
constexpr double kMaxJudgingLoad = 1.5;

// The one-minute load average (Linux /proc/loadavg; NaN where it cannot be read).
double loadAverage() {
    std::FILE* f = std::fopen("/proc/loadavg", "r");
    if (f == nullptr) return std::numeric_limits<double>::quiet_NaN();
    double load = std::numeric_limits<double>::quiet_NaN();
    if (std::fscanf(f, "%lf", &load) != 1) load = std::numeric_limits<double>::quiet_NaN();
    std::fclose(f);
    return load;
}

// The recorded ceilings (dBV) per build, path and rate (44.1, 48, 96, 192 kHz): the re-gate's
// measurements (plan Task 7, 2026-12-16; AMD Ryzen 3 3100; re-measured after the review with the
// whole-range scan, load 1.1-1.6).
// −inf: at or below the search's floor (−40 dBV fails there), not pinned.
struct RecordedCeiling {
    const char* build;
    const char* path;
    std::array<double, 4> dbv;
};
constexpr double kBelowFloor = -std::numeric_limits<double>::infinity();
constexpr std::array<RecordedCeiling, 3> kRecordedCeilings{{
    {"x86_64", "scalar", {36.0, 32.0, -38.0, kBelowFloor}},
    {"x86_64_v3", "scalar", {37.0, 33.0, -36.0, kBelowFloor}},
    {"x86_64", "automatic (vector)", {41.0, 38.0, 37.0, -27.0}},
}};

}  // namespace

TEST_SUITE("a-type-encoder real-time benchmark") {

TEST_CASE("the real-time ceiling holds" * doctest::skip()) {
    const RecordedCeiling* recorded = nullptr;
    for (const RecordedCeiling& r : kRecordedCeilings)
        if (std::string(r.build) == buildName() && std::string(r.path) == pathName()) recorded = &r;
    REQUIRE_MESSAGE(recorded != nullptr, "no recorded ceiling for build " << buildName() << ", path " << pathName());
    const double load = loadAverage();
    REQUIRE_MESSAGE(load <= kMaxJudgingLoad, "the one-minute load is " << load << " (above " << kMaxJudgingLoad
                                                                     << ", or unreadable): the ceiling is not judged on a busy machine");
    for (std::size_t i = 0; i < cmp::kComparisonRatesHz.size(); ++i) {
        const double rate = cmp::kComparisonRatesHz[i];
        CAPTURE(rate);
        if (std::isinf(recorded->dbv[i])) {
            std::printf("%.1f kHz: recorded at or below the floor: not pinned\n", rate / 1000.0);
            continue;
        }
        const Ceiling c = measureCeiling(rate);
        std::printf("%.1f kHz: ceiling %s (recorded %+.0f dBV)\n", rate / 1000.0, ceilingText(c).c_str(), recorded->dbv[i]);
        CHECK(c.levelDbv >= recorded->dbv[i] - 1.0);
    }
}

}  // TEST_SUITE

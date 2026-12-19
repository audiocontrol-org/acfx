// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-engine-baseline-test.cpp: the live real-time engine equals its frozen copy from
// before the core effect plan, bit for bit (plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 0: the bit-identity
// reference for Tasks 1, 2 and 3; the plan's global constraint that the engine at its reference
// positions stays bit-identical to itself).
//
// Models (support/a-type-encoder-engine-baseline.h): the C3 ramp, the noise and the C6 step, stock,
//   at each rate generated before the plan (44.1, 48, 64, 96, 192, 320 kHz), on the scalar and the
//   vector path; and 0.1 s of the noise at every rate in each of the seven line configurations
//   generated before the plan, on both paths. Every tap and control voltage of every sample is
//   compared as 64 bits, and the statuses. The expectation is the frozen code's own output, not a
//   figure written here.
// Platform: the vector cases skip, saying so, where the vector path is not available.
// Omits: the hooks off their reference positions (their own tests, Task 3).

#include <doctest/doctest.h>

#include "support/a-type-encoder-engine-baseline.h"

#include <string>

namespace {

namespace base = acfx::test_support::a_type_encoder_engine_baseline;

void checkInputsAtEveryRate(bool vector) {
    for (double rate : base::kBaselineRatesHz) {
        for (base::BaselineInput input : {base::BaselineInput::c3Ramp, base::BaselineInput::noise, base::BaselineInput::c6Step}) {
            CAPTURE(rate);
            CAPTURE(base::inputName(input));
            const std::vector<double> x = base::renderInput(input, rate);
            const base::EngineRun frozen = base::runFrozen(rate, base::kStock, vector, x);
            const base::EngineRun live = base::runLive(rate, base::kStock, vector, x);
            CHECK(frozen.failure == 0);
            CHECK(base::firstDifference(live, frozen) == "");
        }
    }
}

void checkMasksAtEveryRate(bool vector) {
    for (double rate : base::kBaselineRatesHz) {
        const std::vector<double> x = base::renderInput(base::BaselineInput::noise, rate, 0.1);
        for (const std::array<bool, 4>& mask : base::kBaselineMasks) {
            CAPTURE(rate);
            CAPTURE(std::string{mask[0] ? "1" : "0"} + (mask[1] ? "1" : "0") + (mask[2] ? "1" : "0") + (mask[3] ? "1" : "0"));
            CHECK(base::firstDifference(base::runLive(rate, mask, vector, x), base::runFrozen(rate, mask, vector, x)) == "");
        }
    }
}

}  // namespace

TEST_SUITE("a-type-encoder engine baseline") {

TEST_CASE("the engine equals its frozen baseline: C3 ramp, noise and C6 step at every rate, scalar path") {
    checkInputsAtEveryRate(false);
}

TEST_CASE("the engine equals its frozen baseline: C3 ramp, noise and C6 step at every rate, vector path") {
    if (!base::live::vectorPathAvailable()) {
        MESSAGE("the vector path is not available on this machine: skipped");
        return;
    }
    checkInputsAtEveryRate(true);
}

TEST_CASE("the engine equals its frozen baseline in each old line configuration, both paths") {
    checkMasksAtEveryRate(false);
    if (base::live::vectorPathAvailable()) checkMasksAtEveryRate(true);
}

}  // TEST_SUITE

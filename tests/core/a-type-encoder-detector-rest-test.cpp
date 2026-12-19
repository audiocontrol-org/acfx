// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-detector-rest-test.cpp: the A-type encoder lab's detector rest (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 7).
//
// Models: per band, solveDetectorRest against an independent hand solve by nested scalar bisection
//   of the laws written out (a-type-encoder-detector-hand.h solveRestByHand), within 1e-9 V on
//   every node; every KCL residual under its limit; d₀ = tp65 − line and Vbe0 = tp66 − tp65
//   exactly; I_E0 and I_B0 the hand-written Qn09 law at Vbe0; the converged Newton's last step
//   unlimited and under 1e-14 V; the tp66 drive's rest on the splitter rest's tp66; a failing
//   solve throws naming its band.
// Omits: the reference fixture's rests (the equivalence task, Task 14, reads them).
// Reference: tools/a-type-encoder-research/src/detector-rest.ts.

#include <doctest/doctest.h>

#include "core/a-type-encoder-detector-hand.h"
#include "primitives/a-type-encoder/detector-rest.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace {

namespace lab = acfx::a_type_encoder;
namespace hand = acfx::test_support::detector_hand;
namespace gen = acfx::a_type_encoder::generated;
using lab::DriveNode;

bool withinRelative(double got, double want, double tolerance) {
    return std::fabs(got - want) <= tolerance * std::fabs(want);
}

}  // namespace

TEST_SUITE("a-type-encoder detector rest") {

TEST_CASE("each band's rest equals the hand solve, with its residuals under their limits") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const auto rest = lab::solveDetectorRest<DriveNode::splitter>(e, lab::kReferenceSolverTolerances);
        const hand::HandRest want = hand::solveRestByHand(gen::kBandParameters[band - 1]);
        INFO("anode " << rest.anode1 << " / " << want.anode << ", tp67 " << rest.tp67 << " / " << want.tp67
                      << ", tp66 " << rest.tp66 << " / " << want.tp66 << ", tp65 " << rest.tp65 << " / "
                      << want.tp65 << ", line " << rest.line << " / " << want.line);
        CHECK(std::fabs(rest.anode1 - want.anode) <= 1e-9);
        CHECK(std::fabs(rest.anode2 - want.anode) <= 1e-9);
        CHECK(std::fabs(rest.tp67 - want.tp67) <= 1e-9);
        CHECK(std::fabs(rest.tp66 - want.tp66) <= 1e-9);
        CHECK(std::fabs(rest.tp65 - want.tp65) <= 1e-9);
        CHECK(std::fabs(rest.line - want.line) <= 1e-9);

        CHECK(rest.check.kclWithin);
        for (int k = 0; k < 6; ++k) {
            INFO("KCL node " << k << ": " << rest.check.kclA[k] << " A against " << rest.check.kclLimitA[k] << " A");
            CHECK(std::fabs(rest.check.kclA[k]) < rest.check.kclLimitA[k]);
        }
        CHECK(rest.maxKclResidualA < 1e-12);

        CHECK(rest.d0 == rest.tp65 - rest.line);
        CHECK(rest.vbe0 == rest.tp66 - rest.tp65);
        const hand::Qn09Currents qn = hand::qn09Currents(rest.vbe0);
        CHECK(withinRelative(rest.iE0, qn.iE, 1e-14));
        CHECK(withinRelative(rest.iB0, qn.iB, 1e-14));

        CHECK(rest.newton.result == lab::NewtonResult::converged);
        CHECK_FALSE(rest.newton.lastStepLimited);
        CHECK(rest.newton.lastMaxStepV < 1e-14);
    }
}

TEST_CASE("the tp66 drive's rest imposes the splitter rest's tp66") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const auto splitter = lab::solveDetectorRest<DriveNode::splitter>(e, lab::kReferenceSolverTolerances);
        const auto tp66 = lab::solveDetectorRest<DriveNode::tp66>(e, lab::kReferenceSolverTolerances);
        CHECK(tp66.tp66 == splitter.tp66);
        CHECK(std::isnan(tp66.anode1));
        CHECK(std::isnan(tp66.anode2));
        CHECK(std::isnan(tp66.tp67));
        // The same DC downstream of tp66 (Qn09's base current is not part of tp65's or the line's KCL).
        CHECK(std::fabs(tp66.tp65 - splitter.tp65) <= 1e-12);
        CHECK(std::fabs(tp66.line - splitter.line) <= 1e-12);
        CHECK(tp66.check.kclWithin);
        CHECK(tp66.newton.result == lab::NewtonResult::converged);
    }
}

TEST_CASE("a rest that fails to converge throws, naming its band") {
    lab::SolverTolerances oneIteration = lab::kReferenceSolverTolerances;
    oneIteration.newtonMaxIterations = 1;
    const lab::DetectorElements e = lab::detectorElementsForBand(3);
    try {
        (void)lab::solveDetectorRest<DriveNode::splitter>(e, oneIteration);
        FAIL("expected a throw");
    } catch (const std::runtime_error& error) {
        const std::string what = error.what();
        CHECK(what.find("band 3") != std::string::npos);
        CHECK(what.find("not converged") != std::string::npos);
    }
    CHECK_THROWS_AS((void)lab::detectorElementsForBand(5), std::invalid_argument);
}

}  // TEST_SUITE

// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-detector-speedups-test.cpp: the A-type encoder lab's two detector speed-ups the
// operator chose after Task 9's cost gate (plan docs/superpowers/plans/
// 2026-12-16-a-type-encoder-cpp-lab.md, the notes after Task 9).
//
// Models, each expectation derived here:
//   - FAST_CHECK: seriesCurrent from a start inside its bracket gives the string current the laws
//     written out in a-type-encoder-detector-hand.h give (bisection), as it does from the
//     reference's midpoint start; a start outside the bracket, or NaN, is the midpoint start;
//   - WARM: trials never touch the committed state (solution, line, sample, residual check), bit
//     for bit; accept() commits the last trial exactly; a sequence a, b, a ends within 1e-12 V of a
//     lone a (WARM cannot promise bit-identity there: Newton stops within its step tolerance of the
//     root, and where depends on where it starts); a sample's later trials near the first take
//     fewer Newton iterations than the same trials made from the committed solution.
// Omits: the fixture comparison (Task 14 owns it; the replays and rests are compared bit for bit
//   by a scratch check before each speed-up commit); cost (the Task 9 benchmark).
// Reference: tools/a-type-encoder-research/src/detector-elements-branch.ts seriesCurrent, and
//   detector-elements-step.ts (every trial from the committed solution).

#include <doctest/doctest.h>

#include "core/a-type-encoder-detector-hand.h"
#include "labs/a-type-encoder/detector-circuit.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace hand = acfx::test_support::detector_hand;
using lab::DriveNode;
using Splitter = lab::DetectorLayout<DriveNode::splitter>;

constexpr double kPi = 3.14159265358979323846;

bool bitEqual(double a, double b) {
    return std::memcmp(&a, &b, sizeof a) == 0;
}

double sine(double amplitude, double frequencyHz, int n) {
    return amplitude * std::sin(2.0 * kPi * frequencyHz * n / 48000.0);
}

struct StringCase {
    const char* name;
    const eng::JunctionString* string;
    double (*junction)(double v);  // the reference junction's voltage at branch voltage v
    double (*current)(double v);
};

double attackReferenceJunction(double v) {
    return hand::attackJunctions(v).a2;  // the attack's reference junction is the SFD108, a2
}

double attackCurrent(double v) {
    return hand::attackJunctions(v).current;
}

void checkCurrent(double got, double want) {
    CHECK(std::fabs(got - want) <= 1e-11 * std::fabs(want) + 1e-22);
}

}  // namespace

TEST_SUITE("a-type-encoder detector speed-ups") {

TEST_CASE("FAST_CHECK: seriesCurrent from a start gives the laws' current, as from the midpoint") {
    const lab::DetectorElements e = lab::detectorElementsForBand(1);
    const StringCase cases[] = {
        {"pre (Dn04-Dn05)", &e.preString, hand::pairJunction, hand::pairCurrent},
        {"attack (Dn06-Dn07)", &e.attackString, attackReferenceJunction, attackCurrent},
        {"release (Dn08)", &e.releaseString, hand::releaseJunction, hand::releaseCurrent},
    };
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const StringCase& c : cases) {
        CAPTURE(c.name);
        for (double v = -1.5; v <= 1.5; v += 0.0625) {
            if (v == 0.0) {
                continue;
            }
            CAPTURE(v);
            const double want = c.current(v);
            const double fromMidpoint = eng::seriesCurrent(*c.string, v, nan);
            checkCurrent(fromMidpoint, want);
            const double atAnswer = c.junction(v);
            checkCurrent(eng::seriesCurrent(*c.string, v, atAnswer), want);
            checkCurrent(eng::seriesCurrent(*c.string, v, 0.9 * atAnswer), want);
            // Outside the bracket (between 0 and v): the midpoint start, bit for bit.
            CHECK(bitEqual(eng::seriesCurrent(*c.string, v, 2.0 * v), fromMidpoint));
            CHECK(bitEqual(eng::seriesCurrent(*c.string, v, -v), fromMidpoint));
            CHECK(bitEqual(eng::seriesCurrent(*c.string, v, 0.0), fromMidpoint));
        }
        CHECK(eng::seriesCurrent(*c.string, 0.0, 0.3) == 0.0);
    }
}

TEST_CASE("WARM: trials never touch the committed state, and accept commits the last trial") {
    lab::DetectorCircuit<DriveNode::splitter> det;
    det.prepare(3, 48000.0, eng::kReferenceSolverTolerances);
    for (int n = 0; n < 960; ++n) {
        const double a = sine(4.0, 5000.0, n);
        const auto solution = det.committedSolution();
        const double line = det.line();
        const lab::DetectorSample sample = det.sample();
        const lab::ResidualCheck check = det.lastCheck();
        det.trial(3.0 * a + 0.1);
        det.trial(-a);
        det.trial(1.001 * a);
        const double last = det.trial(a);
        bool untouched = bitEqual(line, det.line()) && bitEqual(sample.tp67, det.sample().tp67) &&
                         bitEqual(sample.tp66, det.sample().tp66) && bitEqual(sample.tp65, det.sample().tp65) &&
                         bitEqual(sample.line, det.sample().line) &&
                         std::memcmp(&check, &det.lastCheck(), sizeof check) == 0;
        for (int i = 0; i < Splitter::size; ++i) {
            untouched = untouched && bitEqual(solution[i], det.committedSolution()[i]);
        }
        REQUIRE(untouched);
        det.accept();
        REQUIRE(bitEqual(det.line(), last));
    }
    CHECK(det.status().ok());
}

TEST_CASE("WARM: a, b, a ends within 1e-12 V of a lone a") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::DetectorCircuit<DriveNode::splitter> det;
        det.prepare(band, 48000.0, eng::kReferenceSolverTolerances);
        double largest = 0.0;
        for (int n = 0; n < 960; ++n) {
            const double a = sine(8.0, 1000.0 * band, n);
            lab::DetectorCircuit<DriveNode::splitter> lone = det;
            lab::DetectorCircuit<DriveNode::splitter> aba = det;
            lone.trial(a);
            lone.accept();
            aba.trial(a);
            aba.trial(3.0 * a + 0.1);
            aba.trial(a);
            aba.accept();
            for (int i = 0; i < Splitter::size; ++i) {
                largest = std::max(largest, std::fabs(lone.committedSolution()[i] - aba.committedSolution()[i]));
            }
            det.trial(a);
            det.accept();
        }
        CHECK(det.status().ok());
        MESSAGE("band " << band << ": largest a, b, a difference " << largest << " V");
        CHECK(largest <= 1e-12);
    }
}

TEST_CASE("WARM: a sample's later trials take fewer Newton iterations than from the committed state") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::DetectorCircuit<DriveNode::splitter> det;
        det.prepare(band, 48000.0, eng::kReferenceSolverTolerances);
        long warm = 0;
        long cold = 0;
        for (int n = 0; n < 960; ++n) {
            const double a = sine(4.0, 1000.0 * band, n);
            lab::DetectorCircuit<DriveNode::splitter> fresh = det;
            fresh.trial(1.001 * a);
            cold += fresh.lastTrialIterations();
            det.trial(a);
            det.trial(1.001 * a);
            warm += det.lastTrialIterations();
            det.accept();
        }
        CHECK(det.status().ok());
        MESSAGE("band " << band << ": second-trial Newton iterations " << warm << " warm, " << cold
                        << " from the committed state");
        CHECK(warm < cold);
    }
}

}  // TEST_SUITE

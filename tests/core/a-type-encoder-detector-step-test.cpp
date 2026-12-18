// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-detector-step-test.cpp: the A-type encoder lab's detector step, trial and accept
// (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 8).
//
// Models, each expectation derived here: zero drive holds every node at rest; the splitter's
//   symmetry (Rn33 = Rn34, Cn08 = Cn09 asserted) makes a and −a give the same tp67, tp66, tp65 and
//   line; every accepted step of a sine drive has every KCL and capacitor residual under its
//   limit; rejected trials interleaved move the accepted steps by under 1e-12 V (WARM, below);
//   Qn09 driven through cut-off leaves tp65 and the line continuous; with tp66 held 1 mV above rest (the tp66 drive), the
//   settled tp65 and line equal an independent DC hand solve of tp65's and the line's KCL
//   (a-type-encoder-detector-hand.h downstreamWithTp66), and the tp65 rise is 1 mV less
//   Vbe(I_E) − Vbe(I_E0) with I_E from that KCL; every committed capacitor against the trapezoidal
//   rule, its current from the committed node voltages by the laws written out; decision 7's
//   sticky status, including a residual over its limit at accept.
// The leak divider as amended in the plan (operator, 2026-12-16: approved): with every integrator diode
//   exponential, the attack and release strings always conduct (at rest the attack carries about
//   0.7% of Rn40's current), so the plan's "line rise = tp65 rise × leakOhm/(leakOhm + Rn40)" does
//   not hold to 1e-12 V; the test compares against the DC hand solve with the diode laws included
//   instead, and reports the divider formula's own difference as a message.
// Omits: the reference fixture's replays (Task 14 compares them); cost (Task 9).
// Reference: tools/a-type-encoder-research/src/detector-model.ts elementsDetector and
//   detector-elements-step.ts.

#include <doctest/doctest.h>

#include "core/a-type-encoder-detector-hand.h"
#include "labs/a-type-encoder/detector-circuit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace hand = acfx::test_support::detector_hand;
namespace gen = acfx::a_type_encoder::generated;
using lab::DriveNode;
using Splitter = lab::DetectorLayout<DriveNode::splitter>;

constexpr double kPi = 3.14159265358979323846;

double sine(double amplitude, double frequencyHz, double sampleRateHz, int n) {
    return amplitude * std::sin(2.0 * kPi * frequencyHz * n / sampleRateHz);
}

}  // namespace

TEST_SUITE("a-type-encoder detector step") {

TEST_CASE("zero drive for 0.2 s keeps every node within 1 uV of rest") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::DetectorCircuit<DriveNode::splitter> det;
        det.prepare(band, 48000.0, eng::kReferenceSolverTolerances);
        double worst = 0.0;
        for (int n = 0; n < 9600; ++n) {
            det.trial(0.0);
            det.accept();
            const lab::DetectorSample& s = det.sample();
            worst = std::max({worst, std::fabs(s.tp67), std::fabs(s.tp66), std::fabs(s.tp65), std::fabs(s.line)});
        }
        CHECK(det.status().ok());
        CHECK(worst <= 1e-6);
    }
}

TEST_CASE("a and -a give the same tp67, tp66, tp65 and line") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const gen::BandParameters& p = gen::kBandParameters[band - 1];
        REQUIRE(p.r33 == p.r34);
        REQUIRE(p.c08 == p.c09);
        lab::DetectorCircuit<DriveNode::splitter> plus;
        lab::DetectorCircuit<DriveNode::splitter> minus;
        plus.prepare(band, 48000.0, eng::kReferenceSolverTolerances);
        minus.prepare(band, 48000.0, eng::kReferenceSolverTolerances);
        double worst = 0.0;
        for (int n = 0; n < 2400; ++n) {
            const double a = sine(1.5, 1000.0, 48000.0, n);
            plus.trial(a);
            plus.accept();
            minus.trial(-a);
            minus.accept();
            const lab::DetectorSample& s = plus.sample();
            const lab::DetectorSample& t = minus.sample();
            worst = std::max({worst, std::fabs(s.tp67 - t.tp67), std::fabs(s.tp66 - t.tp66), std::fabs(s.tp65 - t.tp65),
                              std::fabs(s.line - t.line)});
        }
        CHECK(plus.status().ok());
        CHECK(minus.status().ok());
        MESSAGE("band " << band << ": largest |a - (-a)| node difference " << worst << " V");
        CHECK(worst <= 1e-12);
    }
}

TEST_CASE("every accepted step of a sine drive has every residual under its limit") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::DetectorCircuit<DriveNode::splitter> det;
        det.prepare(band, 48000.0, eng::kReferenceSolverTolerances);
        int checked = 0;
        for (int n = 0; n < 2400; ++n) {
            det.trial(sine(2.0, 1000.0, 48000.0, n));
            det.accept();
            REQUIRE(det.status().ok());
            const lab::ResidualCheck& c = det.lastCheck();
            for (int k = 0; k < 6; ++k) {
                if (!(std::fabs(c.kclA[k]) < c.kclLimitA[k])) FAIL("sample " << n << ": KCL node " << k << " " << c.kclA[k]);
            }
            for (int k = 0; k < 4; ++k) {
                if (!(std::fabs(c.capacitorV[k]) < c.capacitorLimitV[k])) {
                    FAIL("sample " << n << ": capacitor " << k << " " << c.capacitorV[k]);
                }
            }
            ++checked;
        }
        CHECK(checked == 2400);
    }
}

// WARM (detector-circuit.h): a sample's later trials start from the previous trial, so rejected
// trials can move where the accepted trial's Newton stops, within its step tolerance. The accepted
// steps are held to 1e-12 V of the run without them (the reference's own loop tolerance; the
// largest difference measured over bands 1-4 at 0.1-11.4 V is about 6e-14 V); that trials never
// touch the committed state is checked bit for bit in a-type-encoder-detector-speedups-test.cpp.
TEST_CASE("rejected trials interleaved move the accepted steps by under 1e-12 V") {
    lab::DetectorCircuit<DriveNode::splitter> clean;
    lab::DetectorCircuit<DriveNode::splitter> noisy;
    clean.prepare(2, 48000.0, eng::kReferenceSolverTolerances);
    noisy.prepare(2, 48000.0, eng::kReferenceSolverTolerances);
    double largest = 0.0;
    for (int n = 0; n < 2400; ++n) {
        const double a = sine(2.0, 1000.0, 48000.0, n);
        const double lineClean = clean.trial(a);
        clean.accept();
        noisy.trial(3.0 * a + 0.1);
        noisy.trial(-a);
        const double lineNoisy = noisy.trial(a);
        noisy.accept();
        const lab::DetectorSample& s = clean.sample();
        const lab::DetectorSample& t = noisy.sample();
        largest = std::max({largest, std::fabs(lineClean - lineNoisy), std::fabs(clean.line() - noisy.line()),
                            std::fabs(s.tp67 - t.tp67), std::fabs(s.tp66 - t.tp66), std::fabs(s.tp65 - t.tp65),
                            std::fabs(s.line - t.line)});
        for (int i = 0; i < Splitter::size; ++i) {
            largest = std::max(largest, std::fabs(clean.committedSolution()[i] - noisy.committedSolution()[i]));
        }
    }
    CHECK(clean.status().ok());
    CHECK(noisy.status().ok());
    MESSAGE("largest difference with rejected trials interleaved: " << largest << " V");
    CHECK(largest <= 1e-12);
}

TEST_CASE("Qn09 through cut-off leaves tp65 and the line continuous") {
    // A 6 V, 1 kHz drive: on each falling stretch of tp66 the line, charged through the attack
    // string, holds tp65 up through the release diode, and Qn09's Vbe falls through 0.
    lab::DetectorCircuit<DriveNode::splitter> det;
    det.prepare(1, 48000.0, eng::kReferenceSolverTolerances);
    std::vector<double> tp65, line, vbe;
    for (int n = 0; n < 2880; ++n) {
        det.trial(sine(6.0, 1000.0, 48000.0, n));
        det.accept();
        tp65.push_back(det.sample().tp65);
        line.push_back(det.sample().line);
        vbe.push_back(det.committedSolution()[Splitter::vbe]);
    }
    REQUIRE(det.status().ok());
    int crossings = 0;
    for (std::size_t n = 2; n + 1 < vbe.size(); ++n) {
        if ((vbe[n] > 0.0) == (vbe[n - 1] > 0.0)) continue;
        ++crossings;
        for (const std::vector<double>* node : {&tp65, &line}) {
            const std::vector<double>& v = *node;
            const double step = std::fabs(v[n] - v[n - 1]);
            const double neighbours = std::max(std::fabs(v[n - 1] - v[n - 2]), std::fabs(v[n + 1] - v[n]));
            INFO("sample " << n << ": step " << step << " V, neighbouring steps up to " << neighbours << " V");
            CHECK(step <= 2.0 * neighbours);
        }
    }
    MESSAGE("Qn09 cut-off boundary crossings: " << crossings);
    CHECK(crossings >= 2);
}

TEST_CASE("the leak divider: tp66 held 1 mV above rest settles to the DC hand solve") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const gen::BandParameters& p = gen::kBandParameters[band - 1];
        // Stepped at 1 kHz: the trapezoidal rule's fixed point is the DC solution at any step, and
        // the line approaches it by a factor of about (1 − k·G)/(1 + k·G) per step (k = h/(2·Cn06), G
        // the line's conductance); once the step's change falls below half an ulp of the line
        // (about 2.2e-16 V near 3 V) the line stops moving. At 48 kHz (k·G ≈ 1e-4) that leaves it
        // about 2e-12 V short, over the 1e-12 V asked; at 1 kHz (k·G ≈ 5e-3) about 5e-14 V.
        constexpr double kRateHz = 1000.0;
        lab::DetectorCircuit<DriveNode::tp66> det;
        det.prepare(band, kRateHz, eng::kReferenceSolverTolerances);
        // The line's time constant is at most Cn06·(Rn40 + rb): tp65's source resistance is the
        // emitter's, at most rb, and the leak only shortens it.
        const double rb = p.r38 * p.r39 / (p.r38 + p.r39);
        const double tauUpper = p.c06 * (p.r40 + rb);
        const int samples = static_cast<int>(std::ceil(30.0 * tauUpper * kRateHz));
        for (int n = 0; n < samples; ++n) {
            det.trial(1e-3);
            det.accept();
        }
        REQUIRE(det.status().ok());
        const double q0 = det.rest().tp66;
        const hand::HandDownstream at0 = hand::downstreamWithTp66(p, q0);
        const hand::HandDownstream at1 = hand::downstreamWithTp66(p, q0 + 1e-3);
        const double tp65Rise = at1.tp65 - at0.tp65;
        const double lineRise = at1.line - at0.line;
        // Integrator junctions at the settled point, written out, to state how far they conduct.
        const double attackA = hand::attackJunctions(at1.tp65 - at1.line).current;
        const double r40A = (at1.tp65 - at1.line) / p.r40;
        INFO("tp65 rise " << det.sample().tp65 << " / " << tp65Rise << ", line rise " << det.sample().line << " / "
                          << lineRise);
        CHECK(std::fabs(det.sample().tp66 - 1e-3) <= 1e-15);
        CHECK(std::fabs(det.sample().tp65 - tp65Rise) <= 1e-12);
        CHECK(std::fabs(det.sample().line - lineRise) <= 1e-12);
        // tp65's rise is 1 mV less Qn09's Vbe change, with I_E from tp65's KCL (hand solve).
        const double eb = p.rail91 * p.r38 / (p.r38 + p.r39);
        const double leak = p.r10 + p.r11 * p.r12 / (p.r11 + p.r12);
        const double iE = (at1.tp65 - eb) / rb + at1.line / leak;
        const double iE0 = (at0.tp65 - eb) / rb + at0.line / leak;
        const double vbeRise = hand::vbeForEmitterCurrent(iE) - hand::vbeForEmitterCurrent(iE0);
        CHECK(std::fabs(det.sample().tp65 - (1e-3 - vbeRise)) <= 1e-12);
        const double divider = det.sample().tp65 * leak / (leak + p.r40);
        MESSAGE("band " << band << ": line rise " << det.sample().line << " V; the resistive divider alone gives "
                        << divider << " V (difference " << det.sample().line - divider
                        << " V, the integrator diodes' conduction; attack current " << attackA << " A against Rn40's "
                        << r40A << " A)");
    }
}

TEST_CASE("every committed capacitor obeys the trapezoidal rule, its current from the node voltages") {
    // After each accept, each capacitor's voltage and current from the committed node voltages and
    // the laws written out here: Cn06 from the line's KCL (Rn40, the attack string, the release,
    // the leak); Cn10 from tp66's KCL, i = (tp67 − tp66)/Rn36 + I_pair − I_B, v = tp66 − Rn37·i;
    // Cn09 and Cn08 from the anode KCLs, i = I_rect(anode − tp67) − (3.8 − anode)/Rn34 (Rn33),
    // v = ±a − anode. Then v(n+1) − v(n) = k·(i(n+1) + i(n)) with k = h/(2C) from the raw card
    // capacitances.
    const int band = 2;
    const gen::BandParameters& p = gen::kBandParameters[band - 1];
    const gen::DiodeParameters& d = gen::kDiode1N914;
    const double rate = 48000.0;
    const double h = 1.0 / rate;
    const double leak = p.r10 + p.r11 * p.r12 / (p.r11 + p.r12);
    const std::array<double, 4> k{h / (2.0 * p.c09), h / (2.0 * p.c08), h / (2.0 * p.c10), h / (2.0 * p.c06)};
    struct State {
        std::array<double, 4> v, i;  // Cn09, Cn08, Cn10, Cn06
    };
    const auto stateOf = [&](const std::array<double, Splitter::size>& x, double a) {
        const double va1 = x[Splitter::anode1], va2 = x[Splitter::anode2], pp = x[Splitter::tp67];
        const double q = x[Splitter::tp66], t = x[Splitter::tp65], l = x[Splitter::line];
        State st{};
        st.i[0] = hand::junctionCurrent(d, va1 - pp) - (p.rail38 - va1) / p.r34;
        st.v[0] = a - va1;
        st.i[1] = hand::junctionCurrent(d, va2 - pp) - (p.rail38 - va2) / p.r33;
        st.v[1] = -a - va2;
        st.i[2] = (pp - q) / p.r36 + hand::pairCurrent(pp - q) - hand::qn09Currents(q - t).iB;
        st.v[2] = q - p.r37 * st.i[2];
        st.i[3] = (t - l) / p.r40 + hand::attackJunctions(t - l).current - hand::releaseCurrent(l - t) - l / leak;
        st.v[3] = l;
        return st;
    };
    lab::DetectorCircuit<DriveNode::splitter> det;
    det.prepare(band, rate, eng::kReferenceSolverTolerances);
    State before = stateOf(det.committedSolution(), 0.0);
    double worstRatio = 0.0;
    for (int n = 0; n < 960; ++n) {
        const double a = sine(2.0, 1000.0, rate, n);
        det.trial(a);
        det.accept();
        REQUIRE(det.status().ok());
        const State after = stateOf(det.committedSolution(), a);
        for (int c = 0; c < 4; ++c) {
            const double lhs = after.v[c] - before.v[c];
            const double rhs = k[c] * (after.i[c] + before.i[c]);
            const double limit = 1e-13 + 64.0 * std::numeric_limits<double>::epsilon() *
                                             (std::fabs(after.v[c]) + std::fabs(before.v[c])) +
                                 1e-9 * k[c] * (std::fabs(after.i[c]) + std::fabs(before.i[c]));
            worstRatio = std::max(worstRatio, std::fabs(lhs - rhs) / limit);
            if (!(std::fabs(lhs - rhs) <= limit)) {
                FAIL("sample " << n << ", capacitor " << c << ": dv " << lhs << " V, k(i + i') " << rhs << " V");
            }
        }
        before = after;
    }
    MESSAGE("largest trapezoidal-identity difference: " << worstRatio << " of its limit");
}

TEST_CASE("decision 7: a residual over its limit at accept is recorded and stops the detector") {
    // A Newton step tolerance of 1e-4 V accepts an iterate far from the solution: the first steps of
    // a 2 V, 1 kHz drive then leave KCL residuals far above 1e-12 A.
    lab::SolverTolerances loose = eng::kReferenceSolverTolerances;
    loose.newtonStepToleranceV = 1e-4;
    lab::DetectorCircuit<DriveNode::splitter> det;
    det.prepare(2, 48000.0, loose);
    int n = 0;
    for (; n < 480 && det.status().ok(); ++n) {
        det.trial(sine(2.0, 1000.0, 48000.0, n));
        det.accept();
    }
    CHECK(det.status().failure == lab::SolveFailure::residualOverLimit);
    CHECK(det.status().sampleIndex == 1);
    CHECK_FALSE(det.status().residuals.within());
    const double committed = det.line();
    CHECK(std::isnan(det.trial(0.0)));
    det.accept();
    CHECK(det.line() == committed);
}

TEST_CASE("decision 7: a failure is recorded once, by value, and every later trial is NaN") {
    lab::DetectorCircuit<DriveNode::splitter> unprepared;
    CHECK(std::isnan(unprepared.trial(0.0)));
    CHECK(unprepared.status().failure == lab::SolveFailure::notPrepared);

    lab::DetectorCircuit<DriveNode::splitter> det;
    det.prepare(2, 48000.0, eng::kReferenceSolverTolerances);
    for (int n = 0; n < 10; ++n) {
        det.trial(0.01);
        det.accept();
    }
    // A NaN drive enters the anode rows' right-hand side, so the first Newton step is NaN.
    CHECK(std::isnan(det.trial(std::numeric_limits<double>::quiet_NaN())));
    CHECK(det.status().failure == lab::SolveFailure::nonFiniteIterate);
    CHECK(det.status().band == 2);
    CHECK(det.status().sampleIndex == 10);
    CHECK(det.status().newtonIterations == 1);
    const double committed = det.line();
    CHECK(std::isnan(det.trial(0.0)));
    det.accept();
    CHECK(det.line() == committed);
    CHECK(det.status().failure == lab::SolveFailure::nonFiniteIterate);

    lab::DetectorCircuit<DriveNode::splitter> early;
    early.prepare(1, 48000.0, eng::kReferenceSolverTolerances);
    early.accept();
    CHECK(early.status().failure == lab::SolveFailure::acceptWithoutTrial);
    CHECK(early.status().sampleIndex == 0);
    CHECK(std::isnan(early.trial(0.0)));

    lab::DetectorCircuit<DriveNode::splitter> bad;
    CHECK_THROWS_AS(bad.prepare(0, 48000.0, eng::kReferenceSolverTolerances), std::invalid_argument);
    CHECK_THROWS_AS(bad.prepare(1, 0.0, eng::kReferenceSolverTolerances), std::invalid_argument);
}

}  // TEST_SUITE

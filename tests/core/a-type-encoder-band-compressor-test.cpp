// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-band-compressor-test.cpp: the A-type encoder lab's band compressor and its loop
// solve (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 11).
//
// Models, each expectation derived here:
//   - with a test-only linear detector (line' = α·line + β·|drive|) and a linear gain stage
//     (attenuator factor 1 − κ·(Vc − baseline), no clipping, g0 = 1, no make-up filtering), the
//     drive is A·x·(w_in + w_out·(1 − κ·c)), so for x > 0 the loop's fixed point is
//     c = (α·L + β·A·x·(w_in + w_out))/(1 + β·A·x·w_out·κ) from the committed line L (read back
//     from controlVolts() before each step, so no error accumulates across samples); the
//     compressor's control line matches it within 1e-12 V, and stats() counts the evaluations
//     (the detector's trials less one re-evaluation per sample);
//   - a fixed point 0.5 V from the start is bracketed (at least 10 evaluations: steps of 1e-3 V
//     doubling reach 0.5 V after nine) and found;
//   - a test detector returning c + 1 never brackets: the compressor records "no bracket" with
//     the input, outputs NaN on every output, and solves nothing afterwards (decision 7);
//   - a drive beyond the limiter table records that failure, NaN on every output (decision 7);
//   - the real detector and gain stage at x = 0 for 0.2 s keep controlVolts() within 1 µV of
//     baselineControlV.
// Omits: the equivalence with the reference fixture's bursts (Task 14); the encoder (Task 12).
// Reference: tools/a-type-encoder-research/src/compressor-sim.ts createCompressor.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/band-compressor.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;

constexpr int kBand = 2;

const lab::LimiterTables& sharedTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

double driveGain() {
    const gen::BandParameters& p = gen::kBandParameters[kBand - 1];
    return p.amplifierGain * p.gainCorrection;
}

// The linear gain stage: factor 1 − κ·(Vc − baseline), clip the identity, g0 = 1, M̂ = 1.
struct LinearGain {
    static inline double kappa = 0.0;
    double baseline = 0.0;
    void prepare(int band, double, const lab::LimiterTables&) {
        baseline = gen::kBandParameters[band - 1].baselineControlV;
    }
    double attenuatorFactor(double controlV) const noexcept {
        return 1.0 - kappa * (controlV - baseline);
    }
    double clip(double v) noexcept {
        return v;
    }
    double g0() const noexcept {
        return 1.0;
    }
    double makeupTrial(double u) const noexcept {
        return u;
    }
    void makeupAccept(double) noexcept {}
    bool limiterFailed() const noexcept {
        return false;
    }
    double failedDrive() const noexcept {
        return 0.0;
    }
};

// The shared parts of the test detectors: a committed line, accept commits the last trial.
struct TestDetectorBase {
    double committed = 0.0;
    double pending = 0.0;
    std::int64_t trials = 0;
    lab::DetectorSample nodes{0.0, 0.0, 0.0, 0.0};
    lab::SolveStatus okStatus{lab::SolveFailure::none, kBand, 0, 0, -1, lab::ResidualCheck{}, 0.0};
    void prepare(int, double, const lab::SolverTolerances&) {
        committed = 0.0;
        pending = 0.0;
        trials = 0;
    }
    void accept() noexcept {
        committed = pending;
        nodes.line = committed;
    }
    double line() const noexcept {
        return committed;
    }
    const lab::DetectorSample& sample() const noexcept {
        return nodes;
    }
    const lab::SolveStatus& status() const noexcept {
        return okStatus;
    }
};

// line' = α·line + β·|drive|.
struct LinearDetector : TestDetectorBase {
    static inline double alpha = 0.0;
    static inline double beta = 0.0;
    double trial(double drive) noexcept {
        ++trials;
        pending = alpha * committed + beta * std::fabs(drive);
        return pending;
    }
};

// Recovers c from the drive of the linear gain stage at input x, and returns c + 1.
struct PlusOneDetector : TestDetectorBase {
    static inline double x = 0.0;
    double trial(double drive) noexcept {
        ++trials;
        const gen::BandParameters& p = gen::kBandParameters[kBand - 1];
        const double perX = drive / (driveGain() * x);  // w_in + w_out·(1 − κ·c)
        const double c = (1.0 - (perX - p.detectorWeightInput) / p.detectorWeightOutput) / LinearGain::kappa;
        pending = c + 1.0;
        return pending;
    }
};

// Recovers c as PlusOneDetector does and returns c − (exp(20·(c − 0.3)) − 1): g(c) = c − φ(c) is
// the steep convex exp(20·(c − 0.3)) − 1, root 0.3 V. From c = 0 the bracket ends at
// [0.255, 0.511] V, where g is −0.59 and 67: unweighted regula falsi keeps the far end and creeps
// (over 100 evaluations, loopNotConverged), and so does halving the wrong end; Illinois halves the
// stale end's value and converges in 22 (a Python replica of the reference's loop, for the
// record; the test asserts a bound, not the count). With concave set, g is the mirrored
// 1 − exp(−20·(c − 0.3)): the other end goes stale, so the other halving branch is the one that
// acts (Illinois 21; without that branch's halving 42, halving the wrong end there 87).
struct ExponentialDetector : TestDetectorBase {
    static inline double x = 0.0;
    static inline bool concave = false;
    double trial(double drive) noexcept {
        ++trials;
        const gen::BandParameters& p = gen::kBandParameters[kBand - 1];
        const double perX = drive / (driveGain() * x);
        const double c = (1.0 - (perX - p.detectorWeightInput) / p.detectorWeightOutput) / LinearGain::kappa;
        pending = concave ? c + std::expm1(-20.0 * (c - 0.3)) : c - std::expm1(20.0 * (c - 0.3));
        return pending;
    }
};

}  // namespace

TEST_SUITE("a-type-encoder band compressor") {

TEST_CASE("a linear detector and gain stage: the control line is the closed-form fixed point") {
    LinearDetector::alpha = 0.9;
    LinearDetector::beta = 0.01;
    LinearGain::kappa = 0.5;
    lab::BandCompressor<LinearDetector, LinearGain> comp;
    comp.prepare(kBand, 48000.0, sharedTables(), eng::kReferenceSolverTolerances);
    const gen::BandParameters& p = gen::kBandParameters[kBand - 1];
    const double a = driveGain();
    double largest = 0.0;
    for (int n = 0; n < 400; ++n) {
        const double line = comp.controlVolts() - p.baselineControlV;  // the committed line L
        const double x = 0.05 + 0.04 * std::sin(0.05 * n);
        const double want = (LinearDetector::alpha * line + LinearDetector::beta * a * x *
                                                                  (p.detectorWeightInput + p.detectorWeightOutput)) /
                            (1.0 + LinearDetector::beta * a * x * p.detectorWeightOutput * LinearGain::kappa);
        const double y = comp.step(x);
        REQUIRE(comp.status().ok());
        largest = std::max(largest, std::fabs((comp.controlVolts() - p.baselineControlV) - want));
        CHECK(y == doctest::Approx(x * (1.0 - LinearGain::kappa * want)).epsilon(1e-9));
    }
    MESSAGE("largest fixed-point difference " << largest << " V");
    CHECK(largest <= 1e-12);
    const lab::LoopStats& s = comp.stats();
    CHECK(s.samples == 400);
    CHECK(s.totalEvaluations == comp.detector().trials - 400);  // one re-evaluation per sample
    CHECK(s.maxEvaluations >= 2);
    CHECK(s.maxEvaluations <= eng::kReferenceSolverTolerances.loopMaxEvaluations);
}

TEST_CASE("a fixed point 0.5 V from the start is bracketed and found") {
    LinearDetector::alpha = 0.0;
    LinearDetector::beta = 0.01;
    LinearGain::kappa = 0.0;
    lab::BandCompressor<LinearDetector, LinearGain> comp;
    comp.prepare(kBand, 48000.0, sharedTables(), eng::kReferenceSolverTolerances);
    const gen::BandParameters& p = gen::kBandParameters[kBand - 1];
    const double x = 0.5 / (LinearDetector::beta * driveGain() * (p.detectorWeightInput + p.detectorWeightOutput));
    comp.step(x);
    REQUIRE(comp.status().ok());
    CHECK(std::fabs(comp.controlVolts() - p.baselineControlV - 0.5) <= 1e-12);
    // g is linear with slope 1 (φ constant), so after the bracket one secant step lands on the root.
    // The bracket from a = 0 tries b = 1e-3·(2^(j+1) − 1) for j = 0, 1, ... until b ≥ 0.5 V, the
    // first such j being k: evaluations = 1 (at a) + (k + 1) (the bracket) + 1 (the secant).
    int k = 0;
    while (1e-3 * (std::pow(2.0, k + 1) - 1.0) < 0.5) ++k;
    CHECK(comp.stats().maxEvaluations == 1 + (k + 1) + 1);
    CHECK(comp.stats().totalEvaluations == 1 + (k + 1) + 1);
}

TEST_CASE("Illinois: steep convex and concave loops converge where plain regula falsi would not") {
    for (bool concave : {false, true}) {
        CAPTURE(concave);
        LinearGain::kappa = 0.5;
        ExponentialDetector::x = 0.1;
        ExponentialDetector::concave = concave;
        lab::BandCompressor<ExponentialDetector, LinearGain> comp;
        comp.prepare(kBand, 48000.0, sharedTables(), eng::kReferenceSolverTolerances);
        comp.step(ExponentialDetector::x);
        REQUIRE(comp.status().ok());
        const gen::BandParameters& p = gen::kBandParameters[kBand - 1];
        CHECK(std::fabs(comp.controlVolts() - p.baselineControlV - 0.3) <= 1e-12);
        const char* shape = concave ? "concave" : "convex";
        MESSAGE(shape << ": Illinois evaluations " << comp.stats().maxEvaluations);
        CHECK(comp.stats().maxEvaluations <= 30);
    }
}

TEST_CASE("decision 7: a detector returning c + 1 records no bracket, NaN everywhere, then stops solving") {
    LinearGain::kappa = 0.5;
    PlusOneDetector::x = 0.1;
    lab::BandCompressor<PlusOneDetector, LinearGain> comp;
    comp.prepare(kBand, 48000.0, sharedTables(), eng::kReferenceSolverTolerances);
    const double y = comp.step(PlusOneDetector::x);
    CHECK(std::isnan(y));
    CHECK(comp.status().failure == lab::SolveFailure::noLoopBracket);
    CHECK(comp.status().band == kBand);
    CHECK(comp.status().sampleIndex == 0);
    CHECK(comp.status().value == PlusOneDetector::x);
    CHECK(std::isnan(comp.controlVolts()));
    const lab::DetectorSample& s = comp.lastSample();
    CHECK((std::isnan(s.tp67) && std::isnan(s.tp66) && std::isnan(s.tp65) && std::isnan(s.line)));
    const std::int64_t trials = comp.detector().trials;
    CHECK(trials >= 20);  // a, then one per doubling up to 1e3 V
    CHECK(std::isnan(comp.step(PlusOneDetector::x)));
    CHECK(comp.detector().trials == trials);
    CHECK(comp.status().failure == lab::SolveFailure::noLoopBracket);
}

TEST_CASE("decision 7: a drive beyond the limiter table records it, NaN everywhere") {
    lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
    comp.prepare(kBand, 48000.0, sharedTables(), eng::kReferenceSolverTolerances);
    for (int n = 0; n < 10; ++n) {
        CHECK(std::isfinite(comp.step(0.01)));
    }
    const double top = sharedTables().band(kBand).drive.back();
    CHECK(std::isnan(comp.step(10.0 * top)));
    CHECK(comp.status().failure == lab::SolveFailure::limiterDriveBeyondTable);
    CHECK(comp.status().sampleIndex == 10);
    CHECK(std::fabs(comp.status().value) > top);
    CHECK(std::isnan(comp.controlVolts()));
    CHECK(std::isnan(comp.lastSample().line));
    CHECK(std::isnan(comp.step(0.01)));
}

TEST_CASE("a prepare that throws leaves the compressor not prepared: every step is NaN") {
    lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
    comp.prepare(kBand, 48000.0, sharedTables(), eng::kReferenceSolverTolerances);
    CHECK(std::isfinite(comp.step(0.01)));
    CHECK_THROWS_AS(comp.prepare(kBand, 32000.0, sharedTables(), eng::kReferenceSolverTolerances), std::invalid_argument);
    CHECK(comp.status().failure == lab::SolveFailure::notPrepared);
    CHECK(std::isnan(comp.step(0.01)));
    CHECK(std::isnan(comp.controlVolts()));
    CHECK(std::isnan(comp.lastSample().line));
}

TEST_CASE("the real detector at x = 0 for 0.2 s keeps the control line within 1 uV of the baseline") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
        comp.prepare(band, 48000.0, sharedTables(), eng::kReferenceSolverTolerances);
        const double baseline = gen::kBandParameters[band - 1].baselineControlV;
        double largest = 0.0;
        for (int n = 0; n < 9600; ++n) {
            const double y = comp.step(0.0);
            REQUIRE(comp.status().ok());
            CHECK(y == 0.0);
            largest = std::max(largest, std::fabs(comp.controlVolts() - baseline));
        }
        MESSAGE("band " << band << ": largest |controlVolts - baseline| " << largest << " V");
        CHECK(largest <= 1e-6);
    }
}

}  // TEST_SUITE

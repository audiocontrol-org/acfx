// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-detector-test.cpp: the real-time engine's reduced detector system and its
// Newton solve (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 3).
//
// Models, each expectation from the plan unless marked:
//   - the Jacobian against central finite differences of the rows (step 1e-6 V), at rest, at a
//     forward-biased point (junctions 0.45-0.5 V) and at a loud-transient state (the +9.5 dBV
//     15 kHz burst's sample with the largest drive): every entry within 1e-6 of its row's largest
//     entry. The drive law there is analytic (D = 2·sin(l) + 0.3·l), so its slope is exact;
//   - the fixed pivot order over every converged state of a +9.5 dBV 15 kHz burst per band (30 ms
//     on, 30 ms off, 0.12 s at 48 kHz, the band's input directly): no pivot below 1e-12 of its
//     row's scale and the 1-norm condition estimate under 1e12 (the same 1e-12 ratio); the growth
//     factor, the largest condition estimate and the smallest pivot ratio are printed. The loop's
//     drive law here is a test copy of the lab compressor's φ (band-compressor.h phi: the
//     attenuator at baseline + the line's departure, the make-up section, the limiter, the mix and
//     the drive gain), its slope a central difference in the line (1e-7 V); every sample must
//     converge (Task 4 makes this law the engine's own);
//   - the trust region: on a constructed reversal the taken line step is half the proposed one; a
//     same-direction step after it doubles the allowance; a reversal under kReversalFloorV (1 mV) is
//     not one;
//   - the cap: a loud first sample with the cap set to 2 records iterationCap, 2 iterations, by value;
//   - (review, 2026-12-16) a NaN drive is reported as nonFiniteIterate on the first iteration (the
//     rows are checked finite before the solve), with lastMaxStepV NaN, not as a singular pivot;
//   - (review, 2026-12-16) the step tolerance pinned: at every converged sample of the +9.5 dBV
//     15 kHz burst per band, the reduced rows re-evaluated at the solution (the drive at its line)
//     are within the lab's own KCL limits (checkSolution's kclLimitA at the same node voltages:
//     1e-12 A + 16·ε·Σ|branch currents|). Measured worst ratio about 0.1 at 1e-7 V over the fixture
//     bursts; a 1e-5 V tolerance gives about 2.6e3 and fails. (The lab's check by the exact laws
//     reads about 1e2 here: the tables' own error, 5e-7 relative, which the fidelity tests bound.)
//   - the rest: the reduced system in rest mode, started at the lab's rest, reproduces it within
//     1e-9 V on every node;
//   - (added) at a fixed drive per sample (slope 0) the reduced system follows the lab's
//     DetectorCircuit, sample by sample, over a 2 V 1 kHz drive at 48 kHz, every node within 1e-6 V:
//     the same equations, with only the tables' error between them (about 1e-7 relative or less).
// Omits: the band compressor and the encoder (Tasks 4-5), fidelity against the lab's compressor.
// Reference: core/primitives/a-type-encoder/realtime-detector-system.h, realtime-detector-newton.h,
//   detector-circuit.h, band-compressor.h.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/detector-circuit.h"
#include "primitives/a-type-encoder/gain-stage.h"
#include "primitives/a-type-encoder/realtime-detector-newton.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;
using L = eng::RealtimeLayout;

constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;

const eng::StringTables& sharedStringTables() {
    static const eng::StringTables tables = [] {
        eng::StringTables t;
        t.build();
        return t;
    }();
    return tables;
}

const eng::LimiterTables& sharedLimiterTables() {
    static const eng::LimiterTables tables = [] {
        eng::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

lab::DetectorRest<lab::DriveNode::splitter> restOf(int band) {
    return lab::solveDetectorRest<lab::DriveNode::splitter>(lab::detectorElementsForBand(band), eng::kReferenceSolverTolerances);
}

struct AnalyticDrive {
    eng::DriveSample operator()(double l) const noexcept {
        return {2.0 * std::sin(l) + 0.3 * l, 2.0 * std::cos(l) + 0.3};
    }
};

// A test copy of the lab compressor's φ (band-compressor.h phi) as a law of the absolute line.
struct LoopDrive {
    eng::GainStage* gain;
    double baseline, restLine, wIn, wOut, driveGain, x;
    double at(double l) const noexcept {
        const double u = gain->attenuatorFactor(baseline + (l - restLine)) * x;
        const double y = gain->clip(gain->g0() * gain->makeupTrial(u));
        return driveGain * (wIn * x + wOut * y);
    }
    double u(double l) const noexcept {
        return gain->attenuatorFactor(baseline + (l - restLine)) * x;
    }
    eng::DriveSample operator()(double l) const noexcept {
        return {at(l), (at(l + 1e-7) - at(l - 1e-7)) / 2e-7};
    }
};

// The worst |J − J_fd| over each row's largest |J|, at x under mode and drive.
template <class Drive>
double jacobianError(const lab::DetectorElements& e, const lab::StepMode& mode, const Drive& drive, const eng::RealtimeUnknowns& x) {
    eng::StringTableStats stats;
    eng::RealtimeSystem s{}, plus{}, minus{};
    eng::evaluateRealtimeSystem(s, e, sharedStringTables(), stats, mode, drive(x.node[L::line]), x);
    double worst = 0.0;
    for (int c = 0; c < L::nodes; ++c) {
        const double h = 1e-6;
        eng::RealtimeUnknowns xp = x, xm = x;
        xp.node[static_cast<std::size_t>(c)] += h;
        xm.node[static_cast<std::size_t>(c)] -= h;
        eng::evaluateRealtimeSystem(plus, e, sharedStringTables(), stats, mode, drive(xp.node[L::line]), xp);
        eng::evaluateRealtimeSystem(minus, e, sharedStringTables(), stats, mode, drive(xm.node[L::line]), xm);
        for (int r = 0; r < L::nodes; ++r) {
            double scale = 0.0;
            for (int k = 0; k < L::nodes; ++k) scale = std::max(scale, std::fabs(s.jac[static_cast<std::size_t>(r * 6 + k)]));
            const double fd = (plus.f[static_cast<std::size_t>(r)] - minus.f[static_cast<std::size_t>(r)]) / (2.0 * h);
            worst = std::max(worst, std::fabs(fd - s.jac[static_cast<std::size_t>(r * 6 + c)]) / scale);
        }
    }
    CHECK(stats.outOfRange == 0);
    return worst;
}

struct Conditioning {
    double growth, condition, pivotRatio;
};

// The natural-order factorisation's growth factor, 1-norm condition estimate (exact inverse) and
// smallest |pivot| over its row's largest |entry|.
Conditioning conditioning(const std::array<double, 36>& jac) {
    std::array<double, 36> a = jac;
    double maxA = 0.0;
    std::array<double, 6> rowScale{};
    for (int r = 0; r < 6; ++r)
        for (int c = 0; c < 6; ++c) {
            maxA = std::max(maxA, std::fabs(jac[static_cast<std::size_t>(r * 6 + c)]));
            rowScale[static_cast<std::size_t>(r)] = std::max(rowScale[static_cast<std::size_t>(r)], std::fabs(jac[static_cast<std::size_t>(r * 6 + c)]));
        }
    double maxU = maxA, pivotRatio = 1e300;
    for (int c = 0; c < 6; ++c) {
        const double pivot = a[static_cast<std::size_t>(c * 6 + c)];
        pivotRatio = std::min(pivotRatio, std::fabs(pivot) / rowScale[static_cast<std::size_t>(c)]);
        for (int r = c + 1; r < 6; ++r) {
            const double m = a[static_cast<std::size_t>(r * 6 + c)] / pivot;
            for (int k = c; k < 6; ++k) {
                a[static_cast<std::size_t>(r * 6 + k)] -= m * a[static_cast<std::size_t>(c * 6 + k)];
                maxU = std::max(maxU, std::fabs(a[static_cast<std::size_t>(r * 6 + k)]));
            }
        }
    }
    double normA = 0.0, normInv = 0.0;
    for (int c = 0; c < 6; ++c) {
        double col = 0.0;
        for (int r = 0; r < 6; ++r) col += std::fabs(jac[static_cast<std::size_t>(r * 6 + c)]);
        normA = std::max(normA, col);
        std::array<double, 36> m = jac;
        std::array<double, 6> b{}, x{};
        b[static_cast<std::size_t>(c)] = 1.0;
        if (eng::solveFixedOrder6(m, b, x) >= 0) return {INFINITY, INFINITY, 0.0};
        double inv = 0.0;
        for (double v : x) inv += std::fabs(v);
        normInv = std::max(normInv, inv);
    }
    return {maxU / maxA, normA * normInv, pivotRatio};
}

// Runs x through the engine with the loop law at 48 kHz; per converged sample calls visit(elements,
// mode, drive law, solution, outcome). Returns the number of failed samples (it stops at the first).
template <class Visit>
int runBurst(int band, const std::vector<double>& input, const eng::RealtimeNewtonOptions& options, Visit visit) {
    const lab::DetectorElements e = lab::detectorElementsForBand(band);
    const auto rest = restOf(band);
    eng::GainStage gain;
    gain.prepare(band, kRate, sharedLimiterTables());
    const gen::BandParameters& p = gen::kBandParameters[band - 1];
    LoopDrive drive{&gain, p.baselineControlV, rest.line, p.detectorWeightInput, p.detectorWeightOutput,
                    p.amplifierGain * p.gainCorrection, 0.0};
    lab::StepMode mode = eng::realtimeRestStepMode(e, rest, kRate);
    eng::RealtimeUnknowns x = eng::realtimeUnknownsFromRest(rest);
    eng::RealtimeSystem s{};
    eng::StringTableStats stats;
    int failed = 0;
    for (double in : input) {
        drive.x = in;
        const eng::RealtimeNewtonOutcome out = eng::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, drive, x, options);
        if (out.result != eng::RealtimeNewtonResult::converged) {
            ++failed;
            break;
        }
        visit(e, mode, drive, x, out);
        const double l = x.node[L::line];
        gain.makeupAccept(drive.u(l));
        mode = eng::commitRealtimeStep(mode, e, x, drive.at(l));
    }
    return failed;
}

// The +9.5 dBV 15 kHz burst: 30 ms on, 30 ms off, 0.12 s at 48 kHz.
std::vector<double> loudBurst() {
    const double peak = std::sqrt(2.0) * std::pow(10.0, 9.5 / 20.0);
    const int samples = static_cast<int>(0.12 * kRate), half = static_cast<int>(0.03 * kRate);
    std::vector<double> x(static_cast<std::size_t>(samples));
    for (int n = 0; n < samples; ++n) x[static_cast<std::size_t>(n)] = (n / half) % 2 == 0 ? peak * std::sin(2.0 * kPi * 15000.0 * n / kRate) : 0.0;
    return x;
}

template <class Visit>
int runLoudBurst(int band, Visit visit) {
    return runBurst(band, loudBurst(), eng::RealtimeNewtonOptions{}, visit);
}

}  // namespace

TEST_SUITE("a-type-encoder realtime detector") {

TEST_CASE("the Jacobian matches central finite differences at rest, forward-biased and in a loud transient") {
    const int band = 2;
    const lab::DetectorElements e = lab::detectorElementsForBand(band);
    const auto rest = restOf(band);
    const lab::StepMode mode = eng::realtimeRestStepMode(e, rest, kRate);
    const AnalyticDrive analytic;
    const eng::RealtimeUnknowns atRest = eng::realtimeUnknownsFromRest(rest);
    eng::RealtimeUnknowns forward = atRest;
    const double p = rest.tp67;
    forward.node = {p + 0.48, p + 0.46, p, p - 0.95, p - 0.95 - 0.47, p - 0.95 - 0.47 - 0.95};
    forward.junction = {0.48 + 0.01, 0.46 - 0.01, 0.47 + 0.005};  // off the identities, so the f_d terms count
    const double eRest = jacobianError(e, mode, analytic, atRest);
    const double eForward = jacobianError(e, mode, analytic, forward);
    // The loud transient: the burst's sample with the largest |drive|, with its own mode and loop law.
    double worstDrive = -1.0, eLoud = 0.0;
    const int failed = runLoudBurst(band, [&](const lab::DetectorElements& el, const lab::StepMode& m, const LoopDrive& d,
                                              const eng::RealtimeUnknowns& x, const eng::RealtimeNewtonOutcome&) {
        const double dr = std::fabs(d.at(x.node[L::line]));
        if (dr > worstDrive) {
            worstDrive = dr;
            eLoud = jacobianError(el, m, analytic, x);
        }
    });
    REQUIRE(failed == 0);
    std::printf("realtime Jacobian: worst |J - FD| / row scale: rest %.2e, forward %.2e, loud (drive %.2f V) %.2e\n", eRest,
                eForward, worstDrive, eLoud);
    CHECK(eRest <= 1e-6);
    CHECK(eForward <= 1e-6);
    CHECK(eLoud <= 1e-6);
}

TEST_CASE("the fixed pivot order is conditioned over a +9.5 dBV 15 kHz burst in every band") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        double growth = 0.0, condition = 0.0, pivotRatio = 1e300;
        int maxIterations = 0;
        long samples = 0;
        const int failed = runLoudBurst(band, [&](const lab::DetectorElements& e, const lab::StepMode& m, const LoopDrive& d,
                                                  const eng::RealtimeUnknowns& x, const eng::RealtimeNewtonOutcome& out) {
            eng::StringTableStats stats;
            eng::RealtimeSystem s{};
            eng::evaluateRealtimeSystem(s, e, sharedStringTables(), stats, m, d(x.node[L::line]), x);
            const Conditioning c = conditioning(s.jac);
            growth = std::max(growth, c.growth);
            condition = std::max(condition, c.condition);
            pivotRatio = std::min(pivotRatio, c.pivotRatio);
            maxIterations = std::max(maxIterations, out.iterations);
            ++samples;
        });
        std::printf("realtime pivots, band %d: %ld states, growth factor %.3g, condition estimate %.3g, smallest pivot / row scale %.3g, "
                    "max iterations %d\n",
                    band, samples, growth, condition, pivotRatio, maxIterations);
        CHECK(failed == 0);
        CHECK(pivotRatio >= 1e-12);
        CHECK(condition < 1e12);
    }
}

TEST_CASE("the trust region halves the line step on a reversal and doubles the allowance otherwise") {
    eng::LineTrustRegion trust;
    CHECK(trust.scaleFor(1.0) == 1.0);    // the first step is free
    CHECK(trust.scaleFor(-0.8) == 0.5);   // a reversal: half the proposed step is taken (0.4 V)
    CHECK(trust.allowed() == 0.4);
    CHECK(trust.scaleFor(-0.6) == 1.0);   // same direction: the allowance doubles to 0.8 V
    CHECK(trust.allowed() == 0.8);
    CHECK(trust.scaleFor(5e-4) == 1.0);   // a sign change under 1 mV is convergence, not a reversal
    CHECK(trust.allowed() == 1.6);
    CHECK(trust.scaleFor(-2.0) == 0.5);   // a reversal again (the last taken step was +0.5 mV)
}

TEST_CASE("the cap records its failure by value") {
    const int band = 4;
    const lab::DetectorElements e = lab::detectorElementsForBand(band);
    const auto rest = restOf(band);
    lab::StepMode mode = eng::realtimeRestStepMode(e, rest, kRate);
    eng::RealtimeUnknowns x = eng::realtimeUnknownsFromRest(rest);
    eng::RealtimeSystem s{};
    eng::StringTableStats stats;
    const auto loud = [](double) noexcept { return eng::DriveSample{25.0, 0.0}; };
    eng::RealtimeNewtonOptions options;
    options.maxIterations = 2;
    const eng::RealtimeNewtonOutcome out = eng::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, loud, x, options);
    CHECK(out.result == eng::RealtimeNewtonResult::iterationCap);
    CHECK(out.iterations == 2);
    CHECK(out.pivotRow == -1);
    CHECK(out.lastMaxStepV > options.stepToleranceV);
}

TEST_CASE("a NaN drive is a non-finite iterate, not a singular pivot") {
    const int band = 2;
    const lab::DetectorElements e = lab::detectorElementsForBand(band);
    const auto rest = restOf(band);
    lab::StepMode mode = eng::realtimeRestStepMode(e, rest, kRate);
    eng::RealtimeUnknowns x = eng::realtimeUnknownsFromRest(rest);
    eng::RealtimeSystem s{};
    eng::StringTableStats stats;
    const auto nanDrive = [](double) noexcept { return eng::DriveSample{std::nan(""), 0.0}; };
    const eng::RealtimeNewtonOutcome out =
        eng::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, nanDrive, x, eng::RealtimeNewtonOptions{});
    CHECK(out.result == eng::RealtimeNewtonResult::nonFiniteIterate);
    CHECK(out.iterations == 1);
    CHECK(out.pivotRow == -1);
    CHECK(std::isnan(out.lastMaxStepV));
}

TEST_CASE("the converged rows are within the lab's KCL limits on a loud burst in every band") {
    using LL = lab::DetectorLayout<lab::DriveNode::splitter>;
    double worstAll = 0.0;
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::Workspace<lab::DriveNode::splitter> ws{};
        double worst = 0.0;
        const int failed = runLoudBurst(band, [&](const lab::DetectorElements& e, const lab::StepMode& m, const LoopDrive& d,
                                                  const eng::RealtimeUnknowns& x, const eng::RealtimeNewtonOutcome&) {
            const double drive = d.at(x.node[L::line]);
            std::array<double, LL::size> full{};
            for (int i = 0; i < L::nodes; ++i) full[static_cast<std::size_t>(i)] = x.node[static_cast<std::size_t>(i)];
            full[LL::d1] = x.junction[L::d1];
            full[LL::d2] = x.junction[L::d2];
            full[LL::vbe] = x.junction[L::vbe];
            const lab::ResidualCheck check = lab::checkSolution<lab::DriveNode::splitter>(ws, e, m, drive, full.data());
            eng::RealtimeSystem rows{};
            eng::StringTableStats stats;
            eng::evaluateRealtimeSystem(rows, e, sharedStringTables(), stats, m, eng::DriveSample{drive, 0.0}, x);
            for (std::size_t k = 0; k < 6; ++k) worst = std::max(worst, std::fabs(rows.f[k]) / check.kclLimitA[k]);
        });
        REQUIRE(failed == 0);
        MESSAGE("band " << band << ": worst |row| / lab KCL limit " << worst);
        worstAll = std::max(worstAll, worst);
        CHECK(worst <= 1.0);
    }
    std::printf("converged rows against the lab's KCL limits: worst ratio %.3e\n", worstAll);
}

TEST_CASE("in rest mode, started at the lab's rest, the reduced system reproduces it within 1e-9 V") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const auto rest = restOf(band);
        lab::StepMode mode = eng::realtimeRestStepMode(e, rest, kRate);
        mode.rest = true;
        eng::RealtimeUnknowns x = eng::realtimeUnknownsFromRest(rest);
        const eng::RealtimeUnknowns start = x;
        eng::RealtimeSystem s{};
        eng::StringTableStats stats;
        const AnalyticDrive unused;
        const eng::RealtimeNewtonOutcome out = eng::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, unused, x, {});
        REQUIRE(out.result == eng::RealtimeNewtonResult::converged);
        double worst = 0.0;
        for (int i = 0; i < L::nodes; ++i) worst = std::max(worst, std::fabs(x.node[static_cast<std::size_t>(i)] - start.node[static_cast<std::size_t>(i)]));
        std::printf("realtime rest, band %d: worst node departure %.2e V in %d iterations\n", band, worst, out.iterations);
        CHECK(worst <= 1e-9);
    }
}

TEST_CASE("at a fixed drive per sample the reduced system follows the lab's detector circuit") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::DetectorCircuit<lab::DriveNode::splitter> labDetector;
        labDetector.prepare(band, kRate, eng::kReferenceSolverTolerances);
        const lab::DetectorElements e = lab::detectorElementsForBand(band);
        const auto& rest = labDetector.rest();
        lab::StepMode mode = eng::realtimeRestStepMode(e, rest, kRate);
        eng::RealtimeUnknowns x = eng::realtimeUnknownsFromRest(rest);
        eng::RealtimeSystem s{};
        eng::StringTableStats stats;
        double worst = 0.0;
        bool allConverged = true;
        for (int n = 0; n < 2000; ++n) {
            const double drive = 2.0 * std::sin(2.0 * kPi * 1000.0 * n / kRate);
            labDetector.trial(drive);
            labDetector.accept();
            const auto fixed = [drive](double) noexcept { return eng::DriveSample{drive, 0.0}; };
            const eng::RealtimeNewtonOutcome out = eng::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, fixed, x, {});
            allConverged = allConverged && out.result == eng::RealtimeNewtonResult::converged;
            mode = eng::commitRealtimeStep(mode, e, x, drive);
            const auto& ref = labDetector.committedSolution();
            for (int i = 0; i < L::nodes; ++i) worst = std::max(worst, std::fabs(x.node[static_cast<std::size_t>(i)] - ref[static_cast<std::size_t>(i)]));
        }
        std::printf("realtime against the lab's detector, band %d: worst node difference %.2e V\n", band, worst);
        CHECK(labDetector.status().ok());
        CHECK(allConverged);
        CHECK(worst <= 1e-6);
    }
}

}  // TEST_SUITE

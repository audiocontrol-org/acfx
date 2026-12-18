// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-band-compressor-test.cpp: the real-time engine's band compressor, the
// loop's line solved jointly with the reduced detector (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 4).
//
// Models, each expectation derived here or from the plan:
//   - silence: the real core and gain stage at x = 0 for 0.2 s keep controlVolts() within 1 uV of
//     baselineControlV (the lab compressor's bound), y = 0 exactly;
//   - (added) the gain stage's slopes against central differences of the lab GainStage's own laws:
//     the limiter's segment slope inside a segment, the attenuator slope, b0 (each within 1e-6
//     relative; the attenuator's by 1e-4 relative, a 1e-7 difference against a 1e-4 one);
//   - with a test-only linear core (line' = α·L + β·|D|, solved by Newton on l − α·L − β·|D(l)|
//     with the law's slope) and the lab test's linear gain stage (factor 1 − κ·(Vc − baseline), no
//     clipping, g0 = 1, M̂ = 1), D = A·x·(w_in + w_out·(1 − κ·c)), so for x > 0 the fixed point is
//     c = (α·L + β·A·x·(w_in + w_out))/(1 + β·A·x·w_out·κ) from the committed L (read back from
//     controlVolts() each sample): the control line within 1e-12 V, y = x·(1 − κ·c). D is linear
//     in l, so an exact slope converges in two iterations (one step, one step under tolerance):
//     every sample in the histogram's bin 2 (a wrong slope sign or factor takes more);
//   - decision 7: the cap (2 iterations) on a loud first sample records notConverged by value
//     (iterations 2, the input), NaN on every output, then solves nothing; a converged drive
//     beyond the limiter table records limiterDriveBeyondTable with the drive (1e6 V; 10× the
//     table's top drive at the input converges inside it, the iterates under the extension); a core's singular pivot and
//     non-finite iterate map to their own failures by value (the pivot's column); a prepare that
//     throws leaves the compressor notPrepared; a re-prepare clears a failure and the stats;
//   - against the lab's BandCompressor on the 24 fixture bursts (48 kHz, each band at six levels):
//     max|Δy| ≤ 8.7e-4 × peak|y_lab| per trace, both sides ok; ε = max|Δy|/peak printed per trace,
//     with the iteration histogram, the limited iterations and the out-of-table count;
//   - (added) the trust region's test-only switch (RealtimeNewtonOptions::lineTrustRegion, for plan
//     Task 6) reaches the solve: on band 4's 0 dBV burst both settings converge on every sample and
//     their iteration totals differ (measured: means 7.13 on, 6.40 off), each printed.
// Omits: the encoder (Task 5); the stress set and the rates (Task 6).
// Reference: core/primitives/a-type-encoder/realtime-band-compressor.h, band-compressor.h,
//   tests/core/a-type-encoder-band-compressor-test.cpp.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/band-compressor.h"
#include "primitives/a-type-encoder/realtime-band-compressor.h"
#include "support/a-type-encoder-reference.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

constexpr int kBand = 2;
constexpr double kRate = 48000.0;

const lab::LimiterTables& sharedLimiterTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

const eng::StringTables& sharedStringTables() {
    static const eng::StringTables tables = [] {
        eng::StringTables t;
        t.build();
        return t;
    }();
    return tables;
}

double driveGain() {
    const gen::BandParameters& p = gen::kBandParameters[kBand - 1];
    return p.amplifierGain * p.gainCorrection;
}

// The lab test's linear gain stage, with its slopes.
struct LinearGain {
    static inline double kappa = 0.0;
    double baseline = 0.0;
    void prepare(int band, double, const lab::LimiterTables&) { baseline = gen::kBandParameters[band - 1].baselineControlV; }
    double attenuatorFactor(double controlV) const noexcept { return 1.0 - kappa * (controlV - baseline); }
    double attenuatorSlope(double) const noexcept { return -kappa; }
    double clip(double v) noexcept { return v; }
    double clipIterate(double v) noexcept { return v; }
    eng::ClipSample clipIterateWithSlope(double v) noexcept { return {v, 1.0}; }
    long extendedEvaluations() const noexcept { return 0; }
    double clipSlope(double) const noexcept { return 1.0; }
    std::array<double, 2> attenuatorCornerControlVolts() const noexcept {
        return {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    }
    double g0() const noexcept { return 1.0; }
    double makeupTrial(double u) const noexcept { return u; }
    double makeupGain() const noexcept { return 1.0; }
    void makeupAccept(double) noexcept {}
    bool limiterFailed() const noexcept { return false; }
    double failedDrive() const noexcept { return 0.0; }
};

// line' = α·L + β·|D(l)|, solved by Newton with the law's slope; or, with forced set, the given
// failure after 7 iterations (pivot row 3).
struct LinearCore {
    static inline double alpha = 0.0;
    static inline double beta = 0.0;
    static inline bool forced = false;
    static inline eng::RealtimeNewtonResult forcedResult = eng::RealtimeNewtonResult::converged;
    double committed = 0.0, solved = 0.0;
    eng::RealtimeNewtonOptions options{};
    eng::StringTableStats stats{};
    void prepare(int, double, const eng::StringTables&, const eng::RealtimeNewtonOptions& o) {
        committed = solved = 0.0;
        options = o;
    }
    template <class Law>
    eng::RealtimeNewtonOutcome solve(Law& law, const eng::LineCorners&) noexcept {
        if (forced) return {forcedResult, 7, 0, forcedResult == eng::RealtimeNewtonResult::singularPivot ? 3 : -1, 0.0};
        eng::RealtimeNewtonOutcome out{eng::RealtimeNewtonResult::iterationCap, 0, 0, -1, 0.0};
        double l = committed;
        for (int it = 0; it < options.maxIterations; ++it) {
            out.iterations = it + 1;
            const eng::DriveSample d = law(l);
            const double g = l - alpha * committed - beta * std::fabs(d.drive);
            const double slope = 1.0 - beta * (d.drive < 0.0 ? -1.0 : 1.0) * d.slope;
            const double dl = -g / slope;
            l += dl;
            out.lastMaxStepV = std::fabs(dl);
            if (std::fabs(dl) < options.stepToleranceV) {
                out.result = eng::RealtimeNewtonResult::converged;
                break;
            }
        }
        solved = l;
        return out;
    }
    // The rescue seam (design §4b): a forced cap is not rescued (a failure after 1 iteration), so
    // the forced failures stay the core's.
    template <class Law>
    eng::RealtimeNewtonOutcome rescue(Law&) noexcept {
        return {eng::RealtimeNewtonResult::iterationCap, 1, 0, -1, 0.0};
    }
    double solvedLine() const noexcept { return solved; }
    void commit(double) noexcept { committed = solved; }
    double restLine() const noexcept { return 0.0; }
    double line() const noexcept { return committed; }
    lab::DetectorSample sample() const noexcept { return {0.0, 0.0, 0.0, committed}; }
    const eng::StringTableStats& tableStats() const noexcept { return stats; }
};

using Engine = eng::RealtimeBandCompressor<>;
using LinearEngine = eng::RealtimeBandCompressor<LinearCore, LinearGain>;

bool allNaN(const lab::DetectorSample& s) {
    return std::isnan(s.tp67) && std::isnan(s.tp66) && std::isnan(s.tp65) && std::isnan(s.line);
}

std::string histogram(const eng::RealtimeLoopStats& s) {
    std::string out;
    for (std::size_t k = 0; k < s.iterationHistogram.size(); ++k) {
        if (s.iterationHistogram[k] == 0) continue;
        out += " " + std::to_string(k) + ":" + std::to_string(s.iterationHistogram[k]);
    }
    return out;
}

}  // namespace

TEST_SUITE("a-type-encoder real-time band compressor") {

TEST_CASE("silence holds the control line at its baseline") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        Engine comp;
        comp.prepare(band, kRate, sharedLimiterTables(), sharedStringTables());
        const double baseline = gen::kBandParameters[band - 1].baselineControlV;
        double largest = 0.0;
        for (int n = 0; n < 9600; ++n) {
            const double y = comp.step(0.0);
            REQUIRE(comp.status().ok());
            CHECK(y == 0.0);
            largest = std::max(largest, std::fabs(comp.controlVolts() - baseline));
        }
        MESSAGE("band " << band << ": largest |controlVolts - baseline| " << largest << " V; iterations" << histogram(comp.stats()));
        CHECK(largest <= 1e-6);
    }
}

TEST_CASE("the gain stage's slopes match differences of the lab gain stage's laws") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::GainStage labGain;
        labGain.prepare(band, kRate, sharedLimiterTables());
        eng::RealtimeGainStage gain;
        gain.prepare(band, kRate, sharedLimiterTables());
        const eng::LimiterTable& t = sharedLimiterTables().band(band);
        for (std::size_t i = 1; i + 1 < t.drive.size(); i += t.drive.size() / 37) {
            const double mid = 0.5 * (t.drive[i] + t.drive[i + 1]);
            const double h = 1e-4 * (t.drive[i + 1] - t.drive[i]);
            for (double s : {mid, -mid}) {
                const double fd = (labGain.clip(s + h) - labGain.clip(s - h)) / (2.0 * h);
                CHECK(std::fabs(gain.clipSlope(s) - fd) <= 1e-6 * std::fabs(fd));
            }
        }
        CHECK_FALSE(labGain.limiterFailed());
        const double baseline = gen::kBandParameters[band - 1].baselineControlV;
        for (double c : {-0.5, -0.1, 0.0, 0.2, 0.6, 1.5}) {
            const double vc = baseline + c;
            const double fd = (labGain.attenuatorFactor(vc + 1e-4) - labGain.attenuatorFactor(vc - 1e-4)) / 2e-4;
            CHECK(std::fabs(gain.attenuatorSlope(vc) - fd) <= 1e-4 * std::max(std::fabs(fd), 1e-3));
        }
        CHECK(std::fabs(gain.makeupGain() - (labGain.makeupTrial(1.0) - labGain.makeupTrial(0.0))) <= 1e-15);
    }
}

TEST_CASE("a linear core and gain stage: the control line is the closed-form fixed point") {
    LinearCore::alpha = 0.9;
    LinearCore::beta = 0.01;
    LinearCore::forced = false;
    LinearGain::kappa = 0.5;
    LinearEngine comp;
    comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables());
    const gen::BandParameters& p = gen::kBandParameters[kBand - 1];
    const double a = driveGain();
    double largest = 0.0;
    for (int n = 0; n < 400; ++n) {
        const double line = comp.controlVolts() - p.baselineControlV;
        const double x = 0.05 + 0.04 * std::sin(0.05 * n);
        const double want = (LinearCore::alpha * line + LinearCore::beta * a * x * (p.detectorWeightInput + p.detectorWeightOutput)) /
                            (1.0 + LinearCore::beta * a * x * p.detectorWeightOutput * LinearGain::kappa);
        const double y = comp.step(x);
        REQUIRE(comp.status().ok());
        largest = std::max(largest, std::fabs((comp.controlVolts() - p.baselineControlV) - want));
        CHECK(y == doctest::Approx(x * (1.0 - LinearGain::kappa * want)).epsilon(1e-9));
    }
    MESSAGE("largest fixed-point difference " << largest << " V; iterations" << histogram(comp.stats()));
    CHECK(largest <= 1e-12);
    const eng::RealtimeLoopStats& s = comp.stats();
    CHECK(s.samples == 400);
    CHECK(s.iterationHistogram[2] == 400);
    CHECK(s.maxIterations == 2);
    CHECK(s.totalIterations == 800);
    CHECK(s.limitedIterations == 0);
}

TEST_CASE("decision 7: the cap records notConverged by value, NaN everywhere, then stops solving") {
    // The reduced solve capped at 2 and its rescue at 1 (design §4b): both fail, the rescue's
    // outcome recorded.
    eng::RealtimeNewtonOptions capped;
    capped.maxIterations = 2;
    capped.rescueMaxIterations = 1;
    Engine comp;
    comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables(), capped);
    const double x = 3.0;
    CHECK(std::isnan(comp.step(x)));
    CHECK(comp.status().failure == lab::SolveFailure::notConverged);
    CHECK(comp.status().band == kBand);
    CHECK(comp.status().sampleIndex == 0);
    CHECK(comp.status().newtonIterations == 1);
    CHECK(comp.stats().rescues == 1);
    CHECK(comp.status().pivotColumn == -1);
    CHECK(comp.status().value == x);
    CHECK(std::isnan(comp.controlVolts()));
    CHECK(allNaN(comp.lastSample()));
    CHECK(std::isnan(comp.step(0.0)));
    CHECK(comp.status().sampleIndex == 0);
    CHECK(comp.stats().samples == 0);
    // A re-prepare clears the failure and the stats.
    comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables());
    CHECK(comp.status().ok());
    CHECK(std::isfinite(comp.step(x)));
    CHECK(comp.stats().samples == 1);
}

TEST_CASE("decision 7: a drive beyond the limiter table records it, NaN everywhere") {
    Engine comp;
    comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables());
    for (int n = 0; n < 10; ++n) CHECK(std::isfinite(comp.step(0.01)));
    const double top = sharedLimiterTables().band(kBand).drive.back();
    // 10·top converges inside the table (the extension steers the iterates; operator,
    // 2026-12-16); 1e6 V converges beyond it (the corner-snapping test's construction).
    CHECK(std::isfinite(comp.step(10.0 * top)));
    CHECK(comp.stats().largestConvergedLimiterDrive <= top);
    CHECK(std::isnan(comp.step(1e6)));
    CHECK(comp.status().failure == lab::SolveFailure::limiterDriveBeyondTable);
    CHECK(comp.status().sampleIndex == 11);
    CHECK(std::fabs(comp.status().value) > top);
    CHECK(std::isnan(comp.controlVolts()));
    CHECK(allNaN(comp.lastSample()));
    CHECK(std::isnan(comp.step(0.01)));
}

TEST_CASE("decision 7: a core's singular pivot and non-finite iterate are recorded by value") {
    LinearCore::forced = true;
    for (auto [result, failure] : {std::pair{eng::RealtimeNewtonResult::singularPivot, lab::SolveFailure::singularPivot},
                                   std::pair{eng::RealtimeNewtonResult::nonFiniteIterate, lab::SolveFailure::nonFiniteIterate},
                                   std::pair{eng::RealtimeNewtonResult::iterationCap, lab::SolveFailure::notConverged}}) {
        CAPTURE(eng::solveFailureName(failure));
        LinearCore::forcedResult = result;
        LinearEngine comp;
        comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables());
        CHECK(std::isnan(comp.step(0.25)));
        CHECK(comp.status().failure == failure);
        // A cap goes to the rescue (design §4b), whose failure (the seam's, after 1 iteration) is recorded.
        CHECK(comp.status().newtonIterations == (failure == lab::SolveFailure::notConverged ? 1 : 7));
        CHECK(comp.stats().rescues == (failure == lab::SolveFailure::notConverged ? 1 : 0));
        // The record names whose system failed: the rescue's (13 unknowns) or the reduced solve's (6).
        CHECK(comp.status().rescueSystem == (failure == lab::SolveFailure::notConverged));
        CHECK(comp.status().pivotColumn == (failure == lab::SolveFailure::singularPivot ? 3 : -1));
        CHECK(comp.status().value == 0.25);
        CHECK(std::isnan(comp.controlVolts()));
        CHECK(allNaN(comp.lastSample()));
    }
    LinearCore::forced = false;
}

TEST_CASE("a prepare that throws leaves the compressor not prepared: every step is NaN") {
    Engine comp;
    comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables());
    CHECK(std::isfinite(comp.step(0.01)));
    CHECK_THROWS_AS(comp.prepare(kBand, 32000.0, sharedLimiterTables(), sharedStringTables()), std::invalid_argument);
    CHECK(comp.status().failure == lab::SolveFailure::notPrepared);
    CHECK(std::isnan(comp.step(0.01)));
    CHECK(std::isnan(comp.controlVolts()));
    CHECK(allNaN(comp.lastSample()));
    const eng::StringTables unbuilt;
    CHECK_THROWS_AS(comp.prepare(kBand, kRate, sharedLimiterTables(), unbuilt), std::invalid_argument);
    CHECK_THROWS_AS(comp.prepare(5, kRate, sharedLimiterTables(), sharedStringTables()), std::invalid_argument);
    eng::RealtimeNewtonOptions none;
    none.maxIterations = 0;
    CHECK_THROWS_AS(comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables(), none), std::invalid_argument);
    // The rescue's cap may not exceed the one the stated worst case is bounded by (design §4b).
    eng::RealtimeNewtonOptions overCap;
    overCap.rescueMaxIterations = eng::kRealtimeRescueIterations + 1;
    CHECK_THROWS_AS(comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables(), overCap), std::invalid_argument);
    eng::RealtimeNewtonOptions noRescue;
    noRescue.rescueMaxIterations = 0;
    CHECK_THROWS_AS(comp.prepare(kBand, kRate, sharedLimiterTables(), sharedStringTables(), noRescue), std::invalid_argument);
    CHECK(std::isnan(Engine{}.step(0.01)));
}

TEST_CASE("against the lab's compressor on the 24 fixture bursts: max|dy| <= 8.7e-4 x peak") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    const js::Document& bursts = js::member(doc, "bursts", "fixture");
    REQUIRE(js::doubleMember(bursts, "sampleRateHz", "bursts") == kRate);
    const js::Document& traces = js::asArray(js::member(bursts, "traces", "bursts"), "bursts.traces");
    REQUIRE(traces.size() == 24);
    std::array<double, 4> worstPerBand{};
    for (std::size_t t = 0; t < traces.size(); ++t) {
        const std::string ctx = "bursts.traces[" + std::to_string(t) + "]";
        const int band = static_cast<int>(js::integerMember(traces[t], "band", ctx));
        const double level = js::doubleMember(traces[t], "levelDbv", ctx);
        const std::vector<double> x = js::asDoubleArray(js::member(traces[t], "x", ctx), ctx + ".x");
        REQUIRE(x.size() == 2880);
        lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> labComp;
        labComp.prepare(band, kRate, sharedLimiterTables(), eng::kReferenceSolverTolerances);
        Engine comp;
        comp.prepare(band, kRate, sharedLimiterTables(), sharedStringTables());
        double peak = 0.0, worst = 0.0;
        for (double in : x) {
            const double yLab = labComp.step(in);
            const double y = comp.step(in);
            peak = std::max(peak, std::fabs(yLab));
            worst = std::max(worst, std::fabs(y - yLab));
        }
        CAPTURE(band);
        CAPTURE(level);
        REQUIRE(labComp.status().ok());
        REQUIRE(comp.status().ok());
        const double eps = worst / peak;
        worstPerBand[static_cast<std::size_t>(band - 1)] = std::max(worstPerBand[static_cast<std::size_t>(band - 1)], eps);
        const eng::RealtimeLoopStats& s = comp.stats();
        std::printf("burst band %d %+6.1f dBV: eps %.3e (max|dy| %.3e, peak %.3e); iterations mean %.2f max %d, "
                    "limited %lld, out-of-table %ld; histogram%s\n",
                    band, level, eps, worst, peak, static_cast<double>(s.totalIterations) / static_cast<double>(s.samples),
                    s.maxIterations, static_cast<long long>(s.limitedIterations), s.outOfTableEvaluations, histogram(s).c_str());
        CHECK(worst <= 8.7e-4 * peak);
    }
    for (int b = 0; b < 4; ++b) std::printf("band %d: worst eps %.3e\n", b + 1, worstPerBand[static_cast<std::size_t>(b)]);
}

TEST_CASE("the trust region's test switch reaches the solve") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    const js::Document& traces = js::asArray(js::member(js::member(doc, "bursts", "fixture"), "traces", "bursts"), "bursts.traces");
    std::vector<double> x;
    for (std::size_t t = 0; t < traces.size(); ++t) {
        const std::string ctx = "bursts.traces[" + std::to_string(t) + "]";
        if (js::integerMember(traces[t], "band", ctx) == 4 && js::doubleMember(traces[t], "levelDbv", ctx) == 0.0) {
            x = js::asDoubleArray(js::member(traces[t], "x", ctx), ctx + ".x");
        }
    }
    REQUIRE(x.size() == 2880);
    std::array<std::int64_t, 2> totals{};
    for (bool on : {true, false}) {
        eng::RealtimeNewtonOptions options;
        options.lineTrustRegion = on;
        Engine comp;
        comp.prepare(4, kRate, sharedLimiterTables(), sharedStringTables(), options);
        for (double in : x) comp.step(in);
        REQUIRE(comp.status().ok());
        totals[on ? 0 : 1] = comp.stats().totalIterations;
        std::printf("band 4 0 dBV, trust region %s: iterations mean %.2f max %d, limited %lld; histogram%s\n", on ? "on" : "off",
                    static_cast<double>(comp.stats().totalIterations) / static_cast<double>(comp.stats().samples),
                    comp.stats().maxIterations, static_cast<long long>(comp.stats().limitedIterations), histogram(comp.stats()).c_str());
    }
    CHECK(totals[0] != totals[1]);
}

}  // TEST_SUITE

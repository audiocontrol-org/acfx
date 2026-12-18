// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-corner-snapping-test.cpp: the real-time engine's robustness amendment
// (operator, 2026-12-16; plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md,
// Task 6 amendment; design docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md
// §4 and §5a): corner snapping on the attenuator's pinch-off corners and the limiter extension for
// Newton's iterates.
//
// Models, each expectation from the operator's decision or derived here:
//   - the failing case of Task 6's first run: a −30 dBV 20.48 kHz tone burst from silence (50 ms
//     on, the comparison set's tone burst) at 44.1, 48, 96 and 192 kHz, through stock, studio, band
//     3 alone and band 4 alone: every band ok on every sample (the first run's engine recorded
//     notConverged at samples 5-7 at 44.1 and 48 kHz);
//   - the corner lines: each FET's channel opens where 1 − Vgs/Vp = 0, Vgs = gateScale·Vc −
//     sourceVolts (gain-stage.h), so at Vc = (Vp + sourceVolts)/gateScale, computed here from the
//     generated constants; the gain stage's corners equal these to rounding (1e-12 V), and the lab's
//     attenuator law has a slope discontinuity there (its one-sided slopes over 1e-6 V differ by
//     more than 1e-2 /V at every corner of every band; review, 2026-12-16: measured, the smaller
//     jump is 3.4 /V). The
//     compressor's corner lines are the absolute lines restLine + (Vc − baselineControlV), sorted;
//   - the snapping rule on constructed steps (snapLineStep): a line step from l0 that would cross a
//     corner is scaled to land on it (of two crossed, the lower: the first of the ascending
//     corners, the rule the investigation measured); a step that stops
//     short, an absent corner (NaN), or a start on the corner (within kCornerArrivalV) leaves the
//     scale alone; on a fixed-drive solve whose line passes a corner placed between the start and
//     the root, the solve snaps at least once and reaches the same root as without corners (every
//     node within 1e-9 V);
//   - the limiter extension: inside the table clipIterate equals the lab's clip; at and beyond the
//     top it is v_T + g_T·(|s| − T), odd, v_T the table's last node and g_T its last segment's slope
//     (read from the table here); continuous in value at T (within 1e-12 V) and in slope (the
//     segment slope just inside equals the slope beyond, exactly); strictly increasing over
//     [0, 4T] on a grid; clipIterate beyond the table records nothing (limiterFailed stays false),
//     and counts each such evaluation; clip there still records the failure;
//   - decision 7 on the converged drive: a constant pin-10 input of 1e6 V from silence on band 2
//     converges (its iterates beyond the table use the extension) at a drive beyond the table:
//     limiterDriveBeyondTable recorded by value (the drive, |value| > T), NaN after. A loud input
//     whose converged drive stays inside the table (+40 dBV 20 kHz sine at band 4) runs ok,
//     with its largest converged drive inside the table.
// Omits: the comparison set's fidelity (the fidelity test), the cost (the benchmark).
// Reference: core/primitives/a-type-encoder/realtime-band-compressor.h, realtime-detector-newton.h,
//   gain-stage.h.

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/gain-stage.h"
#include "labs/a-type-encoder/detector-circuit.h"
#include "primitives/a-type-encoder/realtime-encoder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

namespace {

namespace lab = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;
using L = lab::RealtimeLayout;

constexpr double kPi = 3.14159265358979323846;
constexpr std::array<double, 4> kRatesHz{44100.0, 48000.0, 96000.0, 192000.0};

const lab::LimiterTables& sharedLimiterTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

const lab::StringTables& sharedStringTables() {
    static const lab::StringTables tables = [] {
        lab::StringTables t;
        t.build();
        return t;
    }();
    return tables;
}

// The generated line configurations in their order: stock, studio trick, all off, bands 1-4 alone.
std::array<bool, 4> configuration(int c) {
    return {gen::kLineConfigurationBandsOn[c][0], gen::kLineConfigurationBandsOn[c][1], gen::kLineConfigurationBandsOn[c][2],
            gen::kLineConfigurationBandsOn[c][3]};
}

using Engine = lab::RealtimeBandCompressor<>;

}  // namespace

TEST_SUITE("a-type-encoder real-time corner snapping") {

TEST_CASE("the −30 dBV 20.48 kHz tone burst converges at every rate, stock, studio, band 3 and band 4") {
    const double peak = std::sqrt(2.0) * std::pow(10.0, -30.0 / 20.0);
    for (double rate : kRatesHz) {
        for (int c : {0, 1, 5, 6}) {
            CAPTURE(rate);
            CAPTURE(c);
            lab::RealtimeEncoder enc;
            enc.prepare(rate, configuration(c), sharedLimiterTables(), sharedStringTables());
            const long count = std::lround(0.05 * rate);
            for (long n = 0; n < count && enc.status().ok(); ++n) {
                enc.processSample(peak * std::sin(2.0 * kPi * 20480.0 * static_cast<double>(n) / rate));
            }
            const lab::SolveStatus& s = enc.status().first;
            CHECK_MESSAGE(enc.status().ok(), "band " << s.band << " " << std::string(lab::solveFailureName(s.failure)) << " at sample "
                                                     << s.sampleIndex);
        }
    }
}

TEST_CASE("the attenuator's corners: the FETs' pinch-off from the constants, where the lab's law kinks") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const gen::BandParameters& p = gen::kBandParameters[band - 1];
        const std::array<double, 2> hand{(p.pinchOffV + p.sourceVoltsQn01) / p.gateScaleQn01,
                                         (p.pinchOffV + p.sourceVoltsQn02) / p.gateScaleQn02};
        lab::RealtimeGainStage gain;
        gain.prepare(band, 48000.0, sharedLimiterTables());
        const std::array<double, 2> got = gain.attenuatorCornerControlVolts();
        lab::GainStage labGain;
        labGain.prepare(band, 48000.0, sharedLimiterTables());
        for (std::size_t i = 0; i < 2; ++i) {
            CAPTURE(i);
            CHECK(std::fabs(got[i] - hand[i]) <= 1e-12);
            constexpr double h = 1e-6;
            const double left = (labGain.attenuatorFactor(hand[i]) - labGain.attenuatorFactor(hand[i] - h)) / h;
            const double right = (labGain.attenuatorFactor(hand[i] + h) - labGain.attenuatorFactor(hand[i])) / h;
            MESSAGE("band " << band << " corner " << i << ": Vc " << hand[i] << " V, slopes " << left << " | " << right << " /V");
            CHECK(std::fabs(right - left) > 1e-2);
        }
        Engine comp;
        comp.prepare(band, 48000.0, sharedLimiterTables(), sharedStringTables());
        const double restLine =
            lab::solveDetectorRest<lab::DriveNode::splitter>(lab::detectorElementsForBand(band), lab::kReferenceSolverTolerances).line;
        std::array<double, 2> want{restLine + (hand[0] - p.baselineControlV), restLine + (hand[1] - p.baselineControlV)};
        std::sort(want.begin(), want.end());
        for (std::size_t i = 0; i < 2; ++i) CHECK(std::fabs(comp.lineCorners().line[i] - want[i]) <= 1e-12);
    }
}

TEST_CASE("snapping: a line step that would cross a corner lands on it, the lower of two") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const lab::LineCorners one{{1.5, nan}};
    lab::LineStepScale r = lab::snapLineStep(1.0, 1.0, 1.0, one);
    CHECK(r.snapped);
    CHECK(r.scale == doctest::Approx(0.5).epsilon(1e-15));
    // Both crossed: the first in order, the lower of ascending corners (the operator's adopted rule,
    // as the investigation measured it), upward and downward.
    r = lab::snapLineStep(1.0, -1.0, 1.0, lab::LineCorners{{0.2, 0.8}});
    CHECK(r.snapped);
    CHECK(r.scale == doctest::Approx(0.8).epsilon(1e-15));
    r = lab::snapLineStep(0.0, 1.0, 1.0, lab::LineCorners{{0.2, 0.8}});
    CHECK(r.scale == doctest::Approx(0.2).epsilon(1e-15));
    // Short of the corner (after the trust region's scale): unchanged.
    r = lab::snapLineStep(1.0, 1.0, 0.25, one);
    CHECK_FALSE(r.snapped);
    CHECK(r.scale == 0.25);
    // No corner, or a start on the corner: unchanged.
    r = lab::snapLineStep(1.0, 1.0, 1.0, lab::LineCorners{});
    CHECK_FALSE(r.snapped);
    CHECK(r.scale == 1.0);
    r = lab::snapLineStep(1.5 + 0.5 * lab::kCornerArrivalV, 1.0, 1.0, one);
    CHECK_FALSE(r.snapped);
    CHECK(r.scale == 1.0);
}

TEST_CASE("snapping in the solve: a corner between the start and the root is landed on, the root unchanged") {
    const int band = 2;
    const lab::DetectorElements e = lab::detectorElementsForBand(band);
    const auto rest = lab::solveDetectorRest<lab::DriveNode::splitter>(e, lab::kReferenceSolverTolerances);
    const lab::StepMode mode = lab::realtimeRestStepMode(e, rest, 48000.0);
    const auto fixed = [](double) noexcept { return lab::DriveSample{5.0, 0.0}; };
    lab::RealtimeSystem s{};
    lab::StringTableStats stats;
    lab::RealtimeUnknowns plain = lab::realtimeUnknownsFromRest(rest);
    const lab::RealtimeNewtonOutcome a = lab::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, fixed, plain, {});
    REQUIRE(a.result == lab::RealtimeNewtonResult::converged);
    CHECK(a.snappedIterations == 0);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const lab::LineCorners corner{{0.5 * (rest.line + plain.node[L::line]), nan}};
    REQUIRE(std::fabs(plain.node[L::line] - rest.line) > 1e-9);
    lab::RealtimeUnknowns snapped = lab::realtimeUnknownsFromRest(rest);
    const lab::RealtimeNewtonOutcome b =
        lab::realtimeNewtonSolve(s, e, sharedStringTables(), stats, mode, fixed, snapped, {}, corner);
    REQUIRE(b.result == lab::RealtimeNewtonResult::converged);
    MESSAGE("line " << rest.line << " -> " << plain.node[L::line] << " V; iterations " << a.iterations << " plain, " << b.iterations
                    << " with the corner (" << b.snappedIterations << " snapped)");
    CHECK(b.snappedIterations >= 1);
    CHECK(b.limitedIterations >= b.snappedIterations);
    for (int i = 0; i < L::nodes; ++i) {
        CHECK(std::fabs(snapped.node[static_cast<std::size_t>(i)] - plain.node[static_cast<std::size_t>(i)]) <= 1e-9);
    }
}

TEST_CASE("the limiter extension: the table inside, its last segment continued beyond, recording nothing") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const lab::LimiterTable& t = sharedLimiterTables().band(band);
        const std::size_t last = t.drive.size() - 1;
        const double top = t.drive[last], vTop = t.node[last];
        const double gTop = (t.node[last] - t.node[last - 1]) / (t.drive[last] - t.drive[last - 1]);
        lab::RealtimeGainStage gain;
        gain.prepare(band, 48000.0, sharedLimiterTables());
        lab::GainStage labGain;
        labGain.prepare(band, 48000.0, sharedLimiterTables());
        for (double s : {0.0, 0.3, -2.0, 0.5 * top, -top}) CHECK(gain.clipIterate(s) == labGain.clip(s));
        CHECK(std::fabs(gain.clipIterate(top) - vTop) <= 1e-12);
        for (double d : {1e-9, 1.0, 100.0, 1e4}) {
            CHECK(gain.clipIterate(top + d) == doctest::Approx(vTop + gTop * d).epsilon(1e-13));
            CHECK(gain.clipIterate(-(top + d)) == -gain.clipIterate(top + d));
            CHECK(gain.clipSlope(top + d) == gTop);
        }
        CHECK(gain.clipSlope(top - 1e-9 * top) == gTop);
        CHECK(gain.clipIterate(top + 1e-9) - gain.clipIterate(top) <= gTop * 1e-9 * (1.0 + 1e-3) + 1e-15);
        double previous = gain.clipIterate(0.0);
        bool increasing = true;
        for (int k = 1; k <= 40000; ++k) {
            const double v = gain.clipIterate(4.0 * top * k / 40000.0);
            increasing = increasing && v > previous;
            previous = v;
        }
        CHECK(increasing);
        CHECK_FALSE(gain.limiterFailed());
        CHECK(gain.extendedEvaluations() > 0);
        CHECK(std::isnan(gain.clip(2.0 * top)));
        CHECK(gain.limiterFailed());
        CHECK(gain.failedDrive() == 2.0 * top);
    }
}

TEST_CASE("decision 7 on the converged drive: beyond the table recorded by value; loud but inside runs ok") {
    const double top = sharedLimiterTables().band(2).drive.back();
    Engine comp;
    comp.prepare(2, 48000.0, sharedLimiterTables(), sharedStringTables());
    for (int n = 0; n < 10; ++n) CHECK(std::isfinite(comp.step(0.0)));
    CHECK(std::isnan(comp.step(1e6)));
    const lab::SolveStatus& st = comp.status();
    CHECK(st.failure == lab::SolveFailure::limiterDriveBeyondTable);
    CHECK(st.sampleIndex == 10);
    CHECK(std::fabs(st.value) > top);
    MESSAGE("1e6 V on band 2: converged drive " << st.value << " V in " << st.newtonIterations << " iterations; table top " << top
                                                << " V");
    CHECK(std::isnan(comp.controlVolts()));
    CHECK(std::isnan(comp.step(0.0)));

    const double rate = 48000.0;
    const double peak = std::sqrt(2.0) * std::pow(10.0, 40.0 / 20.0);
    Engine loud;
    loud.prepare(4, rate, sharedLimiterTables(), sharedStringTables());
    for (int n = 0; n < 4800; ++n) loud.step(peak * std::sin(2.0 * kPi * 20000.0 * n / rate));
    CHECK(loud.status().ok());
    MESSAGE("+40 dBV 20 kHz at band 4's input: largest converged drive " << loud.stats().largestConvergedLimiterDrive
                                                                          << " V; iterate evaluations beyond the table "
                                                                          << loud.stats().extendedLimiterEvaluations);
    CHECK(loud.stats().largestConvergedLimiterDrive < sharedLimiterTables().band(4).drive.back());
}

}  // TEST_SUITE

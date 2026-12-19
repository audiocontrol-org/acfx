// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-engine-link-test.cpp: the real-time engine's linked control voltage (plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 3; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md decision 6, §7, R7).
//
// Models: per band, an optional external control voltage Vc_other (quiet NaN: unlinked). The
//   band's attenuator takes max(Vc_own, Vc_other) on both paths; the max's kink is a corner in the
//   line (restLine + Vc_other − baseline) for the existing corner snapping. The effect supplies
//   the other channel's committed control voltage of the previous sample (the one-sample lag,
//   R7); here it is a constant. Expectations, each from the plan:
//   - a band outside 1-4 or an infinite Vc_other is refused; NaN unlinks;
//   - NaN (set explicitly) is bit for bit the frozen baseline (a-type-encoder-engine-hooks-test.cpp);
//   - a constant below every control voltage the run reaches (1 V under the baseline) changes
//     nothing, bit for bit;
//   - a constant above every control voltage the run reaches drives the attenuator at that value:
//     the band compressor's output equals the lab's gain stage (GainStage: attenuatorFactor at the
//     constant, the make-up section, the limiter's clip) driven with the same input, to 1e-12 of
//     the peak, in every band;
//   - with the link crossing the control voltages (4 V on a C3 ramp, stock), the scalar and
//     vector paths agree to 1e-12 (of each tap's peak; the control voltages absolutely, in V);
//   - the link's corner (review, 2026-12-17): snapLineStep lands on LineCorners::link when a step
//     crosses it, after the FET corners (a step crossing both lands on the FET corner), and not
//     from a start on it; with the link at 3.5 V on the C3 ramp the snapped iterations rise on both
//     paths against the unlinked run; and held at the linked value the loop law's slope is 0
//     (the attenuator is flat in the line), where the unlinked law's is not, matching a central
//     difference of the drive either way.
// Omits: the two-channel coupling itself and the lag (the effect, Task 4 onwards).

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/gain-stage.h"
#include "primitives/a-type-encoder/realtime-detector-newton.h"
#include "support/a-type-encoder-engine-baseline.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

namespace base = acfx::test_support::a_type_encoder_engine_baseline;
namespace lab = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

void linkAll(lab::RealtimeEncoder& enc, double vc) {
    for (int b = 1; b <= 4; ++b) REQUIRE(enc.setLinkedControlVolts(b, vc));
}

// The C3 ramp's snapped iterations summed over the bands, linked at vc (NaN: unlinked).
std::int64_t snappedOnRamp(bool vector, double vc) {
    lab::RealtimeEncoder enc;
    enc.prepare(kRate, base::kStock, base::liveLimiterTables(), base::liveStringTables(), lab::RealtimeNewtonOptions{},
                vector ? lab::RealtimeEnginePath::vector : lab::RealtimeEnginePath::scalar);
    linkAll(enc, vc);
    for (double v : base::renderInput(base::BaselineInput::c3Ramp, kRate)) enc.processSample(v);
    REQUIRE(enc.status().ok());
    std::int64_t snapped = 0;
    for (int b = 1; b <= 4; ++b) snapped += enc.compressor(b).stats().snappedIterations;
    return snapped;
}

}  // namespace

TEST_SUITE("a-type-encoder engine link") {

TEST_CASE("the linked control voltage refuses a band outside 1-4 and an infinite value, NaN unlinks") {
    lab::RealtimeEncoder enc;
    enc.prepare(kRate, base::kStock, base::liveLimiterTables(), base::liveStringTables());
    CHECK(std::isnan(enc.linkedControlVolts(1)));
    CHECK_FALSE(enc.setLinkedControlVolts(0, 3.0));
    CHECK_FALSE(enc.setLinkedControlVolts(5, 3.0));
    CHECK_FALSE(enc.setLinkedControlVolts(1, INFINITY));
    CHECK_FALSE(enc.setLinkedControlVolts(1, -INFINITY));
    CHECK(enc.setLinkedControlVolts(2, 3.5));
    CHECK(enc.linkedControlVolts(2) == 3.5);
    CHECK(enc.setLinkedControlVolts(2, std::nan("")));
    CHECK(std::isnan(enc.linkedControlVolts(2)));
}

TEST_CASE("a linked control voltage below every control voltage changes nothing, bit for bit, both paths") {
    std::vector<bool> paths{false};
    if (lab::vectorPathAvailable()) paths.push_back(true);
    for (bool vector : paths) {
        CAPTURE(vector);
        const std::vector<double> x = base::renderInput(base::BaselineInput::c3Ramp, kRate);
        const base::EngineRun plain = base::runLive(kRate, base::kStock, vector, x);
        double lowest = INFINITY, below = INFINITY;
        for (std::size_t b = 0; b < 4; ++b) {
            for (double v : plain.controlVolts[b]) lowest = std::fmin(lowest, v);
            below = std::fmin(below, gen::kBandParameters[b].baselineControlV - 1.0);
        }
        REQUIRE(below < lowest);
        const base::EngineRun linked = base::runLive(kRate, base::kStock, vector, x, [&](lab::RealtimeEncoder& e) { linkAll(e, below); });
        CHECK(base::firstDifference(linked, plain) == "");
    }
}

TEST_CASE("a linked control voltage above the band's own drives the attenuator at that value (the lab's law)") {
    constexpr double above = 4.5;
    const std::array<double, 4> frequencyHz{150.0, 1000.0, 4000.0, 10000.0};
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        lab::RealtimeBandCompressor<> comp;
        comp.prepare(band, kRate, base::liveLimiterTables(), base::liveStringTables());
        comp.setLinkedControlVolts(above);
        lab::GainStage lawOnly;
        lawOnly.prepare(band, kRate, base::liveLimiterTables());
        const double amplitude = std::sqrt(2.0) * std::pow(10.0, -20.0 / 20.0);
        double worst = 0.0, peak = 0.0, highestOwn = -INFINITY;
        for (int n = 0; n < static_cast<int>(0.2 * kRate); ++n) {
            const double x = amplitude * std::sin(2.0 * kPi * frequencyHz[static_cast<std::size_t>(band - 1)] * n / kRate);
            const double y = comp.step(x);
            REQUIRE(comp.status().ok());
            highestOwn = std::fmax(highestOwn, comp.controlVolts());
            const double u = lawOnly.attenuatorFactor(above) * x;
            const double expected = lawOnly.clip(lawOnly.g0() * lawOnly.makeupTrial(u));
            lawOnly.makeupAccept(u);
            worst = std::fmax(worst, std::fabs(y - expected));
            peak = std::fmax(peak, std::fabs(expected));
        }
        MESSAGE("band " << band << ": highest own Vc " << highestOwn << " V under the link's " << above << " V; worst |y - lab law| "
                        << worst << " V, peak " << peak << " V");
        REQUIRE(highestOwn < above);
        CHECK(peak > 0.0);
        CHECK(worst <= 1e-12 * peak);
    }
}

TEST_CASE("with the link crossing the control voltages, scalar and vector agree to 1e-12") {
    if (!lab::vectorPathAvailable()) {
        MESSAGE("no vector path on this machine: skipped");
        return;
    }
    const std::vector<double> x = base::renderInput(base::BaselineInput::c3Ramp, kRate);
    const auto link = [](lab::RealtimeEncoder& e) { linkAll(e, 4.0); };
    const base::EngineRun scalar = base::runLive(kRate, base::kStock, false, x, link);
    const base::EngineRun vector = base::runLive(kRate, base::kStock, true, x, link);
    const base::EngineRun unlinked = base::runLive(kRate, base::kStock, false, x);
    REQUIRE(scalar.failure == 0);
    REQUIRE(vector.failure == 0);
    // The link is crossed: some band's own control voltage passes 4 V, and the output differs from
    // the unlinked run's.
    bool crossed = false, differs = false;
    for (std::size_t b = 0; b < 4; ++b)
        for (double v : scalar.controlVolts[b]) crossed = crossed || v > 4.0;
    for (std::size_t n = 0; n < x.size(); ++n) differs = differs || scalar.taps[2][n] != unlinked.taps[2][n];
    CHECK(crossed);
    CHECK(differs);
    for (std::size_t c = 0; c < 3; ++c) {
        CAPTURE(c);
        double worst = 0.0, peak = 0.0;
        for (std::size_t n = 0; n < x.size(); ++n) {
            worst = std::fmax(worst, std::fabs(scalar.taps[c][n] - vector.taps[c][n]));
            peak = std::fmax(peak, std::fabs(scalar.taps[c][n]));
        }
        MESSAGE("tap " << c << ": worst |scalar - vector| " << worst << " V, peak " << peak << " V");
        CHECK(worst <= 1e-12 * peak);
    }
    double worstVc = 0.0;
    for (std::size_t b = 0; b < 4; ++b)
        for (std::size_t n = 0; n < x.size(); ++n)
            worstVc = std::fmax(worstVc, std::fabs(scalar.controlVolts[b][n] - vector.controlVolts[b][n]));
    MESSAGE("control voltages: worst |scalar - vector| " << worstVc << " V");
    CHECK(worstVc <= 1e-12);
}

TEST_CASE("snapLineStep lands on the link corner, after the FET corners") {
    const double nan = std::nan("");
    lab::LineCorners linkOnly{{nan, nan}};
    linkOnly.link = 0.5;
    lab::LineStepScale r = lab::snapLineStep(0.0, 1.0, 1.0, linkOnly);
    CHECK(r.snapped);
    CHECK(r.scale == 0.5);
    r = lab::snapLineStep(1.0, -1.0, 1.0, linkOnly);
    CHECK(r.snapped);
    CHECK(r.scale == 0.5);
    r = lab::snapLineStep(0.0, 0.4, 1.0, linkOnly);  // does not reach it
    CHECK_FALSE(r.snapped);
    r = lab::snapLineStep(0.5, 1.0, 1.0, linkOnly);  // starts on it
    CHECK_FALSE(r.snapped);
    lab::LineCorners both{{0.8, nan}};
    both.link = 0.2;
    r = lab::snapLineStep(0.0, 1.0, 1.0, both);  // crosses both: the FET corner first
    CHECK(r.snapped);
    CHECK(r.scale == 0.8);
    r = lab::snapLineStep(0.0, 0.5, 1.0, both);  // crosses only the link
    CHECK(r.snapped);
    CHECK(r.scale == doctest::Approx(0.4).epsilon(1e-15));
}

TEST_CASE("the link corner is snapped on both paths: the C3 ramp's snapped iterations rise with the link") {
    std::vector<bool> paths{false};
    if (lab::vectorPathAvailable()) paths.push_back(true);
    for (bool vector : paths) {
        CAPTURE(vector);
        const std::int64_t unlinked = snappedOnRamp(vector, std::nan(""));
        const std::int64_t linked = snappedOnRamp(vector, 3.5);
        MESSAGE((vector ? "vector" : "scalar") << ": snapped iterations " << unlinked << " unlinked, " << linked
                                               << " linked at 3.5 V");
        CHECK(linked > unlinked);
    }
}

TEST_CASE("held at the linked value, the loop law's slope is 0, unlinked it is the drive's own slope") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const double baseline = gen::kBandParameters[band - 1].baselineControlV;
        lab::RealtimeBandCompressor<> comp;
        comp.prepare(band, kRate, base::liveLimiterTables(), base::liveStringTables());
        const double restLine = comp.core().restLine();
        const double vcOwn = baseline + 1.0;  // above the FET corners (about baseline + 0.5 V): the attenuator acts
        const double line = restLine + (vcOwn - baseline);
        REQUIRE(comp.beginStep(0.5));
        constexpr double h = 1e-6;
        const auto centralDifference = [&]() { return (comp.drive(line + h).drive - comp.drive(line - h).drive) / (2.0 * h); };
        const lab::DriveSample free = comp.drive(line);
        const double freeDifference = centralDifference();
        comp.setLinkedControlVolts(vcOwn + 0.5);
        const lab::DriveSample held = comp.drive(line);
        const double heldDifference = centralDifference();
        MESSAGE("band " << band << ": slope unlinked " << free.slope << " (difference " << freeDifference << "), held "
                        << held.slope << " (difference " << heldDifference << ")");
        CHECK(free.slope != 0.0);
        CHECK(free.slope == doctest::Approx(freeDifference).epsilon(1e-4));
        CHECK(held.slope == 0.0);
        CHECK(heldDifference == 0.0);
    }
}

}  // TEST_SUITE

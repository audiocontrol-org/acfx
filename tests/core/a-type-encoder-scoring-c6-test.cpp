// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-scoring-c6-test.cpp: C6's timing rules in tools/a-type-encoder-scoring/c6-timing.h
// on hand-built inputs with analytic answers, and the vendored C6 fixture's cells (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, Task 1).
//
// Models: validation-method.md's own C6 cases: an exponential envelope after a step against
//   tau·ln(1/0.9) and tau·ln 10; instantaneous, multiple and none on hand-built progress; the
//   partner rule and the 3-cycle span; a sub-cycle cell's error in percent and in cycles; an
//   unsettled run with resolved crossings as a mismatch; a null fixture cell excluded with its
//   reason; a missing run as an error; the envelope's sample coverage; the vendored C6's 18
//   eligible cells (10 away, 8 back) of 64 with its ±10%.
// Omits: the encoder (plan B, Tasks 2-4).
// Reference: validation-method.md, "C6: detector timing", "The missing-result rule".

#include <doctest/doctest.h>

#include "a-type-encoder-scoring/c6-timing.h"

#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace sc = acfx::tools::a_type_encoder_scoring;
const std::string kReferenceDir = ACFX_A_TYPE_ENCODER_REFERENCE_DIR;
constexpr double kPi = 3.14159265358979323846;

sc::Crossing resolvedAt(double seconds) { return {seconds, sc::CrossingStatus::resolved}; }
sc::Crossing notResolved(sc::CrossingStatus s) { return {std::nullopt, s}; }

sc::C6Cell eligible(const std::string& record, sc::Threshold which, sc::StepDirection step, double hz, double seconds) {
    return {record + " afterDrive " + sc::thresholdName(which), record, which, step, hz, seconds, std::nullopt};
}

bool endsWith(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

}  // namespace

TEST_SUITE("a-type-encoder scoring") {

TEST_CASE("an exponential envelope after a step gives t10 and t90 within one cycle of tau ln(1/0.9) and tau ln 10") {
    const double f = 5000.0, fs = 48000.0, tau = 5e-3, step = 0.1, stop = 0.3;
    const auto n = static_cast<std::size_t>(std::floor(stop * fs)) + 4;
    std::vector<double> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / fs;
        const double amplitude = t < step ? 1.0 : 2.0 - std::exp(-(t - step) / tau);
        x[i] = amplitude * std::sin(2 * kPi * f * t);
    }
    const sc::CycleEnvelope env = sc::perCycleEnvelope(x, fs, f, step, stop);
    CHECK(env.rms.size() == 1000);
    const sc::AfterDriveTimes times = sc::afterDriveTimes(env, f);
    REQUIRE(times.t10.status == sc::CrossingStatus::resolved);
    REQUIRE(times.t90.status == sc::CrossingStatus::resolved);
    CHECK(std::fabs(*times.t10.seconds - tau * std::log(1 / 0.9)) < 1 / f);
    CHECK(std::fabs(*times.t90.seconds - tau * std::log(10.0)) < 1 / f);
}

TEST_CASE("the envelope needs two samples past the stop and cycle-boundary step and stop") {
    const double f = 1000.0, fs = 48000.0;
    const std::vector<double> atStop(static_cast<std::size_t>(0.1 * fs) + 1, 0.5);
    CHECK_THROWS_AS(sc::perCycleEnvelope(atStop, fs, f, 0.05, 0.1), std::out_of_range);
    const std::vector<double> twoPast(static_cast<std::size_t>(0.1 * fs) + 3, 0.5);
    CHECK(sc::perCycleEnvelope(twoPast, fs, f, 0.05, 0.1).rms.size() == 50);
    CHECK_THROWS_AS(sc::perCycleEnvelope(twoPast, fs, f, 0.05 + 3e-4, 0.1), std::invalid_argument);
}

TEST_CASE("classifyCrossing: resolved, instantaneous, multiple and none on hand-built progress") {
    const std::vector<double> offsets{0.5e-3, 1.5e-3, 2.5e-3, 3.5e-3, 4.5e-3};
    const sc::Crossing r = sc::classifyCrossing({0.0, 0.05, 0.15, 0.6, 1.0}, offsets, 0.1);
    CHECK(r.status == sc::CrossingStatus::resolved);
    CHECK(*r.seconds == doctest::Approx(2.0e-3).epsilon(1e-12));
    CHECK(sc::classifyCrossing({0.2, 0.5, 0.8, 1.0, 1.0}, offsets, 0.1).status == sc::CrossingStatus::instantaneous);
    const sc::Crossing m = sc::classifyCrossing({0.0, 0.95, 0.85, 0.95, 1.0}, offsets, 0.9);
    CHECK(m.status == sc::CrossingStatus::multiple);
    CHECK(*m.seconds == doctest::Approx(0.5e-3 + (0.9 / 0.95) * 1e-3).epsilon(1e-12));
    CHECK(sc::classifyCrossing({0.0, 0.02, 0.05, 0.08, 0.09}, offsets, 0.1).status == sc::CrossingStatus::none);
}

TEST_CASE("no change after the drive gives none for both thresholds") {
    sc::CycleEnvelope flat;
    for (int k = 0; k < 40; ++k) {
        flat.times.push_back((k + 0.5) * 1e-3);
        flat.rms.push_back(0.25);
    }
    const sc::AfterDriveTimes t = sc::afterDriveTimes(flat, 1000.0);
    CHECK(t.t10.status == sc::CrossingStatus::none);
    CHECK(t.t90.status == sc::CrossingStatus::none);
    flat.times.pop_back();
    flat.rms.pop_back();
    CHECK_THROWS_AS(sc::afterDriveTimes(flat, 1000.0), std::invalid_argument);
}

TEST_CASE("the partner rule and the 3-cycle span") {
    const double f = 1000.0;
    const sc::AfterDriveTimes partnerNone{resolvedAt(2e-3), notResolved(sc::CrossingStatus::none)};
    const sc::TimeValidity v = sc::validTime(partnerNone, sc::Threshold::t10, f);
    CHECK_FALSE(v.valid);
    CHECK(endsWith(v.reason, "partner crossing not resolved and time under 3 cycles after the step"));
    CHECK(sc::validTime({resolvedAt(4e-3), notResolved(sc::CrossingStatus::multiple)}, sc::Threshold::t10, f).valid);
    const sc::TimeValidity span = sc::validTime({resolvedAt(1e-3), resolvedAt(3e-3)}, sc::Threshold::t90, f);
    CHECK_FALSE(span.valid);
    CHECK(span.reason == "afterDrive t90: resolution-limited (t90 - t10 under 3 cycles)");
    const sc::TimeValidity status = sc::validTime(partnerNone, sc::Threshold::t90, f);
    CHECK(status.reason == std::string("afterDrive t90 is ") + sc::statusReason(sc::CrossingStatus::none));
}

TEST_CASE("a span of exactly 3 cycles, and a time exactly 3 cycles after the step, are valid") {
    // validation-method.md, C6: "the resolved t90 − t10 spans at least 3 cycles", and the partner
    // rule makes a time invalid only if "seconds × frequencyHz < 3": both inclusive at 3.
    CHECK(sc::validTime({resolvedAt(0.5), resolvedAt(3.5)}, sc::Threshold::t10, 1.0).valid);
    CHECK(sc::validTime({resolvedAt(0.5), resolvedAt(3.5)}, sc::Threshold::t90, 1.0).valid);
    CHECK_FALSE(sc::validTime({resolvedAt(0.5), resolvedAt(std::nextafter(3.5, 0.0))}, sc::Threshold::t10, 1.0).valid);
    CHECK(sc::validTime({resolvedAt(3.0), notResolved(sc::CrossingStatus::none)}, sc::Threshold::t10, 1.0).valid);
    CHECK_FALSE(sc::validTime({resolvedAt(std::nextafter(3.0, 0.0)), notResolved(sc::CrossingStatus::none)},
                              sc::Threshold::t10, 1.0).valid);
}

TEST_CASE("a sub-cycle cell reports its error in percent and in cycles") {
    const std::string record = "stock 1000 Hz up20/away";
    const std::vector<sc::C6Cell> cells{eligible(record, sc::Threshold::t10, sc::StepDirection::away, 1000.0, 0.74e-3)};
    const std::map<std::string, sc::AcfxC6Run> runs{{record, {{resolvedAt(0.80e-3), resolvedAt(5e-3)}, true, true}}};
    const sc::C6Comparison c = sc::compareC6(cells, runs);
    REQUIRE(c.errors.size() == 1);
    CHECK(c.errors[0].percent == doctest::Approx(100 * (0.80 - 0.74) / 0.74).epsilon(1e-9));
    CHECK(c.errors[0].cycles == doctest::Approx((0.80e-3 - 0.74e-3) * 1000.0).epsilon(1e-9));
    CHECK(c.errors[0].percent == doctest::Approx(8.11).epsilon(1e-3));
    CHECK(c.eligibleAway == 1);
    CHECK(c.eligibleBack == 0);
}

TEST_CASE("an unsettled run with resolved crossings is a mismatch, not an error") {
    const std::string record = "stock 1000 Hz up10/back";
    const std::vector<sc::C6Cell> cells{eligible(record, sc::Threshold::t90, sc::StepDirection::back, 1000.0, 0.03)};
    const sc::AfterDriveTimes times{resolvedAt(0.007), resolvedAt(0.031)};
    const sc::C6Comparison post = sc::compareC6(cells, {{record, {times, true, false}}});
    CHECK(post.errors.empty());
    REQUIRE(post.mismatches.size() == 1);
    CHECK(endsWith(post.mismatches[0], "the acfx run's post-step level did not settle"));
    const sc::C6Comparison pre = sc::compareC6(cells, {{record, {times, false, true}}});
    CHECK(endsWith(pre.mismatches.at(0), "the acfx run's pre-step level did not settle"));
}

TEST_CASE("a null fixture cell is excluded with its reason and a missing run throws") {
    const std::string record = "stock 1000 Hz down10/away";
    sc::C6Cell excluded{record + " afterDrive t10", record, sc::Threshold::t10, sc::StepDirection::away, 1000.0,
                        std::nullopt, std::string("fixture afterDriveResolutionLimited (3-cycle resolution rule)")};
    const sc::C6Comparison c = sc::compareC6({excluded}, {});
    REQUIRE(c.excluded.size() == 1);
    CHECK(c.excluded[0].second == "fixture afterDriveResolutionLimited (3-cycle resolution rule)");
    CHECK(c.eligibleAway == 0);
    excluded.excluded.reset();
    CHECK_THROWS_AS(sc::compareC6({excluded}, {}), std::logic_error);
    const std::vector<sc::C6Cell> cells{eligible(record, sc::Threshold::t10, sc::StepDirection::away, 1000.0, 0.01)};
    CHECK_THROWS_AS(sc::compareC6(cells, {}), std::runtime_error);
}

TEST_CASE("the vendored C6 reads 18 eligible cells (10 away, 8 back) of 64, with ±10%") {
    const sc::C6FixtureCells c6 = sc::c6FixtureCells(sc::loadFixture(kReferenceDir + "/C6.json"));
    CHECK(c6.cells.size() == 64);
    int away = 0, back = 0, excluded = 0;
    for (const sc::C6Cell& cell : c6.cells) {
        if (cell.seconds.has_value()) {
            (cell.step == sc::StepDirection::away ? away : back) += 1;
        } else {
            ++excluded;
            CHECK(cell.excluded.has_value());
        }
    }
    CHECK(away == 10);
    CHECK(back == 8);
    CHECK(excluded == 46);
    CHECK(c6.tolerance.plusMinus == 10.0);
    CHECK(c6.tolerance.unit == "percent");
    CHECK(c6.cells.front().id == "stock 1000 Hz up10/away afterDrive t10");
    CHECK_THROWS_AS(sc::c6FixtureCells(sc::loadFixture(kReferenceDir + "/C1.json")), std::invalid_argument);
}

}  // TEST_SUITE

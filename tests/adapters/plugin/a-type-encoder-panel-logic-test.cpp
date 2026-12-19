// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-panel-logic-test.cpp: the A-type panel's non-visual logic (plugin panel plan
// docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 5): the gain link and
// the meter display's combining, VU ballistics and reference-level reading.

#include <doctest/doctest.h>

#include "a-type-encoder/gain-link.h"
#include "a-type-encoder/meter-display.h"

#include <array>
#include <cmath>
#include <limits>
#include <vector>

using namespace acfx::plugin;
namespace ate = acfx::a_type_encoder_effect;

TEST_CASE("link: input +3 moves output -3") {
    const GainLinkResult r = applyGainLink(0.0, 0.0, GainLinkLeader::input, 3.0);
    CHECK(r.inputDb == doctest::Approx(3.0));
    CHECK(r.outputDb == doctest::Approx(-3.0));
    CHECK_FALSE(r.clamped);
}

TEST_CASE("link: output -2 moves input +2") {
    const GainLinkResult r = applyGainLink(1.0, 4.0, GainLinkLeader::output, 2.0);
    CHECK(r.outputDb == doctest::Approx(2.0));
    CHECK(r.inputDb == doctest::Approx(3.0));
    CHECK_FALSE(r.clamped);
}

TEST_CASE("link: follower clamps at +24 and reports it") {
    const GainLinkResult r = applyGainLink(-20.0, 22.0, GainLinkLeader::input, -23.0);
    CHECK(r.inputDb == doctest::Approx(-23.0));
    CHECK(r.outputDb == doctest::Approx(24.0));
    CHECK(r.clamped);
}

TEST_CASE("link: leader clamps at its own rail and the follower moves only by the actual change") {
    const GainLinkResult r = applyGainLink(20.0, 0.0, GainLinkLeader::input, 40.0);
    CHECK(r.inputDb == doctest::Approx(24.0));
    CHECK(r.outputDb == doctest::Approx(-4.0));
    CHECK_FALSE(r.clamped);
}

TEST_CASE("link: a typed jump of 10 dB moves the follower by -10") {
    const GainLinkResult r = applyGainLink(-5.0, 3.0, GainLinkLeader::input, 5.0);
    CHECK(r.inputDb == doctest::Approx(5.0));
    CHECK(r.outputDb == doctest::Approx(-7.0));
}

namespace {
ate::MeterFrame frame(int samples, double rmsDbfs, float peak) {
    ate::MeterFrame f{};
    f.samples = samples;
    const double sumSquares = std::pow(10.0, rmsDbfs / 10.0) * samples / 2.0;  // AES17
    f.inputSumSquares = sumSquares;
    f.outputSumSquares = sumSquares;
    f.cardSumSquares = sumSquares;
    f.inputPeak = peak;
    f.outputPeak = peak;
    return f;
}
}  // namespace

TEST_CASE("combine: peaks by max, levels by energy") {
    std::array<ate::MeterFrame, 2> frames{frame(64, -20.0, 0.5f), frame(64, -40.0, 0.25f)};
    frames[0].bandCompression = {0.1f, 0.9f, 0.0f, 0.2f};
    frames[1].bandCompression = {0.4f, 0.3f, 0.0f, 0.1f};
    const MeterReading r = combineFrames(acfx::span<const ate::MeterFrame>(frames.data(), frames.size()));
    CHECK(r.frames == 2);
    CHECK(r.inputDbfs == doctest::Approx(-22.97).epsilon(0.0005));
    CHECK(r.outputDbfs == doctest::Approx(-22.97).epsilon(0.0005));
    CHECK(r.cardDbfs == doctest::Approx(-22.97).epsilon(0.0005));
    CHECK(r.inputPeakDbfs == doctest::Approx(20.0 * std::log10(0.5)));
    CHECK(r.outputPeakDbfs == doctest::Approx(20.0 * std::log10(0.5)));
    CHECK(r.bandCompression[0] == doctest::Approx(0.4));
    CHECK(r.bandCompression[1] == doctest::Approx(0.9));
    CHECK(r.bandCompression[3] == doctest::Approx(0.2));
}

TEST_CASE("combine: no frames gives -inf levels and frames == 0") {
    const MeterReading r = combineFrames(acfx::span<const ate::MeterFrame>());
    CHECK(r.frames == 0);
    CHECK(r.failedChannel == -1);
    const double ninf = -std::numeric_limits<double>::infinity();
    CHECK(r.inputDbfs == ninf);
    CHECK(r.outputDbfs == ninf);
    CHECK(r.cardDbfs == ninf);
    CHECK(r.inputPeakDbfs == ninf);
    CHECK(r.outputPeakDbfs == ninf);
}

TEST_CASE("combine: status comes from the newest frame") {
    std::array<ate::MeterFrame, 2> frames{frame(64, -20.0, 0.5f), frame(64, -20.0, 0.5f)};
    frames[0].reference = true;
    frames[0].failed = true;
    frames[0].failedChannel = 0;
    frames[0].warning = ate::RealtimeWarning::warning;
    frames[1].reference = false;
    frames[1].failed = false;
    frames[1].failedChannel = -1;
    frames[1].channelMismatch = true;
    frames[1].warning = ate::RealtimeWarning::within;
    const MeterReading r = combineFrames(acfx::span<const ate::MeterFrame>(frames.data(), frames.size()));
    CHECK_FALSE(r.reference);
    CHECK_FALSE(r.failed);
    CHECK(r.failedChannel == -1);
    frames[1].failed = true;
    frames[1].failedChannel = 1;
    CHECK(combineFrames(acfx::span<const ate::MeterFrame>(frames.data(), frames.size())).failedChannel == 1);
    CHECK(r.channelMismatch);
    CHECK(r.warning == ate::RealtimeWarning::within);
}

TEST_CASE("combine: Level match's gain and state come from the newest frame") {
    std::array<ate::MeterFrame, 2> frames{frame(64, -20.0, 0.5f), frame(64, -20.0, 0.5f)};
    frames[0].levelMatchDb = -5.0f;
    frames[0].levelMatchOn = false;
    frames[1].levelMatchDb = 3.14f;
    frames[1].levelMatchOn = true;
    const MeterReading r = combineFrames(acfx::span<const ate::MeterFrame>(frames.data(), frames.size()));
    CHECK(r.levelMatchDb == doctest::Approx(3.14f));
    CHECK(r.levelMatchOn);
    CHECK_FALSE(r.levelMatchClamped);
    frames[0].levelMatchClamped = true;
    CHECK_FALSE(combineFrames(acfx::span<const ate::MeterFrame>(frames.data(), frames.size())).levelMatchClamped);
    frames[1].levelMatchClamped = true;
    CHECK(combineFrames(acfx::span<const ate::MeterFrame>(frames.data(), frames.size())).levelMatchClamped);
    frames[1].levelMatchOn = false;
    CHECK_FALSE(combineFrames(acfx::span<const ate::MeterFrame>(frames.data(), frames.size())).levelMatchOn);
    const MeterReading none = combineFrames(acfx::span<const ate::MeterFrame>(frames.data(), 0));
    CHECK(none.levelMatchDb == 0.0f);
    CHECK_FALSE(none.levelMatchOn);
    CHECK_FALSE(none.levelMatchClamped);
}

namespace {
// Steps the ballistics from its start to `level`, returning the readings every `dt` s for `seconds`.
std::vector<double> stepResponse(double level, double dt, double seconds) {
    VuBallistics vu;
    std::vector<double> out;
    const int n = static_cast<int>(std::lround(seconds / dt));
    for (int i = 0; i < n; ++i) out.push_back(vu.step(level, dt));
    return out;
}
}  // namespace

// The ballistics run on linear amplitude (a VU needle follows voltage), so a step's 99 % point is
// 99 % of the step's amplitude: from silence to `level` dB, 20·log10(0.99) dB below it.
namespace {
double amplitude(double db) { return std::pow(10.0, db / 20.0); }
}  // namespace

TEST_CASE("vu: a step reaches 99% (in amplitude) in 300 ms +- 10%") {
    const double dt = 0.0005;
    const double level = -20.0;
    const double target = 20.0 * std::log10(0.99 * amplitude(level));
    const std::vector<double> r = stepResponse(level, dt, 1.0);
    double tReach = -1.0;
    for (std::size_t i = 0; i < r.size(); ++i)
        if (r[i] >= target) { tReach = static_cast<double>(i + 1) * dt; break; }
    REQUIRE(tReach > 0.0);
    CHECK(tReach == doctest::Approx(0.300).epsilon(0.10));
    // Independent of the tick: the same step in 10 ms and in 33 ms ticks reaches it at the same time.
    for (const double tick : {0.010, 0.033}) {
        VuBallistics vu;
        double t = 0.0;
        while (vu.value() < target && t < 1.0) { vu.step(level, tick); t += tick; }
        CHECK(t == doctest::Approx(0.300).epsilon(0.15));
    }
}

TEST_CASE("vu: overshoot stays within 1.5% (in amplitude)") {
    const double level = -20.0;
    double peak = VuBallistics().value();
    for (const double v : stepResponse(level, 0.0005, 2.0)) peak = std::max(peak, v);
    CHECK(amplitude(peak) <= 1.015 * amplitude(level));
}

TEST_CASE("vu: from silence a tone leaves -20 VU within about 25 ms and is at 99% at 300 ms") {
    // A tone at the 0 VU mark after silence: a real VU leaves the -20 mark (10 % of the amplitude:
    // (1 + u)·e^-u = 0.9 at u = 0.531, 24 ms) long before 300 ms; averaging in dB would hold the
    // needle pinned for about 146 ms.
    VuBallistics vu;
    const double dt = 0.0005;
    double t = 0.0;
    while (vu.value() < -20.0 && t < 1.0) { vu.step(0.0, dt); t += dt; }
    CHECK(t == doctest::Approx(0.024).epsilon(0.10));
    CHECK(t < 0.040);
    // At 300 ms: 99 % of the amplitude, in one tick or in many.
    VuBallistics once;
    CHECK(amplitude(once.step(0.0, 0.300)) == doctest::Approx(0.99).epsilon(1.0e-4));
    VuBallistics ticks;
    for (int i = 0; i < 9; ++i) ticks.step(0.0, 0.300 / 9.0);
    CHECK(amplitude(ticks.value()) == doctest::Approx(0.99).epsilon(1.0e-4));
}

TEST_CASE("vu: when the tone stops the needle falls below -20 VU in about 176 ms") {
    // From a steady 0 VU, silence: the amplitude falls as (1 + u)·e^-u, 10 % (the -20 mark) at
    // u = 3.890, 176 ms; averaging in dB would drop off the scale in about 28 ms.
    VuBallistics vu;
    for (int i = 0; i < 100; ++i) vu.step(0.0, 0.05);  // settled at 0
    REQUIRE(vu.value() == doctest::Approx(0.0).epsilon(1.0e-6));
    const double dt = 0.0005;
    double t = 0.0;
    while (vu.value() > -20.0 && t < 1.0) { vu.step(-std::numeric_limits<double>::infinity(), dt); t += dt; }
    CHECK(t == doctest::Approx(0.176).epsilon(0.05));
    // And 1 % of the amplitude (-40 VU) at 300 ms after the stop.
    VuBallistics fall;
    for (int i = 0; i < 100; ++i) fall.step(0.0, 0.05);
    CHECK(amplitude(fall.step(-std::numeric_limits<double>::infinity(), 0.300)) == doctest::Approx(0.01).epsilon(1.0e-3));
}

TEST_CASE("vu: a dB-to-dB step moves in amplitude") {
    // -20 to 0 VU: at one tau the amplitude is 0.1 + 0.9·(1 - 2/e).
    VuBallistics vu;
    for (int i = 0; i < 100; ++i) vu.step(-20.0, 0.05);
    const double a = amplitude(vu.step(0.0, VuBallistics::kTauSeconds));
    CHECK(a == doctest::Approx(0.1 + 0.9 * (1.0 - 2.0 / std::exp(1.0))).epsilon(1.0e-6));
}

TEST_CASE("vu: -inf input falls to the floor, not NaN") {
    VuBallistics vu;
    vu.step(-10.0, 0.1);
    for (int i = 0; i < 200; ++i) vu.step(-std::numeric_limits<double>::infinity(), 0.05);
    CHECK(std::isfinite(vu.value()));
    CHECK(vu.value() == doctest::Approx(VuBallistics::kFloorDb).epsilon(0.001));
}

TEST_CASE("ref meter: card at the Reference level reads 0") {
    CHECK(refMeterReading(-18.0, -18.0) == doctest::Approx(0.0));
    CHECK(refMeterReading(-15.0, -18.0) == doctest::Approx(3.0));
    CHECK(refMeterReading(-24.0, -18.0) == doctest::Approx(-6.0));
}

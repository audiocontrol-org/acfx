// SPDX-License-Identifier: GPL-3.0-or-later
// The A-type level-match tracker: the loudness gap, its gate, clamp and motion.

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>

#include "effects/a-type-encoder/a-type-encoder-level-match.h"

namespace {
using acfx::a_type_encoder_effect::kLevelMatchGateLufs;
using acfx::a_type_encoder_effect::kLevelMatchLimitDb;
using acfx::a_type_encoder_effect::LevelMatch;

constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;
constexpr int kSecond = 48000;

double dbToLinear(double db) { return std::pow(10.0, db / 20.0); }
double sine(int n, double amplitude = 0.1) { return amplitude * std::sin(2.0 * kPi * 997.0 * n / kRate); }

struct Feeder {
    LevelMatch lm;
    int n = 0;
    int channels;
    double amplitude = 0.1;  // loud enough that a gap of -54 dB leaves the encoded signal above the gate
    explicit Feeder(int ch = 1) : channels(ch) { lm.prepare(kRate, ch); }

    // Every channel carries the same dry sine and a wet sine gapDb above it.
    void run(int samples, double gapDb, bool dryAudible) {
        const double k = dbToLinear(gapDb);
        for (int i = 0; i < samples; ++i, ++n) {
            for (int c = 0; c < channels; ++c) lm.measure(c, sine(n, amplitude), sine(n, amplitude) * k);
            lm.endSample(dryAudible);
        }
    }
    void runConstant(int samples, double dry, double wet, bool dryAudible) {
        for (int i = 0; i < samples; ++i, ++n) {
            for (int c = 0; c < channels; ++c) lm.measure(c, dry, wet);
            lm.endSample(dryAudible);
        }
    }
};
}  // namespace

TEST_CASE("level match: the target is the loudness gap") {
    Feeder f;
    f.run(4 * kSecond, 6.0, false);
    CHECK(f.lm.targetDb() == doctest::Approx(6.0).epsilon(0.05 / 6.0));
}

TEST_CASE("level match: dry not audible follows within 100 ms") {
    Feeder f;
    int reached = -1;
    for (int i = 0; i < 6 * kSecond && reached < 0; ++i) {
        f.run(1, 6.0, false);
        if (f.lm.targetDb() >= 5.95) reached = i;
    }
    REQUIRE(reached >= 0);
    // 100 ms after the target first reaches 6 dB, g is within 0.1 dB of it (tau = 20 ms).
    f.run(4800, 6.0, false);
    CHECK(std::abs(f.lm.gainDb() - f.lm.targetDb()) < 0.1);
    CHECK(f.lm.gainDb() == doctest::Approx(f.lm.targetDb() * (1.0 - std::exp(-5.0))).epsilon(0.02));
}

TEST_CASE("level match: dry audible moves at most 1 dB per second") {
    Feeder f;
    double previous = f.lm.gainDb();
    const double step = 1.0 / kRate;
    bool reachedTarget = false;
    int sinceTarget = 0;
    bool gReached = false;
    for (int i = 0; i < 12 * kSecond; ++i) {
        f.run(1, 6.0, true);
        const double g = f.lm.gainDb();
        REQUIRE(std::abs(g - previous) <= step * (1.0 + 1e-9));
        previous = g;
        if (!reachedTarget && f.lm.targetDb() >= 5.95) reachedTarget = true;
        if (reachedTarget) {
            ++sinceTarget;
            if (!gReached && std::abs(g - f.lm.targetDb()) < 1e-9) {
                gReached = true;
                CHECK(sinceTarget <= static_cast<int>(6.1 * kRate));
            }
        }
    }
    CHECK(gReached);
    CHECK(f.lm.gainDb() == doctest::Approx(f.lm.targetDb()));
}

TEST_CASE("level match: the gap is clamped to the limit (48 dB)") {
    Feeder up;
    up.run(4 * kSecond, kLevelMatchLimitDb + 6.0, false);
    CHECK(up.lm.targetDb() == doctest::Approx(kLevelMatchLimitDb).epsilon(0.001));
    CHECK(up.lm.atLimit());
    Feeder down;
    down.amplitude = 1.0;
    down.run(4 * kSecond, -(kLevelMatchLimitDb + 6.0), false);
    CHECK(down.lm.targetDb() == doctest::Approx(-kLevelMatchLimitDb).epsilon(0.001));
    CHECK(down.lm.atLimit());
    Feeder within;
    within.run(4 * kSecond, 6.0, false);
    CHECK_FALSE(within.lm.atLimit());
}

TEST_CASE("level match: clamped, the slew limit holds, and the limit is reported once g is on it") {
    for (const double gap : {kLevelMatchLimitDb + 6.0, -(kLevelMatchLimitDb + 6.0)}) {
        CAPTURE(gap);
        Feeder f;
        f.amplitude = 1.0;
        const double step = 1.0 / kRate;
        double previous = f.lm.gainDb();
        bool stepsHeld = true, reportedEarly = false;
        int reachedAt = -1;
        for (int i = 0; i < 64 * kSecond; ++i) {
            f.run(1, gap, true);
            const double g = f.lm.gainDb();
            stepsHeld = stepsHeld && std::abs(g - previous) <= step * (1.0 + 1e-9);
            previous = g;
            if (reachedAt < 0 && g == f.lm.targetDb() && std::abs(g) == kLevelMatchLimitDb) reachedAt = i;
            reportedEarly = reportedEarly || (f.lm.atLimit() && std::abs(g) < kLevelMatchLimitDb);
        }
        CHECK(stepsHeld);
        CHECK(reachedAt > 47 * kSecond);  // 48 dB at 1 dB/s from 0 dB, once the target is up
        CHECK(f.lm.gainDb() == std::copysign(kLevelMatchLimitDb, gap));
        CHECK(f.lm.atLimit());
        CHECK_FALSE(reportedEarly);
    }
}

TEST_CASE("level match: silence holds the target") {
    Feeder f;
    f.run(4 * kSecond, 6.0, false);
    REQUIRE(std::abs(f.lm.targetDb() - 6.0) < 0.05);
    f.runConstant(5 * kSecond, 0.0, 0.0, false);
    CHECK(std::abs(f.lm.targetDb() - 6.0) < 0.05);
    CHECK(std::abs(f.lm.gainDb() - 6.0) < 0.05);
}

TEST_CASE("level match: DC only holds the target") {
    Feeder f;
    f.run(4 * kSecond, 6.0, false);
    REQUIRE(std::abs(f.lm.targetDb() - 6.0) < 0.05);
    f.runConstant(4 * kSecond, 0.0, 0.0, false);  // flush the window; no step transient from the sine
    // DC with a 6 dB gap the other way. A DC step is a real transient that K-weighting passes
    // briefly; at this size that transient stays under the gate, and once it has passed the
    // steady DC reads as silence, so the target holds (asserted after the first second and at the end).
    f.runConstant(kSecond, 0.01, 0.005, false);
    CHECK(std::abs(f.lm.targetDb() - 6.0) < 0.05);
    f.runConstant(7 * kSecond, 0.01, 0.005, false);
    CHECK(std::abs(f.lm.targetDb() - 6.0) < 0.05);
}

TEST_CASE("level match: reset keeps g, prepare clears it") {
    Feeder f;
    f.run(4 * kSecond, 6.0, false);
    const double g = f.lm.gainDb();
    const double target = f.lm.targetDb();
    REQUIRE(g > 5.0);
    f.lm.reset();
    CHECK(f.lm.gainDb() == g);
    CHECK(f.lm.targetDb() == target);
    f.lm.prepare(kRate, 1);
    CHECK(f.lm.gainDb() == 0.0);
    CHECK(f.lm.targetDb() == 0.0);
    CHECK(f.lm.gainLinear() == 1.0);
}

TEST_CASE("level match: prepare rejects bad arguments") {
    LevelMatch lm;
    CHECK_THROWS_AS(lm.prepare(kRate, 0), std::invalid_argument);
    CHECK_THROWS_AS(lm.prepare(kRate, 3), std::invalid_argument);
    CHECK_THROWS_AS(lm.prepare(0.0, 1), std::invalid_argument);
}

TEST_CASE("level match: a skipped (failed) channel does not move the target toward the dry level") {
    // Same dry level on both channels; the wet is 3 dB above its dry on channel 0 and 9 dB on channel 1.
    // Both channels measured: the summed gap is 10*log10((10^0.3 + 10^0.9) / 2) = 6.96 dB.
    // Channel 1 skipped for longer than the 3 s window: only channel 0 counts, so the gap is 3 dB.
    // A naive version (dry pushed, zero wet pushed) would read 10*log10(10^0.3 / 2) = -0.02 dB.
    LevelMatch lm;
    lm.prepare(kRate, 2);
    const double k0 = dbToLinear(3.0);
    const double k1 = dbToLinear(9.0);
    int n = 0;
    for (int i = 0; i < 4 * kSecond; ++i, ++n) {
        lm.measure(0, sine(n), sine(n) * k0);
        lm.measure(1, sine(n), sine(n) * k1);
        lm.endSample(false);
    }
    CHECK(std::abs(lm.targetDb() - 6.96) < 0.1);
    CHECK(lm.targetDb() - 3.0 > 1.0);  // the test has teeth: two channels differ from channel 0 alone
    for (int i = 0; i < 4 * kSecond; ++i, ++n) {
        lm.measure(0, sine(n), sine(n) * k0);
        lm.skipChannel(1);
        lm.endSample(false);
    }
    CHECK(std::abs(lm.targetDb() - 3.0) < 0.1);
}

namespace {
bool allFinite(const LevelMatch& lm) {
    bool finite = true;
    lm.visitState([&](double s) { finite = finite && std::isfinite(s); });
    return finite;
}
}  // namespace

TEST_CASE("level match: a non-finite sample is not measured, so the tracker keeps tracking") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    Feeder f(2);
    f.run(4 * kSecond, 6.0, false);
    REQUIRE(std::abs(f.lm.targetDb() - 6.0) < 0.1);
    f.lm.measure(0, nan, 0.01);
    f.lm.measure(1, 0.01, inf);
    f.lm.endSample(false);
    f.lm.measure(0, -inf, nan);
    f.lm.measure(1, 0.01, 0.01);
    f.lm.endSample(false);
    CHECK(allFinite(f.lm));
    f.run(4 * kSecond, 3.0, false);
    CHECK(std::abs(f.lm.targetDb() - 3.0) < 0.1);
    CHECK(std::abs(f.lm.gainDb() - 3.0) < 0.1);
}

TEST_CASE("level match: reset clears the meters only when their state is not finite") {
    SUBCASE("finite: the history is kept") {
        Feeder f;
        f.run(4 * kSecond, 6.0, false);
        f.lm.reset();
        f.run(4800, 0.0, false);  // one hop: 29 of the 30 hops in the window still carry the 6 dB gap
        CHECK(f.lm.targetDb() > 5.0);
    }
    SUBCASE("not finite (an overflow in the filters): the meters start fresh, g and the target are kept") {
        Feeder f;
        f.run(4 * kSecond, 6.0, false);
        const double g = f.lm.gainDb();
        for (int i = 0; i < 64; ++i) {
            f.lm.measure(0, (i % 2 == 0 ? 1.0 : -1.0) * 1e308, 1e308);
            f.lm.endSample(false);
        }
        REQUIRE_FALSE(allFinite(f.lm));
        CHECK(std::isfinite(f.lm.targetDb()));
        CHECK(std::isfinite(f.lm.gainDb()));
        f.lm.reset();
        CHECK(allFinite(f.lm));
        CHECK(std::abs(f.lm.gainDb() - g) < 0.1);
        f.run(4800, 0.0, false);  // one hop, fresh history: the gap reads 0 dB at once
        CHECK(std::abs(f.lm.targetDb()) < 0.1);
    }
}

TEST_CASE("level match: a fade through the gate holds the target at its value at the gate") {
    // 4 s at a 6 dB gap, then a 6 s fade of 100 dB (the dry signal from -23 LUFS to -123) while the
    // gap moves from 6 dB to -6 dB, then 15 s more at the faded level and gap. Twin meters fed
    // the same samples say when the last hop with both readings at or above the gate ended.
    using acfx::metering::ShortTermLoudness;
    LevelMatch lm;
    lm.prepare(kRate, 1);
    ShortTermLoudness<2> dryMeter, wetMeter;
    dryMeter.prepare(kRate, 1);
    wetMeter.prepare(kRate, 1);
    const int steady = 4 * kSecond, fade = 6 * kSecond, total = steady + fade + 15 * kSecond;
    double targetAtGate = 0.0, gAtGate = 0.0;
    int lastGatedHop = -1;
    double lowest = 1e9, highest = -1e9, lastTarget = 0.0;
    bool targetHeld = true;
    for (int n = 0; n < total; ++n) {
        const double t = n < steady ? 0.0 : std::min(1.0, static_cast<double>(n - steady) / fade);
        const double dry = sine(n) * dbToLinear(-100.0 * t);
        const double wet = dry * dbToLinear(6.0 - 12.0 * t);
        lm.measure(0, dry, wet);
        lm.endSample(true);
        dryMeter.push(0, dry);
        wetMeter.push(0, wet);
        dryMeter.endSample();
        wetMeter.endSample();
        if (dryMeter.hopEnded() && dryMeter.lufs() >= kLevelMatchGateLufs && wetMeter.lufs() >= kLevelMatchGateLufs) {
            lastGatedHop = n;
            targetAtGate = lm.targetDb();
            gAtGate = lm.gainDb();
            lowest = std::min(gAtGate, targetAtGate);
            highest = std::max(gAtGate, targetAtGate);
            lastTarget = targetAtGate;
            continue;
        }
        if (lastGatedHop < steady) continue;
        targetHeld = targetHeld && lm.targetDb() == lastTarget;
        lowest = std::min(lowest, lm.gainDb());
        highest = std::max(highest, lm.gainDb());
    }
    REQUIRE(lastGatedHop > steady);
    REQUIRE(lastGatedHop < steady + fade);           // the signal crossed the gate during the fade
    CHECK(std::abs(targetAtGate - 6.0) > 1.0);       // the target followed the fade until the gate
    CHECK(targetHeld);                               // and held after it
    CHECK(lowest >= std::min(gAtGate, targetAtGate));  // g never moved past its value at the gate
    CHECK(highest <= std::max(gAtGate, targetAtGate));
    CHECK(lm.gainDb() == targetAtGate);              // and settled on the held target
}

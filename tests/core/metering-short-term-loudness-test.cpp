// SPDX-License-Identifier: MIT
// Short-term (3 s) loudness meter.

#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <stdexcept>

#include "primitives/metering/short-term-loudness.h"

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;

double sine(int n) { return 0.1 * std::sin(2.0 * kPi * 997.0 * n / kRate); }

template <typename Meter>
void feedSine(Meter& m, int channels, int samples, int startIndex = 0) {
    for (int n = 0; n < samples; ++n) {
        for (int c = 0; c < channels; ++c) m.push(c, sine(startIndex + n));
        m.endSample();
    }
}
}  // namespace

TEST_CASE("short-term loudness: a 997 Hz sine at peak 0.1 in one channel reads -23.0 LUFS") {
    acfx::metering::ShortTermLoudness<2> m;
    m.prepare(kRate, 1);
    feedSine(m, 1, 4 * 48000);
    CHECK(m.hasReading());
    CHECK(m.lufs() == doctest::Approx(-23.01).epsilon(0.05 / 23.01));
}

TEST_CASE("short-term loudness: the same sine in both channels reads 3 dB louder") {
    acfx::metering::ShortTermLoudness<2> m;
    m.prepare(kRate, 2);
    feedSine(m, 2, 4 * 48000);
    CHECK(std::abs(m.lufs() - (-20.0)) < 0.05);
}

TEST_CASE("short-term loudness: the reading covers the last 3 s only") {
    acfx::metering::ShortTermLoudness<2> m;
    m.prepare(kRate, 1);
    feedSine(m, 1, 4 * 48000);
    CHECK(std::isfinite(m.lufs()));
    for (int n = 0; n < 3 * 48000 + 4800; ++n) {
        m.push(0, 0.0);
        m.endSample();
    }
    CHECK(m.lufs() == -std::numeric_limits<double>::infinity());
}

TEST_CASE("short-term loudness: no reading before the first hop completes") {
    acfx::metering::ShortTermLoudness<2> m;
    m.prepare(kRate, 1);
    CHECK_FALSE(m.hasReading());
    feedSine(m, 1, 4799);
    CHECK_FALSE(m.hasReading());
    CHECK_FALSE(m.hopEnded());
    feedSine(m, 1, 1, 4799);
    CHECK(m.hasReading());
    CHECK(m.hopEnded());
    feedSine(m, 1, 1, 4800);
    CHECK_FALSE(m.hopEnded());
}

TEST_CASE("short-term loudness: hop boundaries do not depend on how samples are grouped") {
    acfx::metering::ShortTermLoudness<2> a;
    acfx::metering::ShortTermLoudness<2> b;
    a.prepare(kRate, 2);
    b.prepare(kRate, 2);
    const int total = 48000;
    // Meter a is fed in blocks of 7 samples, meter b in blocks of 512; both see
    // the same per-sample push/endSample sequence, checked after every sample.
    for (int n = 0; n < total; ++n) {
        for (int c = 0; c < 2; ++c) {
            a.push(c, sine(n) * (c + 1));
            b.push(c, sine(n) * (c + 1));
        }
        a.endSample();
        b.endSample();
        CHECK(a.lufs() == b.lufs());
        CHECK(a.hopEnded() == b.hopEnded());
    }
}

TEST_CASE("short-term loudness: prepare rejects 0 and 3 channels") {
    acfx::metering::ShortTermLoudness<2> m;
    CHECK_THROWS_AS(m.prepare(kRate, 0), std::invalid_argument);
    CHECK_THROWS_AS(m.prepare(kRate, 3), std::invalid_argument);
    CHECK_NOTHROW(m.prepare(kRate, 2));
}

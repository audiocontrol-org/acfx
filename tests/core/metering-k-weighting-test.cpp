// SPDX-License-Identifier: MIT
// K-weighting coefficients and response across sample rates.

#include <doctest/doctest.h>

#include <cmath>
#include <complex>
#include <stdexcept>

#include "primitives/metering/k-weighting.h"

namespace {
using acfx::metering::Biquad;

double biquadMagnitude(const Biquad& q, double f, double fs) {
    const double w = 2.0 * 3.14159265358979323846 * f / fs;
    const std::complex<double> z1 = std::polar(1.0, -w);
    const std::complex<double> z2 = std::polar(1.0, -2.0 * w);
    return std::abs((q.b0 + q.b1 * z1 + q.b2 * z2) / (1.0 + q.a1 * z1 + q.a2 * z2));
}

double responseDb(double f, double fs) {
    const auto c = acfx::metering::kWeightingFor(fs);
    return 20.0 * std::log10(biquadMagnitude(c.shelf, f, fs) * biquadMagnitude(c.highPass, f, fs));
}
}  // namespace

TEST_CASE("K-weighting: the 48 kHz coefficients match BS.1770") {
    const auto c = acfx::metering::kWeightingFor(48000.0);
    CHECK(c.shelf.b0 == doctest::Approx(1.53512485958697).epsilon(1e-6));
    CHECK(c.shelf.b1 == doctest::Approx(-2.69169618940638).epsilon(1e-6));
    CHECK(c.shelf.b2 == doctest::Approx(1.19839281085285).epsilon(1e-6));
    CHECK(c.shelf.a1 == doctest::Approx(-1.69065929318241).epsilon(1e-6));
    CHECK(c.shelf.a2 == doctest::Approx(0.73248077421585).epsilon(1e-6));
    CHECK(c.highPass.b0 == doctest::Approx(1.0).epsilon(1e-6));
    CHECK(c.highPass.b1 == doctest::Approx(-2.0).epsilon(1e-6));
    CHECK(c.highPass.b2 == doctest::Approx(1.0).epsilon(1e-6));
    CHECK(c.highPass.a1 == doctest::Approx(-1.99004745483398).epsilon(1e-6));
    CHECK(c.highPass.a2 == doctest::Approx(0.99007225036621).epsilon(1e-6));
}

TEST_CASE("K-weighting: the response at every supported rate matches 48 kHz within 0.1 dB") {
    for (const double fs : {44100.0, 64000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        for (const double f : {100.0, 1000.0, 10000.0}) {
            CAPTURE(fs);
            CAPTURE(f);
            const double deviation = std::abs(responseDb(f, fs) - responseDb(f, 48000.0));
            CAPTURE(deviation);
            CHECK(deviation < 0.1);
        }
    }
}

TEST_CASE("K-weighting: DC is removed") {
    acfx::metering::KWeighting k;
    k.prepare(48000.0);
    double y = 0.0;
    for (int i = 0; i < 96000; ++i) y = k.process(0.5);
    CHECK(std::abs(y) < 1e-6);
}

TEST_CASE("K-weighting: a rate of zero or less is rejected") {
    CHECK_THROWS_AS(acfx::metering::kWeightingFor(0.0), std::invalid_argument);
    CHECK_THROWS_AS(acfx::metering::kWeightingFor(-44100.0), std::invalid_argument);
}

TEST_CASE("K-weighting: after a burst, silence settles at exactly zero, never through subnormals") {
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        CAPTURE(fs);
        acfx::metering::KWeighting k;
        k.prepare(fs);
        for (int i = 0; i < 4800; ++i) (void)k.process(0.9 * std::sin(0.05 * i));
        int subnormals = 0;
        for (long i = 0; i < static_cast<long>(30.0 * fs); ++i) {
            const double y = k.process(0.0);
            subnormals += std::fpclassify(y) == FP_SUBNORMAL ? 1 : 0;
            k.visitState([&](double s) { subnormals += std::fpclassify(s) == FP_SUBNORMAL ? 1 : 0; });
        }
        CHECK(subnormals == 0);
        bool zero = true;
        k.visitState([&](double s) { zero = zero && s == 0.0; });
        CHECK(zero);
    }
}

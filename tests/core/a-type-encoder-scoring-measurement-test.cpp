// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-scoring-measurement-test.cpp: the two window measurements the operator ruled on
// 2026-12-16 (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, "Operator,
// 2026-12-16"), on analytic signals.
//
// Models: the band-limited AC RMS (band-limited-rms.h) reading pure sines with a constant at
//   every C1 grid frequency, 20 Hz to 20 kHz, at 48 kHz within 1e-4 dB, and sines with every
//   harmonic below Nyquist present (including those closest to Nyquist) against √(Σ A_k²/2); the
//   window's sample span; the sine fit (small-signal.h) exact on pure sines with a constant
//   (1e-9 relative, 1e-7 deg), equal to the single-bin DFT when 20 cycles are a whole number of
//   samples, and the ratio of two taps.
// Omits: the encoder (plan B, Tasks 2-4).
// Reference: validation-method.md, C1 and C3.

#include <doctest/doctest.h>

#include "a-type-encoder-scoring/band-limited-rms.h"
#include "a-type-encoder-scoring/settling.h"
#include "a-type-encoder-scoring/small-signal.h"

#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace {

namespace sc = acfx::tools::a_type_encoder_scoring;
constexpr double kPi = std::numbers::pi;
constexpr double kFs = 48000.0;

// The C1 grid, 20·10^(k/10) Hz, k = 0..30, computed here.
std::vector<double> c1Grid() {
    std::vector<double> out;
    for (int k = 0; k <= 30; ++k) out.push_back(20.0 * std::pow(10.0, k / 10.0));
    return out;
}

// A stop that is a cycle boundary with the 20 cycles before it inside the render and past 0.25 s.
double stopFor(double f) { return sc::cycleBoundaryAtOrBefore(std::max(0.25 + 20.0 / f, 1.05), f); }

struct Harmonic {
    int k;
    double amplitude;
    double phase;
};

std::vector<double> render(double f, double dc, const std::vector<Harmonic>& hs, std::size_t n) {
    std::vector<double> x(n, dc);
    for (std::size_t i = 0; i < n; ++i) {
        for (const Harmonic& h : hs) x[i] += h.amplitude * std::sin(2 * kPi * h.k * f * static_cast<double>(i) / kFs + h.phase);
    }
    return x;
}

double rmsOf(const std::vector<Harmonic>& hs) {
    double p = 0;
    for (const Harmonic& h : hs) p += h.amplitude * h.amplitude / 2;
    return std::sqrt(p);
}

}  // namespace

TEST_SUITE("a-type-encoder scoring") {

TEST_CASE("the window holds the samples whose times lie in the 20 cycles ending at the stop") {
    const sc::SampleWindow w = sc::sampleWindow(kFs, 1000.0, 0.5, 20);
    CHECK(w.first == 23040);
    CHECK(w.count == 960);
    const sc::SampleWindow v = sc::sampleWindow(kFs, 5000.0 / 3.0, 0.6, 20);  // 28.8 samples per cycle
    CHECK(static_cast<double>(v.first) >= (0.6 - 0.012) * kFs - 1e-6);
    CHECK(static_cast<double>(v.first - 1) < (0.6 - 0.012) * kFs);
    CHECK(static_cast<double>(v.first + v.count) >= 0.6 * kFs - 1e-6);
    CHECK_THROWS_AS(sc::sampleWindow(kFs, 20.0, 0.5, 20), std::invalid_argument);
}

TEST_CASE("the band-limited AC RMS reads a pure sine within 1e-4 dB from 20 Hz to 20 kHz at 48 kHz") {
    for (double f : c1Grid()) {
        CAPTURE(f);
        const double stop = stopFor(f);
        const std::vector<Harmonic> hs{{1, 0.3, 0.7}};
        const auto x = render(f, 0.05, hs, static_cast<std::size_t>(stop * kFs) + 8);
        sc::BandLimitedWindowMeter meter(kFs, f);
        const double rms = meter.windowRms(x, stop, 20);
        CHECK(std::fabs(20 * std::log10(rms / rmsOf(hs))) < 1e-4);
    }
}

TEST_CASE("the band-limited AC RMS reads a sine with every harmonic below Nyquist") {
    // 1 kHz (whole samples per cycle), and C1 grid points whose top harmonic lies closest to
    // Nyquist: 3990.5 Hz (k = 6 at 23943 Hz) and 158.87 Hz (k = 151 at 23989 Hz).
    for (double f : {1000.0, 20.0 * std::pow(10.0, 23 / 10.0), 20.0 * std::pow(10.0, 9 / 10.0)}) {
        CAPTURE(f);
        const int k = sc::harmonicsBelowNyquist(kFs, f);
        std::vector<Harmonic> hs;
        for (int h = 1; h <= k; ++h) hs.push_back({h, 0.2 / h + 0.01 * (h % 3), 0.37 * h});
        const double stop = stopFor(f);
        const auto x = render(f, -0.1, hs, static_cast<std::size_t>(stop * kFs) + 8);
        sc::BandLimitedWindowMeter meter(kFs, f);
        CHECK(std::fabs(20 * std::log10(meter.windowRms(x, stop, 20) / rmsOf(hs))) < 1e-4);
        // Each harmonic's amplitude is recovered, the top one included.
        const sc::SampleWindow w = sc::sampleWindow(kFs, f, stop, 20);
        const sc::HarmonicWindowFit fit(kFs, f, w.count);
        const std::vector<double> c = fit.coefficients(std::span<const double>(x).subspan(w.first, w.count));
        CHECK(std::hypot(c[2 * k - 1], c[2 * k]) == doctest::Approx(hs.back().amplitude).epsilon(1e-6));
    }
}

TEST_CASE("the harmonic count stops strictly below Nyquist") {
    CHECK(sc::harmonicsBelowNyquist(kFs, 3000.0) == 7);  // 8 x 3 kHz is Nyquist itself
    CHECK(sc::harmonicsBelowNyquist(kFs, 20000.0) == 1);
    CHECK(sc::harmonicsBelowNyquist(kFs, 20.0) == 1199);
    CHECK_THROWS_AS(sc::harmonicsBelowNyquist(kFs, 24000.0), std::invalid_argument);
}

TEST_CASE("the sine fit is exact on a pure sine with a constant") {
    const double a = 1e-4 * std::sqrt(2.0), phase = 1.234;
    for (double f : {25.178508235883346, 1261.9146889603874, 7962.143411069955, 15886.564694485653}) {
        CAPTURE(f);
        const double stop = stopFor(f);
        const auto n = static_cast<std::size_t>(stop * kFs) + 8;
        std::vector<double> x(n);
        for (std::size_t i = 0; i < n; ++i) x[i] = 3e-3 + a * std::cos(2 * kPi * f * static_cast<double>(i) / kFs + phase);
        const sc::SineFit fit = sc::fitSineOverCycles(x, kFs, f, stop);
        CHECK(std::abs(fit.phasor) == doctest::Approx(a).epsilon(1e-9));
        CHECK(std::fabs(std::arg(fit.phasor) * 180 / kPi - phase * 180 / kPi) < 1e-7);
        CHECK(fit.constant == doctest::Approx(3e-3).epsilon(1e-9));
    }
}

TEST_CASE("the sine fit equals the single-bin DFT when 20 cycles are a whole number of samples") {
    const double f = 1000.0, stop = 0.5;
    const std::size_t n = 30000;
    std::vector<double> x(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / kFs;
        x[i] = 0.2 * std::sin(2 * kPi * f * t + 0.4) + 0.05 * std::sin(2 * kPi * 3 * f * t) + 0.01 * std::sin(2 * kPi * 137.0 * t);
    }
    const sc::SampleWindow w = sc::sampleWindow(kFs, f, stop, 20);
    REQUIRE(w.count == 960);
    std::complex<double> dft(0, 0);
    for (std::size_t i = w.first; i < w.first + w.count; ++i) {
        dft += x[i] * std::polar(1.0, -2 * kPi * f * static_cast<double>(i) / kFs);
    }
    dft *= 2.0 / static_cast<double>(w.count);
    const sc::SineFit fit = sc::fitSineOverCycles(x, kFs, f, stop);
    CHECK(std::abs(fit.phasor - dft) < 1e-12 * std::abs(dft));
}

TEST_CASE("the ratio of two taps' fits gives gain and phase") {
    const double f = 1588.6564694485642, stop = 0.6, gainDb = -3.7, shiftDeg = 61.0;
    const auto n = static_cast<std::size_t>(stop * kFs) + 8;
    std::vector<double> in(n), out(n);
    const double g = std::pow(10.0, gainDb / 20);
    for (std::size_t i = 0; i < n; ++i) {
        const double th = 2 * kPi * f * static_cast<double>(i) / kFs;
        in[i] = 1e-4 * std::sin(th);
        out[i] = 1e-4 * g * std::sin(th + shiftDeg * kPi / 180) + 2e-3;
    }
    const sc::TransferPoint h = sc::transferOf(sc::fitSineOverCycles(out, kFs, f, stop), sc::fitSineOverCycles(in, kFs, f, stop));
    CHECK(h.magnitudeDb == doctest::Approx(gainDb).epsilon(1e-9));
    CHECK(std::fabs(h.phaseDeg - shiftDeg) < 1e-7);
}

}  // TEST_SUITE

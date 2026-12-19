// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-engine-timing-test.cpp: the real-time engine's detector timing factor (plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 3; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md decision 7, §6).
//
// Models: the timing factor t scales the detector's smoothing capacitors in every band: Cn06 (the
//   control-line integrator) and Cn10 (the pre-integrator's lag-lead), the two capacitors whose
//   time constants make the attack and release (docs/a-type-encoder/research/detector.md, "Attack
//   and release per band"). The coupling capacitors (Cn07 at the mix, Cn08 and Cn09 at the
//   rectifier) are not touched. Each companion's k = h/(2·C·t). Expectations, each from the plan:
//   - t is refused outside [0.25, 4] or not finite (design §4: 0.25× to 4×);
//   - changing t between samples keeps every capacitor's voltage (and current), and sets
//     k06 = h/(2·C06·t), k10 = h/(2·C10·t) in every band;
//   - at 0.5 and 2 the settled control voltage of a C3 sine (1 kHz, −30 and −10 dBV; the mean over
//     the last 20 ms, a whole number of periods, after 4 s: band 1 at 2× still moves at 1.5 s)
//     matches the 1× value, in every band, both paths: the capacitors set the timing, not the
//     static curve. BOUND (operator amendment 2026-12-17; the plan first asked 1e-6): measured, up to
//     7.1e-6 (band 3, −30 dBV, t 0.5) with the runs settled (the mean moves by ~1e-15 relative
//     between the last two 20 ms windows). They are the ripple's own shift of the mean: the
//     ripple scales by 1/t, the mean by 1/t², i.e. Vc(t) = Vc(∞) − c/t² and the shift from 1× is
//     c·(1 − 1/t²) (band 3 at −30 dBV, measured: −3.5e-5, −7.1e-6, +1.8e-6, +2.2e-6 at t = 0.25,
//     0.5, 2, 4; c = 2.4e-6 gives −3.6e-5, −7.1e-6, +1.8e-6, +2.2e-6). So the test gates the
//     difference at 1e-5 relative and checks that law: where the 0.5× shift is above 1e-7, the 2×
//     shift is −1/4 of it ((1 − 1/4)/(1 − 4)), within [−0.3, −0.2];
//   - C6 (−50 → −10 dBV at 1 kHz) control-voltage t90 per band at 0.5, 1 and 2: reported, not
//     gated (the plan expects it to scale by roughly t).
//   t at 1 is bit for bit the frozen baseline (a-type-encoder-engine-hooks-test.cpp).
// Omits: the effect's latching of t at the block boundary and its click test (Task 4 onwards).

#include <doctest/doctest.h>

#include "support/a-type-encoder-engine-baseline.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

namespace base = acfx::test_support::a_type_encoder_engine_baseline;
namespace lab = acfx::a_type_encoder;

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

std::vector<double> sine(double dbv, double seconds) {
    const double amplitude = std::sqrt(2.0) * std::pow(10.0, dbv / 20.0);
    std::vector<double> x(static_cast<std::size_t>(seconds * kRate));
    for (std::size_t n = 0; n < x.size(); ++n) x[n] = amplitude * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(n) / kRate);
    return x;
}

lab::RealtimeEncoder prepared(bool vector) {
    lab::RealtimeEncoder enc;
    enc.prepare(kRate, base::kStock, base::liveLimiterTables(), base::liveStringTables(), lab::RealtimeNewtonOptions{},
                vector ? lab::RealtimeEnginePath::vector : lab::RealtimeEnginePath::scalar);
    return enc;
}

// Each band's control voltage per sample at timing factor t.
std::array<std::vector<double>, 4> controlTraces(bool vector, double t, const std::vector<double>& x) {
    lab::RealtimeEncoder enc = prepared(vector);
    REQUIRE(enc.setTimingFactor(t));
    std::array<std::vector<double>, 4> vc;
    for (double v : x) {
        enc.processSample(v);
        for (int b = 1; b <= 4; ++b) vc[static_cast<std::size_t>(b - 1)].push_back(enc.controlVolts(b));
    }
    REQUIRE(enc.status().ok());
    return vc;
}

std::vector<bool> paths() {
    std::vector<bool> p{false};
    if (lab::vectorPathAvailable()) p.push_back(true);
    return p;
}

}  // namespace

TEST_SUITE("a-type-encoder engine timing") {

TEST_CASE("the timing factor refuses a value outside 0.25-4 or not finite") {
    lab::RealtimeEncoder enc = prepared(false);
    CHECK(enc.timingFactor() == 1.0);
    CHECK_FALSE(enc.setTimingFactor(0.24));
    CHECK_FALSE(enc.setTimingFactor(4.01));
    CHECK_FALSE(enc.setTimingFactor(std::nan("")));
    CHECK_FALSE(enc.setTimingFactor(INFINITY));
    CHECK(enc.timingFactor() == 1.0);
    CHECK(enc.setTimingFactor(0.25));
    CHECK(enc.setTimingFactor(4.0));
    CHECK(enc.timingFactor() == 4.0);
}

TEST_CASE("changing the timing factor between samples keeps the capacitor voltages and scales Cn06 and Cn10") {
    for (bool vector : paths()) {
        CAPTURE(vector);
        lab::RealtimeEncoder enc = prepared(vector);
        for (double v : sine(-10.0, 0.05)) enc.processSample(v);
        std::array<lab::StepMode, 4> before{};
        for (int b = 1; b <= 4; ++b) before[static_cast<std::size_t>(b - 1)] = enc.compressor(b).core().mode();
        REQUIRE(enc.setTimingFactor(2.0));
        const double h = 1.0 / kRate;
        for (int b = 1; b <= 4; ++b) {
            CAPTURE(b);
            const lab::StepMode& was = before[static_cast<std::size_t>(b - 1)];
            const lab::StepMode& now = enc.compressor(b).core().mode();
            const lab::DetectorElements& e = enc.compressor(b).core().elements();
            CHECK(now.c06.v == was.c06.v);
            CHECK(now.c06.i == was.c06.i);
            CHECK(now.c10.v == was.c10.v);
            CHECK(now.c10.i == was.c10.i);
            CHECK(now.c06.k == h / (2.0 * e.c06 * 2.0));
            CHECK(now.c10.k == h / (2.0 * e.c10 * 2.0));
            // The coupling capacitors are not timing capacitors.
            CHECK(now.c08.k == was.c08.k);
            CHECK(now.c09.k == was.c09.k);
            CHECK(now.c08.v == was.c08.v);
            CHECK(now.c09.v == was.c09.v);
        }
        for (double v : sine(-10.0, 0.01)) enc.processSample(v);
        CHECK(enc.status().ok());
    }
}

TEST_CASE("the settled control voltage of a C3 sine does not depend on the timing factor") {
    for (bool vector : paths()) {
        for (double dbv : {-30.0, -10.0}) {
            CAPTURE(vector);
            CAPTURE(dbv);
            const std::vector<double> x = sine(dbv, 4.0);
            const std::size_t window = static_cast<std::size_t>(0.02 * kRate);
            const auto settled = [&](const std::array<std::vector<double>, 4>& vc) {
                std::array<double, 4> m{};
                for (std::size_t b = 0; b < 4; ++b) {
                    double s = 0.0;
                    for (std::size_t n = x.size() - window; n < x.size(); ++n) s += vc[b][n];
                    m[b] = s / static_cast<double>(window);
                }
                return m;
            };
            const std::array<double, 4> one = settled(controlTraces(vector, 1.0, x));
            const std::array<double, 4> half = settled(controlTraces(vector, 0.5, x));
            const std::array<double, 4> twice = settled(controlTraces(vector, 2.0, x));
            for (std::size_t b = 0; b < 4; ++b) {
                CAPTURE(b + 1);
                const double shiftHalf = (half[b] - one[b]) / one[b], shiftTwice = (twice[b] - one[b]) / one[b];
                MESSAGE("C3 " << dbv << " dBV, band " << b + 1 << ": settled Vc " << one[b] << " V at 1x; relative shift "
                              << shiftHalf << " at 0.5x, " << shiftTwice << " at 2x");
                CHECK(std::fabs(shiftHalf) <= 1e-5);
                CHECK(std::fabs(shiftTwice) <= 1e-5);
                if (std::fabs(shiftHalf) > 1e-7) {
                    const double ratio = shiftTwice / shiftHalf;
                    CAPTURE(ratio);
                    CHECK(ratio >= -0.3);
                    CHECK(ratio <= -0.2);
                }
            }
        }
    }
}

TEST_CASE("report: C6 control-voltage t90 per band at timing 0.5, 1 and 2") {
    const std::size_t step = static_cast<std::size_t>(0.1 * kRate);
    std::vector<double> x = sine(-50.0, 0.1);
    const std::vector<double> loud = sine(-10.0, 0.6);
    // The loud part continues the phase: 0.1 s is a whole number of 1 kHz periods.
    x.insert(x.end(), loud.begin(), loud.end());
    std::array<double, 4> t90One{};
    for (double t : {1.0, 0.5, 2.0}) {
        const std::array<std::vector<double>, 4> vc = controlTraces(false, t, x);
        for (std::size_t b = 0; b < 4; ++b) {
            const double from = vc[b][step - 1], to = vc[b].back();
            const double target = from + 0.9 * (to - from);
            std::size_t n = step;
            while (n < x.size() && (to > from ? vc[b][n] < target : vc[b][n] > target)) ++n;
            const double t90 = static_cast<double>(n - step) / kRate;
            if (t == 1.0) t90One[b] = t90;
            MESSAGE("C6 band " << b + 1 << ", t " << t << ": control-voltage t90 " << t90 * 1e3 << " ms (" << t90 / t90One[b]
                               << " of 1x)");
        }
    }
}

}  // TEST_SUITE

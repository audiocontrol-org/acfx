// a-type-encoder-encoder-test.cpp: the A-type encoder lab's summing networks and whole encoder
// (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 12).
//
// Models, each expectation derived here:
//   - all bands off: pin 4 = outputSumGain × the input low-pass output, the low-pass run here from
//     the generated coefficients by its difference equation (direct form II transposed, written
//     out), within 1e-15 relative; tp61 stays 0, so pin 8 does too;
//   - one band alone at DC: the line settles to G_mix/(G_mix + G_L), G_mix = 1/Rn09 (generated
//     mixingResistorOhm) and G_L = 51.391e-6 S (summing-network.ts LINE_LOAD_SIEMENS, the fitted
//     line load), hand-solved, within 1e-12 V once settled: after 10 time constants
//     τ = C530/(G_mix + G_L) (C530 = geq·h/2 from the table), or longer where the trapezoidal
//     rule's own pole (1 − h/2τ)/(1 + h/2τ) needs it (τ is about half a sample here, so the
//     discrete transient falls only by |pole| per sample: about 0.065 in band 3), until that
//     pole's decay is under 1e-14;
//   - silence keeps every tap within 1e-12 V of 0 and each control voltage within 1 µV of its
//     baseline (stock);
//   - process() equals processSample() bit for bit;
//   - prepare refuses 32 kHz (no generated tables) and a bandsOn with no generated line configuration, naming each.
// Omits: the equivalence with the reference fixture's step (Task 14).
// Reference: tools/a-type-encoder-research/src/block-sim.ts createBlockModel, mna.ts
//   transientStepper, summing-network.ts.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/encoder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;
namespace gen = acfx::labs::a_type_encoder::generated;

constexpr double kPi = 3.14159265358979323846;
constexpr double kLineLoadSiemens = 51.391e-6;  // summing-network.ts LINE_LOAD_SIEMENS

const lab::LimiterTables& sharedTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

bool bitEqual(double a, double b) {
    return std::memcmp(&a, &b, sizeof a) == 0;
}

}  // namespace

TEST_SUITE("a-type-encoder encoder") {

TEST_CASE("all bands off: pin 4 is the output gain times the input low-pass, tp61 and pin 8 stay 0") {
    lab::Encoder enc;
    enc.prepare(48000.0, {false, false, false, false}, sharedTables(), lab::kReferenceSolverTolerances);
    const gen::DigitalFilterTable& lp = gen::kFilterTables48000Hz.inputLowPass;
    REQUIRE(gen::kFilterTables48000Hz.sampleRateHz == 48000.0);
    std::vector<double> z(static_cast<std::size_t>(lp.order) + 1, 0.0);
    double largest = 0.0;
    for (int n = 0; n < 4800; ++n) {
        const double x = 0.5 * std::sin(2.0 * kPi * 1000.0 * n / 48000.0) + 0.2 * std::sin(2.0 * kPi * 17000.0 * n / 48000.0);
        // y = b0·x + z0; z[i−1] = b[i]·x − a[i]·y + z[i] (z[order] stays 0).
        const double v33 = lp.b[0] * x + z[0];
        for (int i = 1; i <= lp.order; ++i) {
            z[static_cast<std::size_t>(i - 1)] = lp.b[i] * x - lp.a[i] * v33 + z[static_cast<std::size_t>(i)];
        }
        const lab::EncoderTaps t = enc.processSample(x);
        CHECK(t.tp33 == v33);
        const double want = gen::kOutputSumGain * v33;
        largest = std::max(largest, std::fabs(t.pin4 - want) / std::max(std::fabs(want), 1e-300));
        CHECK(t.pin8 == 0.0);
    }
    CHECK(enc.status().ok());
    CHECK(largest <= 1e-15);
    CHECK(std::isnan(enc.controlVolts(1)));
}

TEST_CASE("one band alone: the line's DC gain is G_mix/(G_mix + G_L), hand-solved") {
    for (int band = 1; band <= 4; ++band) {
        CAPTURE(band);
        const gen::RateSummingTables& rate = gen::kSummingTables48000Hz;
        REQUIRE(rate.sampleRateHz == 48000.0);
        const gen::SummingTable& table = rate.line[2 + band];  // band1Alone .. band4Alone
        for (int b = 0; b < 4; ++b) {
            REQUIRE(gen::kLineConfigurationBandsOn[2 + band][b] == (b == band - 1));
        }
        const double gMix = 1.0 / gen::kBandParameters[band - 1].mixingResistorOhm;
        const double want = gMix / (gMix + kLineLoadSiemens);
        const double c530 = table.capacitors[0].geq / (2.0 * 48000.0);
        const double tau = c530 / (gMix + kLineLoadSiemens);
        // The trapezoidal rule's pole for s = −1/τ, (1 − h/2τ)/(1 + h/2τ): with τ about half a sample
        // its transient falls only by |pole| per sample, so 10 time constants may not reach 1e-12.
        const double h = 1.0 / 48000.0;
        const double pole = (1.0 - h / (2.0 * tau)) / (1.0 + h / (2.0 * tau));
        const int poleSamples = static_cast<int>(std::ceil(std::log(1e-14) / std::log(std::fabs(pole))));
        const int samples = std::max(static_cast<int>(std::ceil(10.0 * tau * 48000.0)) + 1, poleSamples);
        lab::SummingStepper line;
        line.prepare(table);
        std::array<double, 4> u{};
        u[static_cast<std::size_t>(band - 1)] = 1.0;
        for (int n = 0; n < samples; ++n) line.step(u.data());
        MESSAGE("band " << band << ": tau " << tau << " s, pole " << pole << " (" << samples << " samples), line " << line.voltage(table.line)
                        << " V against " << want << " V");
        CHECK(std::fabs(line.voltage(table.line) - want) <= 1e-12);
    }
}

TEST_CASE("silence keeps every tap at 0 and each control voltage at its baseline (stock)") {
    lab::Encoder enc;
    enc.prepare(48000.0, {true, true, true, true}, sharedTables(), lab::kReferenceSolverTolerances);
    double largestTap = 0.0;
    double largestControl = 0.0;
    for (int n = 0; n < 9600; ++n) {
        const lab::EncoderTaps t = enc.processSample(0.0);
        largestTap = std::max({largestTap, std::fabs(t.tp33), std::fabs(t.pin8), std::fabs(t.pin4)});
        for (int band = 1; band <= 4; ++band) {
            largestControl =
                std::max(largestControl, std::fabs(enc.controlVolts(band) - gen::kBandParameters[band - 1].baselineControlV));
        }
    }
    REQUIRE(enc.status().ok());
    MESSAGE("largest tap " << largestTap << " V, largest control departure " << largestControl << " V");
    CHECK(largestTap <= 1e-12);
    CHECK(largestControl <= 1e-6);
}

TEST_CASE("process equals processSample bit for bit") {
    const std::array<bool, 4> stock{true, true, true, true};
    lab::Encoder bySample;
    lab::Encoder byBlock;
    bySample.prepare(48000.0, stock, sharedTables(), lab::kReferenceSolverTolerances);
    byBlock.prepare(48000.0, stock, sharedTables(), lab::kReferenceSolverTolerances);
    constexpr std::size_t kN = 2400;
    std::vector<double> pin10(kN), tp33(kN), pin8(kN), pin4(kN);
    for (std::size_t n = 0; n < kN; ++n) {
        pin10[n] = 0.3 * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(n) / 48000.0) * (n < kN / 2 ? 1.0 : 0.1);
    }
    CHECK(byBlock.process(acfx::span<const double>(pin10.data(), kN / 3), acfx::span<double>(tp33.data(), kN / 3),
                    acfx::span<double>(pin8.data(), kN / 3), acfx::span<double>(pin4.data(), kN / 3)));
    CHECK(byBlock.process(acfx::span<const double>(pin10.data() + kN / 3, kN - kN / 3),
                    acfx::span<double>(tp33.data() + kN / 3, kN - kN / 3), acfx::span<double>(pin8.data() + kN / 3, kN - kN / 3),
                    acfx::span<double>(pin4.data() + kN / 3, kN - kN / 3)));
    bool identical = true;
    for (std::size_t n = 0; n < kN; ++n) {
        const lab::EncoderTaps t = bySample.processSample(pin10[n]);
        identical = identical && bitEqual(t.tp33, tp33[n]) && bitEqual(t.pin8, pin8[n]) && bitEqual(t.pin4, pin4[n]);
    }
    CHECK(bySample.status().ok());
    CHECK(byBlock.status().ok());
    CHECK(identical);
    for (int band = 1; band <= 4; ++band) CHECK(bitEqual(bySample.controlVolts(band), byBlock.controlVolts(band)));
}

TEST_CASE("prepare refuses 32 kHz and a band set with no generated line configuration, naming each") {
    lab::Encoder enc;
    try {
        enc.prepare(32000.0, {true, true, true, true}, sharedTables(), lab::kReferenceSolverTolerances);
        FAIL("32 kHz did not throw");
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("32000") != std::string::npos);
    }
    try {
        enc.prepare(48000.0, {true, true, false, false}, sharedTables(), lab::kReferenceSolverTolerances);
        FAIL("bands 1100 did not throw");
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("1100") != std::string::npos);
    }
}

TEST_CASE("decision 7 at the encoder: pin 10 at 1e4 V drives band 2's limiter beyond its table, then every output is NaN") {
    lab::Encoder enc;
    enc.prepare(48000.0, {true, true, true, true}, sharedTables(), lab::kReferenceSolverTolerances);
    // Sample 0 is 0 V (all quiet); from sample 1 pin 10 holds 1e4 V. Band 1 is reached first in
    // the per-sample order, but its band filter's first output at 1e4 V stays inside its limiter
    // table; band 2's does not (measured), so band 2 fails at sample 1.
    const lab::EncoderTaps quiet = enc.processSample(0.0);
    CHECK(std::isfinite(quiet.pin4));
    const lab::EncoderTaps first = enc.processSample(1e4);
    const lab::SolveStatus& s = enc.status().first;
    CHECK(s.failure == lab::SolveFailure::limiterDriveBeyondTable);
    CHECK(s.band == 2);
    CHECK(s.sampleIndex == 1);
    CHECK(std::isfinite(s.value));
    CHECK(std::fabs(s.value) > 0.8);  // the table ends at 0.8 V
    CHECK(std::string(lab::solveFailureName(s.failure)) == "limiterDriveBeyondTable");
    for (const lab::EncoderTaps& t : {first, enc.processSample(1e4), enc.processSample(0.0)}) {
        CHECK(std::isnan(t.tp33));
        CHECK(std::isnan(t.pin8));
        CHECK(std::isnan(t.pin4));
    }
    for (int band = 1; band <= 4; ++band) CHECK(std::isnan(enc.controlVolts(band)));
}

TEST_CASE("process() refuses spans of unequal length: NaN taps, false, state untouched") {
    const std::array<bool, 4> stock{true, true, true, true};
    lab::Encoder enc, reference;
    enc.prepare(48000.0, stock, sharedTables(), lab::kReferenceSolverTolerances);
    reference.prepare(48000.0, stock, sharedTables(), lab::kReferenceSolverTolerances);
    std::vector<double> pin10(64, 0.05), tp33(64, 1.0), pin8(63, 1.0), pin4(64, 1.0);
    CHECK_FALSE(enc.process(acfx::span<const double>(pin10.data(), pin10.size()), acfx::span<double>(tp33.data(), tp33.size()),
                            acfx::span<double>(pin8.data(), pin8.size()), acfx::span<double>(pin4.data(), pin4.size())));
    for (double v : tp33) CHECK(std::isnan(v));
    for (double v : pin8) CHECK(std::isnan(v));
    for (double v : pin4) CHECK(std::isnan(v));
    CHECK(enc.status().ok());
    // Untouched: the next sample equals a fresh encoder's first, bit for bit.
    const lab::EncoderTaps a = enc.processSample(0.05), b = reference.processSample(0.05);
    CHECK(bitEqual(a.pin4, b.pin4));
    CHECK(bitEqual(a.pin8, b.pin8));
}

TEST_CASE("compressor(band) refuses a band outside 1-4; an off band's compressor is not prepared") {
    lab::Encoder enc;
    enc.prepare(48000.0, {true, true, true, true}, sharedTables(), lab::kReferenceSolverTolerances);
    CHECK_THROWS_AS(enc.compressor(0), std::out_of_range);
    CHECK_THROWS_AS(enc.compressor(5), std::out_of_range);
    CHECK(enc.compressor(1).status().ok());
    enc.prepare(48000.0, {false, false, true, true}, sharedTables(), lab::kReferenceSolverTolerances);
    CHECK(enc.compressor(1).status().failure == lab::SolveFailure::notPrepared);
    CHECK(enc.compressor(2).status().failure == lab::SolveFailure::notPrepared);
    CHECK(enc.compressor(3).status().ok());
}

TEST_CASE("a prepare that throws leaves the encoder not prepared: every tap and control voltage is NaN") {
    const std::array<bool, 4> stock{true, true, true, true};
    const auto allNaN = [](lab::Encoder& enc) {
        const lab::EncoderTaps t = enc.processSample(0.01);
        CHECK(std::isnan(t.tp33));
        CHECK(std::isnan(t.pin8));
        CHECK(std::isnan(t.pin4));
        for (int band = 1; band <= 4; ++band) CHECK(std::isnan(enc.controlVolts(band)));
        CHECK(enc.status().first.failure == lab::SolveFailure::notPrepared);
    };
    SUBCASE("a rate with no tables") {
        lab::Encoder enc;
        enc.prepare(48000.0, stock, sharedTables(), lab::kReferenceSolverTolerances);
        CHECK(std::isfinite(enc.processSample(0.01).pin4));
        CHECK(std::isfinite(enc.controlVolts(1)));
        CHECK_THROWS_AS(enc.prepare(32000.0, stock, sharedTables(), lab::kReferenceSolverTolerances), std::invalid_argument);
        allNaN(enc);
    }
    SUBCASE("a band set with no line configuration") {
        lab::Encoder enc;
        enc.prepare(48000.0, stock, sharedTables(), lab::kReferenceSolverTolerances);
        CHECK(std::isfinite(enc.processSample(0.01).pin4));
        CHECK_THROWS_AS(enc.prepare(48000.0, {true, true, false, false}, sharedTables(), lab::kReferenceSolverTolerances),
                        std::invalid_argument);
        allNaN(enc);
    }
}

}  // TEST_SUITE

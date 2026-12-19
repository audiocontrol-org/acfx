// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-rates-test.cpp: the A-type encoder lab at every generated sample rate (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 1 and its amendment).
//
// Models, each expectation from the plan:
//   - the generated rates are exactly 44.1, 48, 64, 88.2, 96, 176.4, 192 and 320 kHz, in that
//     order, in the rate list, the filter tables and the summing tables (88.2 and 176.4 kHz: core
//     effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 2);
//   - the encoder prepares, status ok, at every rate with every band set the lab supports (the
//     generated line configurations: all 16 since the core effect plan's Task 2);
//   - at each new rate (44.1, 88.2, 96, 176.4, 192 kHz) a −30 dBV 1 kHz sine for 0.5 s through the stock encoder
//     gives finite taps and control voltages on every sample, with status ok;
//   - an unsupported rate (32 kHz) is refused by the encoder, the band compressor and the gain
//     stage, each naming the rate.
// Omits: the filters' accuracy against their analog responses, which the generator checks as it
//   writes the tables (scripts/cpp-reference-tables.ts, the amendment's decision 1); the real-time
//   engine (later tasks).
// Reference: tools/a-type-encoder-research/scripts/cpp-reference-tables.ts GENERATED_RATES_HZ.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/encoder.h"

#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;

constexpr double kPi = 3.14159265358979323846;
constexpr std::array<double, 8> kExpectedRatesHz{44100.0, 48000.0, 64000.0, 88200.0, 96000.0, 176400.0, 192000.0, 320000.0};
// The rates added after the first three (44.1, 96 and 192 kHz: real-time engine plan, Task 1;
// 88.2 and 176.4 kHz: core effect plan, Task 2, design decision 4).
constexpr std::array<double, 5> kNewRatesHz{44100.0, 88200.0, 96000.0, 176400.0, 192000.0};

const lab::LimiterTables& sharedTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

std::array<bool, 4> configuration(int c) {
    std::array<bool, 4> on{};
    for (int b = 0; b < 4; ++b) on[static_cast<std::size_t>(b)] = gen::kLineConfigurationBandsOn[c][b];
    return on;
}

std::string named(const std::array<bool, 4>& on) {
    std::string s;
    for (bool b : on) s += b ? "1" : "0";
    return s;
}

}  // namespace

TEST_SUITE("a-type-encoder rates") {

TEST_CASE("the generated rates are 44.1, 48, 64, 88.2, 96, 176.4, 192 and 320 kHz in every table") {
    REQUIRE(gen::kGeneratedRateCount == static_cast<int>(kExpectedRatesHz.size()));
    REQUIRE(gen::kSummingRateCount == static_cast<int>(kExpectedRatesHz.size()));
    for (std::size_t r = 0; r < kExpectedRatesHz.size(); ++r) {
        CHECK(gen::kGeneratedRatesHz[r] == kExpectedRatesHz[r]);
        CHECK(gen::kFilterTables[r].sampleRateHz == kExpectedRatesHz[r]);
        CHECK(gen::kSummingTables[r].sampleRateHz == kExpectedRatesHz[r]);
    }
}

TEST_CASE("the encoder prepares at every rate with every supported band set") {
    lab::Encoder enc;
    for (double rate : kExpectedRatesHz) {
        for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
            const std::array<bool, 4> on = configuration(c);
            CAPTURE(rate);
            CAPTURE(named(on));
            enc.prepare(rate, on, sharedTables(), eng::kReferenceSolverTolerances);
            CHECK(enc.status().ok());
        }
    }
}

TEST_CASE("at each new rate a -30 dBV 1 kHz sine runs 0.5 s through the stock encoder, finite and ok") {
    const double peak = std::sqrt(2.0) * std::pow(10.0, -30.0 / 20.0);
    for (double rate : kNewRatesHz) {
        CAPTURE(rate);
        lab::Encoder enc;
        enc.prepare(rate, {true, true, true, true}, sharedTables(), eng::kReferenceSolverTolerances);
        const long samples = static_cast<long>(0.5 * rate);
        long nonFinite = 0;
        for (long n = 0; n < samples; ++n) {
            const lab::EncoderTaps t = enc.processSample(peak * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(n) / rate));
            bool finite = std::isfinite(t.tp33) && std::isfinite(t.pin8) && std::isfinite(t.pin4);
            for (int band = 1; band <= 4; ++band) finite = finite && std::isfinite(enc.controlVolts(band));
            if (!finite) ++nonFinite;
        }
        CHECK(nonFinite == 0);
        CHECK(enc.status().ok());
    }
}

TEST_CASE("an unsupported rate (32 kHz) is refused by the encoder, the band compressor and the gain stage, naming it") {
    const auto namesRate = [](const std::invalid_argument& e) { return std::string(e.what()).find("32000") != std::string::npos; };
    lab::Encoder enc;
    try {
        enc.prepare(32000.0, {true, true, true, true}, sharedTables(), eng::kReferenceSolverTolerances);
        FAIL("the encoder accepted 32 kHz");
    } catch (const std::invalid_argument& e) {
        CHECK(namesRate(e));
    }
    lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> comp;
    try {
        comp.prepare(1, 32000.0, sharedTables(), eng::kReferenceSolverTolerances);
        FAIL("the band compressor accepted 32 kHz");
    } catch (const std::invalid_argument& e) {
        CHECK(namesRate(e));
    }
    lab::GainStage g;
    try {
        g.prepare(1, 32000.0, sharedTables());
        FAIL("the gain stage accepted 32 kHz");
    } catch (const std::invalid_argument& e) {
        CHECK(namesRate(e));
    }
}

}  // TEST_SUITE

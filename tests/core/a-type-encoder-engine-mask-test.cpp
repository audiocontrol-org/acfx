// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-engine-mask-test.cpp: the real-time engine's band-mask change with a line crossfade
// (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4's mask
// transition; design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §6:
// "the old and the new line networks both run for 20 ms, and their outputs are crossfaded", R6).
//
// Models, each expectation from the design:
//   - setBandMask(mask, N) to the current mask changes nothing, bit for bit;
//   - a change keeps every compressor running untouched (R6): the compressors' control voltages
//     equal, bit for bit, a run without the change; the encoder reports a band that is now off as
//     NaN, as for any off band;
//   - the line crossfade: from the change on, the new band set's line network runs from rest beside
//     the old one; on the j-th sample after the change (j = 1..N) the addition network's input is
//     old + (j/N)·(new − old), and from j = N on the new network's alone. Pin 8 equals that hand
//     computation (the generated line and addition networks, SummingStepper, driven with the
//     compressors' outputs) to 1e-12 of the run's peak; N = 0 switches at once, the new network
//     from rest;
//   - a change while a crossfade runs is refused (false, nothing changed); a negative N is refused;
//   - restoreRest() after a change is a freshly prepared engine with the new band set, bit for bit.
// Omits: the effect's latch (a-type-encoder-effect tests).

#include <doctest/doctest.h>

#include "primitives/a-type-encoder/summing-networks.h"
#include "support/a-type-encoder-engine-baseline.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace {

namespace base = acfx::test_support::a_type_encoder_engine_baseline;
namespace eng = acfx::a_type_encoder;
namespace gen = acfx::a_type_encoder::generated;

constexpr double kRate = 48000.0;
constexpr std::array<bool, 4> kStudioTrick{false, false, true, true};

int configurationOf(const std::array<bool, 4>& mask) {
    for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
        bool same = true;
        for (std::size_t b = 0; b < 4; ++b) same = same && gen::kLineConfigurationBandsOn[c][b] == mask[b];
        if (same) return c;
    }
    FAIL("no configuration");
    return -1;
}

const gen::RateSummingTables& summingAt(double rate) {
    for (const gen::RateSummingTables& r : gen::kSummingTables)
        if (r.sampleRateHz == rate) return r;
    FAIL("no summing tables at " << rate);
    return gen::kSummingTables[0];
}

eng::RealtimeEncoder prepared(const std::array<bool, 4>& mask, bool vector) {
    eng::RealtimeEncoder enc;
    enc.prepare(kRate, mask, base::liveLimiterTables(), base::liveStringTables(), eng::RealtimeNewtonOptions{},
                vector ? eng::RealtimeEnginePath::vector : eng::RealtimeEnginePath::scalar);
    return enc;
}

std::vector<bool> paths() {
    std::vector<bool> p{false};
    if (eng::vectorPathAvailable()) p.push_back(true);
    return p;
}

}  // namespace

TEST_SUITE("a-type-encoder engine mask") {

TEST_CASE("setBandMask to the current mask changes nothing, bit for bit") {
    const std::vector<double> x = base::renderInput(base::BaselineInput::c6Step, kRate);
    for (bool vector : paths()) {
        CAPTURE(vector);
        const base::EngineRun plain = base::runLive(kRate, kStudioTrick, vector, x);
        const base::EngineRun same =
            base::runLive(kRate, kStudioTrick, vector, x, [](eng::RealtimeEncoder& e) { REQUIRE(e.setBandMask(kStudioTrick, 960)); });
        CHECK(base::firstDifference(same, plain) == "");
    }
}

TEST_CASE("a mask change crossfades the line networks, the compressors run on untouched") {
    const std::vector<double> x = base::renderInput(base::BaselineInput::c3Ramp, kRate);
    const std::size_t at = x.size() / 2;
    for (bool vector : paths()) {
        for (int n : {0, 960}) {
            CAPTURE(vector);
            CAPTURE(n);
            eng::RealtimeEncoder changed = prepared(base::kStock, vector), kept = prepared(base::kStock, vector);
            const gen::RateSummingTables& tables = summingAt(kRate);
            const gen::SummingTable& oldTable = tables.line[configurationOf(base::kStock)];
            const gen::SummingTable& newTable = tables.line[configurationOf(kStudioTrick)];
            eng::SummingStepper oldLine, newLine, addition;
            oldLine.prepare(oldTable);
            newLine.prepare(newTable);
            addition.prepare(tables.addition);
            double worst = 0.0, peak = 0.0;
            bool controlsSame = true, offIsNan = true;
            for (std::size_t i = 0; i < x.size(); ++i) {
                if (i == at) {
                    REQUIRE(changed.setBandMask(kStudioTrick, n));
                    CHECK(changed.lineCrossfading() == (n > 0));
                    if (n > 0) CHECK_FALSE(changed.setBandMask(base::kStock, n));
                }
                const eng::EncoderTaps t = changed.processSample(x[i]);
                kept.processSample(x[i]);
                std::array<double, 4> ys{};
                for (int b = 1; b <= 4; ++b) {
                    ys[static_cast<std::size_t>(b - 1)] = kept.compressor(b).output();
                    controlsSame = controlsSame && base::sameBits(changed.bandControlVolts(b), kept.bandControlVolts(b));
                }
                double lineIn = 0.0;
                if (i < at) {
                    oldLine.step(ys.data());
                    lineIn = oldLine.voltage(oldTable.line);
                } else {
                    const std::size_t j = i - at + 1;
                    newLine.step(ys.data());
                    const double fresh = newLine.voltage(newTable.line);
                    if (j < static_cast<std::size_t>(n)) {
                        oldLine.step(ys.data());
                        const double old = oldLine.voltage(oldTable.line);
                        lineIn = old + (static_cast<double>(j) / n) * (fresh - old);
                    } else {
                        lineIn = fresh;
                    }
                    offIsNan = offIsNan && std::isnan(changed.controlVolts(1)) && std::isnan(changed.controlVolts(2)) &&
                               !std::isnan(changed.controlVolts(3));
                }
                addition.step(&lineIn);
                const double hand = addition.voltage(tables.addition.pin8);
                worst = std::fmax(worst, std::fabs(t.pin8 - hand));
                peak = std::fmax(peak, std::fabs(hand));
            }
            REQUIRE(changed.status().ok());
            CHECK_FALSE(changed.lineCrossfading());
            CHECK(controlsSame);
            CHECK(offIsNan);
            MESSAGE("mask change, crossfade " << n << " samples: worst |pin 8 - hand| " << worst << " V, peak " << peak << " V");
            CHECK(worst <= 1e-12 * peak);
        }
    }
}

TEST_CASE("setBandMask refuses a negative crossfade") {
    eng::RealtimeEncoder enc = prepared(base::kStock, false);
    CHECK_FALSE(enc.setBandMask(kStudioTrick, -1));
    CHECK(enc.bandsOn() == base::kStock);
}

TEST_CASE("restoreRest after a mask change is a freshly prepared engine with the new band set") {
    const std::vector<double> x = base::renderInput(base::BaselineInput::c3Ramp, kRate);
    for (bool vector : paths()) {
        CAPTURE(vector);
        eng::RealtimeEncoder enc = prepared(base::kStock, vector);
        for (std::size_t i = 0; i < 2000; ++i) enc.processSample(x[i]);
        REQUIRE(enc.setBandMask(kStudioTrick, 960));
        for (std::size_t i = 0; i < 100; ++i) enc.processSample(x[i]);
        enc.restoreRest();
        CHECK_FALSE(enc.lineCrossfading());
        const base::EngineRun restored = base::runLive(kRate, kStudioTrick, vector, x, [&](eng::RealtimeEncoder& fresh) { fresh = enc; });
        const base::EngineRun fresh = base::runLive(kRate, kStudioTrick, vector, x);
        CHECK(base::firstDifference(restored, fresh) == "");
    }
}

}  // TEST_SUITE

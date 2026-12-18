// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-engine-rest-test.cpp: the real-time engine's rest snapshot (plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 3; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md decision 3, §8).
//
// Models: restState() is the engine's state captured at the end of prepare (filters, compressors,
//   summing networks, status); restoreRest() copies it back, with no solve, and keeps the hooks'
//   settings (band gains, Amount, timing factor, links). Expectations, each from the plan:
//   - after a forced failure (a NaN at pin 10 after 50 ms of a −10 dBV 1 kHz sine) and a
//     restore, the status is ok, no compressor has solved a sample since (each one's sample count
//     is 0), and the output for the C3 ramp equals a freshly prepared engine's, bit for bit (taps
//     and control voltages), on both paths, at the reference positions and with every hook off
//     its reference position (set before the failure on the restored engine, after prepare on
//     the fresh one);
//   - restoreRest() of an engine that has not failed (mid-signal) gives the same;
//   - after a prepare that threw (review, 2026-12-17: the rest copy of an earlier prepare must not
//     bring the engine back), restoreRest() leaves it notPrepared and every tap quiet NaN; a
//     later successful prepare restores normally.
// Omits: the effect's block-level failure handling (Task 4 onwards).

#include <doctest/doctest.h>

#include "support/a-type-encoder-engine-baseline.h"

#include <cmath>
#include <functional>
#include <stdexcept>
#include <vector>

namespace {

namespace base = acfx::test_support::a_type_encoder_engine_baseline;
namespace lab = acfx::a_type_encoder;

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

void offReference(lab::RealtimeEncoder& e) {
    REQUIRE(e.setBandOutputGain(2, 0.5));
    REQUIRE(e.setAmount(0.7));
    REQUIRE(e.setTimingFactor(2.0));
    REQUIRE(e.setLinkedControlVolts(3, 4.0));
}
void atReference(lab::RealtimeEncoder&) {}

// The C3 ramp through an engine, recorded as base::EngineRun records it.
base::EngineRun ramp(lab::RealtimeEncoder& enc, const std::vector<double>& x) {
    base::EngineRun r;
    for (double v : x) {
        const lab::EncoderTaps t = enc.processSample(v);
        r.taps[0].push_back(t.tp33);
        r.taps[1].push_back(t.pin8);
        r.taps[2].push_back(t.pin4);
        for (int b = 1; b <= 4; ++b) r.controlVolts[static_cast<std::size_t>(b - 1)].push_back(enc.controlVolts(b));
    }
    r.failure = static_cast<int>(enc.status().first.failure);
    r.failingBand = enc.status().first.band;
    r.failingSample = enc.status().first.sampleIndex;
    return r;
}

lab::RealtimeEncoder prepared(bool vector) {
    lab::RealtimeEncoder enc;
    enc.prepare(kRate, base::kStock, base::liveLimiterTables(), base::liveStringTables(), lab::RealtimeNewtonOptions{},
                vector ? lab::RealtimeEnginePath::vector : lab::RealtimeEnginePath::scalar);
    return enc;
}

void runSine(lab::RealtimeEncoder& enc) {
    const double amplitude = std::sqrt(2.0) * std::pow(10.0, -10.0 / 20.0);
    for (int n = 0; n < static_cast<int>(0.05 * kRate); ++n) enc.processSample(amplitude * std::sin(2.0 * kPi * 1000.0 * n / kRate));
}

}  // namespace

TEST_SUITE("a-type-encoder engine rest") {

TEST_CASE("after a forced failure and restoreRest, the output equals a freshly prepared engine's, bit for bit") {
    std::vector<bool> paths{false};
    if (lab::vectorPathAvailable()) paths.push_back(true);
    const std::vector<double> x = base::renderInput(base::BaselineInput::c3Ramp, kRate);
    for (bool vector : paths) {
        for (bool hooksOff : {false, true}) {
            for (bool fail : {true, false}) {
                CAPTURE(vector);
                CAPTURE(hooksOff);
                CAPTURE(fail);
                const std::function<void(lab::RealtimeEncoder&)> hooks = hooksOff ? offReference : atReference;
                lab::RealtimeEncoder restored = prepared(vector);
                hooks(restored);
                runSine(restored);
                if (fail) {
                    restored.processSample(std::nan(""));
                    REQUIRE_FALSE(restored.status().ok());
                }
                restored.restoreRest();
                CHECK(restored.status().ok());
                for (int b = 1; b <= 4; ++b) CHECK(restored.compressor(b).stats().samples == 0);
                if (hooksOff) {
                    CHECK(restored.bandOutputGain(2) == 0.5);
                    CHECK(restored.amount() == 0.7);
                    CHECK(restored.timingFactor() == 2.0);
                    CHECK(restored.linkedControlVolts(3) == 4.0);
                }
                const base::EngineRun afterRestore = ramp(restored, x);
                lab::RealtimeEncoder fresh = prepared(vector);
                hooks(fresh);
                const base::EngineRun freshRun = ramp(fresh, x);
                REQUIRE(freshRun.failure == 0);
                CHECK(base::firstDifference(afterRestore, freshRun) == "");
            }
        }
    }
}

TEST_CASE("restState is the state at the end of prepare") {
    lab::RealtimeEncoder enc = prepared(false);
    runSine(enc);
    const lab::RealtimeEncoder::RestState& rest = enc.restState();
    CHECK(rest.status.ok());
    for (int b = 1; b <= 4; ++b) {
        CHECK(rest.compressors[static_cast<std::size_t>(b - 1)].stats().samples == 0);
        CHECK(enc.compressor(b).stats().samples > 0);
    }
}

TEST_CASE("restoreRest after a prepare that threw leaves the engine notPrepared") {
    lab::RealtimeEncoder enc = prepared(false);
    runSine(enc);
    lab::RealtimeNewtonOptions bad;
    bad.stepToleranceV = -1.0;
    CHECK_THROWS_AS(enc.prepare(96000.0, {false, false, true, true}, base::liveLimiterTables(), base::liveStringTables(), bad),
                    std::invalid_argument);
    CHECK(enc.status().first.failure == lab::SolveFailure::notPrepared);
    enc.restoreRest();
    CHECK(enc.status().first.failure == lab::SolveFailure::notPrepared);
    const lab::EncoderTaps t = enc.processSample(0.1);
    CHECK(std::isnan(t.tp33));
    CHECK(std::isnan(t.pin8));
    CHECK(std::isnan(t.pin4));
    enc.prepare(kRate, base::kStock, base::liveLimiterTables(), base::liveStringTables());
    runSine(enc);
    enc.restoreRest();
    CHECK(enc.status().ok());
}

}  // TEST_SUITE

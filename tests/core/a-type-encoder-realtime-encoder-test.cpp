// a-type-encoder-realtime-encoder-test.cpp: the real-time engine's whole encoder (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 5).
//
// Models, each expectation from the plan or derived here:
//   - block process() equals processSample() bit for bit, over blocks of 0, 1, 7, 64, 333 and the
//     rest of 2400 samples (any length), the taps and the four control voltages;
//   - every generated band set prepares at every rate (44.1, 48, 64, 96, 192, 320 kHz) and runs
//     a -30 dBV 1 kHz sine for 2400 samples, ok, every tap finite; 32 kHz and a band set with no
//     generated line configuration (1100) are refused, naming each; a prepare that throws leaves
//     the encoder notPrepared;
//   - decision 7 at the encoder: pin 10 at 1e6 V from sample 1 converges band 2's limiter drive
//     beyond its table at sample 1, recorded by value (judged on the converged drive, operator
//     2026-12-16; band 1's converged drive stays inside, measured 1.5 V; at 1e4 V the first
//     converged drive beyond is band 2's at sample 3, measured); then every tap and control voltage
//     is NaN; the cap (1 iteration) on a 0.3 V sine records notConverged for some band by value,
//     every output NaN after it;
//   - process() refuses spans of unequal length: NaN taps, false, state untouched;
//   - against the lab encoder on the fixture step (stock, 48 kHz, 36000 samples), decision 2's
//     bound: max|Δ| ≤ 8.7e-4 × peak|lab| on tp33, pin 8 and pin 4; each control voltage within the
//     voltage whose gain effect through the attenuator's slope is 0.01 dB, 0.01/max|d(20·log10
//     A)/dVc| over the lab run's control voltages (as plan A Task 13's control cap, at 0.01 dB;
//     no bound where the slope is 0 throughout). ε, the control ratio and each band's iteration
//     histogram are printed.
// Omits: each band's y (the encoder does not expose it; plan Task 6); the comparison and stress
//   sets at other rates (Task 6).
// Reference: core/primitives/a-type-encoder/realtime-encoder.h, encoder.h,
//   tests/core/a-type-encoder-encoder-test.cpp.

#include <doctest/doctest.h>

#include "labs/a-type-encoder/encoder.h"
#include "primitives/a-type-encoder/realtime-encoder.h"
#include "support/a-type-encoder-reference.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;
namespace gen = acfx::labs::a_type_encoder::generated;
namespace js = acfx::test_support::json;
namespace ref = acfx::test_support::a_type_encoder_reference;

constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 48000.0;
constexpr std::array<double, 6> kRatesHz{44100.0, 48000.0, 64000.0, 96000.0, 192000.0, 320000.0};
constexpr std::array<bool, 4> kStock{true, true, true, true};

const lab::LimiterTables& sharedLimiterTables() {
    static const lab::LimiterTables tables = [] {
        lab::LimiterTables t;
        t.build();
        return t;
    }();
    return tables;
}

const lab::StringTables& sharedStringTables() {
    static const lab::StringTables tables = [] {
        lab::StringTables t;
        t.build();
        return t;
    }();
    return tables;
}

bool bitEqual(double a, double b) {
    return std::memcmp(&a, &b, sizeof a) == 0;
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

void checkAllNaN(lab::RealtimeEncoder& enc, double pin10) {
    const lab::EncoderTaps t = enc.processSample(pin10);
    CHECK(std::isnan(t.tp33));
    CHECK(std::isnan(t.pin8));
    CHECK(std::isnan(t.pin4));
    for (int band = 1; band <= 4; ++band) CHECK(std::isnan(enc.controlVolts(band)));
}

std::string histogram(const lab::RealtimeLoopStats& s) {
    std::string out;
    for (std::size_t k = 0; k < s.iterationHistogram.size(); ++k) {
        if (s.iterationHistogram[k] != 0) out += " " + std::to_string(k) + ":" + std::to_string(s.iterationHistogram[k]);
    }
    return out;
}

}  // namespace

TEST_SUITE("a-type-encoder real-time encoder") {

TEST_CASE("block process equals processSample bit for bit, blocks of any length") {
    lab::RealtimeEncoder bySample, byBlock;
    bySample.prepare(kRate, kStock, sharedLimiterTables(), sharedStringTables());
    byBlock.prepare(kRate, kStock, sharedLimiterTables(), sharedStringTables());
    constexpr std::size_t kN = 2400;
    std::vector<double> pin10(kN), tp33(kN), pin8(kN), pin4(kN);
    for (std::size_t n = 0; n < kN; ++n) {
        pin10[n] = 0.3 * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(n) / kRate) * (n < kN / 2 ? 1.0 : 0.1);
    }
    std::size_t at = 0;
    for (std::size_t len : {std::size_t{0}, std::size_t{1}, std::size_t{7}, std::size_t{64}, std::size_t{333}, kN - 405}) {
        CHECK(byBlock.process(acfx::span<const double>(pin10.data() + at, len), acfx::span<double>(tp33.data() + at, len),
                              acfx::span<double>(pin8.data() + at, len), acfx::span<double>(pin4.data() + at, len)));
        at += len;
    }
    REQUIRE(at == kN);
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

TEST_CASE("every band set prepares and runs at every rate") {
    lab::RealtimeEncoder enc;
    const double peak = std::sqrt(2.0) * std::pow(10.0, -30.0 / 20.0);
    for (double rate : kRatesHz) {
        for (int c = 0; c < gen::kLineConfigurationCount; ++c) {
            const std::array<bool, 4> on = configuration(c);
            CAPTURE(rate);
            CAPTURE(named(on));
            enc.prepare(rate, on, sharedLimiterTables(), sharedStringTables());
            REQUIRE(enc.status().ok());
            bool finite = true;
            for (int n = 0; n < 2400; ++n) {
                const lab::EncoderTaps t = enc.processSample(peak * std::sin(2.0 * kPi * 1000.0 * n / rate));
                finite = finite && std::isfinite(t.tp33) && std::isfinite(t.pin8) && std::isfinite(t.pin4);
            }
            CHECK(enc.status().ok());
            CHECK(finite);
            for (int band = 1; band <= 4; ++band) CHECK(std::isfinite(enc.controlVolts(band)) == on[static_cast<std::size_t>(band - 1)]);
        }
    }
}

TEST_CASE("prepare refuses 32 kHz and a band set with no generated line configuration; a throw leaves it not prepared") {
    lab::RealtimeEncoder enc;
    enc.prepare(kRate, kStock, sharedLimiterTables(), sharedStringTables());
    CHECK(std::isfinite(enc.processSample(0.01).pin4));
    try {
        enc.prepare(32000.0, kStock, sharedLimiterTables(), sharedStringTables());
        FAIL("32 kHz did not throw");
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("32000") != std::string::npos);
    }
    CHECK(enc.status().first.failure == lab::SolveFailure::notPrepared);
    checkAllNaN(enc, 0.01);
    try {
        enc.prepare(kRate, {true, true, false, false}, sharedLimiterTables(), sharedStringTables());
        FAIL("bands 1100 did not throw");
    } catch (const std::invalid_argument& e) {
        CHECK(std::string(e.what()).find("1100") != std::string::npos);
    }
    const lab::StringTables unbuilt;
    CHECK_THROWS_AS(enc.prepare(kRate, kStock, sharedLimiterTables(), unbuilt), std::invalid_argument);
    CHECK(enc.status().first.failure == lab::SolveFailure::notPrepared);
    checkAllNaN(enc, 0.01);
    CHECK_THROWS_AS(enc.compressor(0), std::out_of_range);
    CHECK_THROWS_AS(enc.compressor(5), std::out_of_range);
    enc.prepare(kRate, {false, false, true, true}, sharedLimiterTables(), sharedStringTables());
    CHECK(enc.compressor(1).status().failure == lab::SolveFailure::notPrepared);
    CHECK(enc.compressor(3).status().ok());
}

TEST_CASE("decision 7 at the encoder: band 2's converged limiter drive beyond its table at 1e6 V, then every output is NaN") {
    lab::RealtimeEncoder enc;
    enc.prepare(kRate, kStock, sharedLimiterTables(), sharedStringTables());
    CHECK(std::isfinite(enc.processSample(0.0).pin4));
    const lab::EncoderTaps first = enc.processSample(1e6);
    const lab::SolveStatus& s = enc.status().first;
    CHECK(s.failure == lab::SolveFailure::limiterDriveBeyondTable);
    CHECK(s.band == 2);
    CHECK(s.sampleIndex == 1);
    CHECK(std::fabs(s.value) > sharedLimiterTables().band(2).drive.back());
    CHECK(std::isnan(first.tp33));
    CHECK(std::isnan(first.pin8));
    CHECK(std::isnan(first.pin4));
    checkAllNaN(enc, 1e6);
    checkAllNaN(enc, 0.0);
    CHECK(enc.status().first.sampleIndex == 1);
}

TEST_CASE("decision 7 at the encoder: the cap records notConverged by value, then every output is NaN") {
    lab::RealtimeNewtonOptions capped;
    capped.maxIterations = 1;
    capped.rescueMaxIterations = 1;  // the rescue (design §4b) capped too, so both fail
    lab::RealtimeEncoder enc;
    enc.prepare(kRate, kStock, sharedLimiterTables(), sharedStringTables(), capped);
    int failedAt = -1;
    for (int n = 0; n < 2400 && failedAt < 0; ++n) {
        const lab::EncoderTaps t = enc.processSample(0.3 * std::sin(2.0 * kPi * 1000.0 * n / kRate));
        if (!enc.status().ok()) {
            failedAt = n;
            CHECK(std::isnan(t.pin4));
        }
    }
    REQUIRE(failedAt >= 0);
    const lab::SolveStatus& s = enc.status().first;
    MESSAGE("cap 1: band " << s.band << " failed at sample " << s.sampleIndex);
    CHECK(s.failure == lab::SolveFailure::notConverged);
    CHECK((s.band >= 1 && s.band <= 4));
    CHECK(s.sampleIndex == failedAt);
    CHECK(s.newtonIterations == 1);
    checkAllNaN(enc, 0.0);
}

TEST_CASE("process() refuses spans of unequal length: NaN taps, false, state untouched") {
    lab::RealtimeEncoder enc, reference;
    enc.prepare(kRate, kStock, sharedLimiterTables(), sharedStringTables());
    reference.prepare(kRate, kStock, sharedLimiterTables(), sharedStringTables());
    std::vector<double> pin10(64, 0.05), tp33(64, 1.0), pin8(63, 1.0), pin4(64, 1.0);
    CHECK_FALSE(enc.process(acfx::span<const double>(pin10.data(), pin10.size()), acfx::span<double>(tp33.data(), tp33.size()),
                            acfx::span<double>(pin8.data(), pin8.size()), acfx::span<double>(pin4.data(), pin4.size())));
    for (double v : tp33) CHECK(std::isnan(v));
    for (double v : pin8) CHECK(std::isnan(v));
    for (double v : pin4) CHECK(std::isnan(v));
    CHECK(enc.status().ok());
    const lab::EncoderTaps a = enc.processSample(0.05), b = reference.processSample(0.05);
    CHECK(bitEqual(a.pin4, b.pin4));
    CHECK(bitEqual(a.pin8, b.pin8));
}

TEST_CASE("against the lab on the fixture step: decision 2's bound") {
    const js::Document doc = js::loadFile(ref::fixturePath());
    ref::checkStamps(doc);
    const js::Document& step = js::member(doc, "step", "fixture");
    REQUIRE(js::doubleMember(step, "sampleRateHz", "step") == kRate);
    const std::vector<double> pin10 = js::asDoubleArray(js::member(step, "pin10", "step"), "step.pin10");
    REQUIRE(pin10.size() == 36000);
    lab::Encoder labEnc;
    labEnc.prepare(kRate, kStock, sharedLimiterTables(), lab::kReferenceSolverTolerances);
    lab::RealtimeEncoder enc;
    enc.prepare(kRate, kStock, sharedLimiterTables(), sharedStringTables());
    std::array<double, 3> peak{}, worst{};
    std::array<double, 4> worstControl{};
    std::array<std::vector<double>, 4> labControl;
    for (double in : pin10) {
        const lab::EncoderTaps a = labEnc.processSample(in);
        const lab::EncoderTaps b = enc.processSample(in);
        const std::array<double, 3> va{a.tp33, a.pin8, a.pin4}, vb{b.tp33, b.pin8, b.pin4};
        for (std::size_t c = 0; c < 3; ++c) {
            peak[c] = std::max(peak[c], std::fabs(va[c]));
            worst[c] = std::max(worst[c], std::fabs(vb[c] - va[c]));
        }
        for (int band = 1; band <= 4; ++band) {
            const std::size_t i = static_cast<std::size_t>(band - 1);
            labControl[i].push_back(labEnc.controlVolts(band));
            worstControl[i] = std::max(worstControl[i], std::fabs(enc.controlVolts(band) - labEnc.controlVolts(band)));
        }
    }
    REQUIRE(labEnc.status().ok());
    REQUIRE(enc.status().ok());
    const std::array<const char*, 3> names{"tp33", "pin8", "pin4"};
    for (std::size_t c = 0; c < 3; ++c) {
        CAPTURE(names[c]);
        std::printf("step %s: eps %.3e (max|d| %.3e, peak %.3e)\n", names[c], worst[c] / peak[c], worst[c], peak[c]);
        CHECK(worst[c] <= 8.7e-4 * peak[c]);
    }
    for (int band = 1; band <= 4; ++band) {
        const std::size_t i = static_cast<std::size_t>(band - 1);
        lab::GainStage g;
        g.prepare(band, kRate, sharedLimiterTables());
        double slope = 0.0;
        for (double vc : labControl[i]) {
            const double d = 1e-6;
            slope = std::max(slope, std::fabs(20.0 * std::log10(g.attenuatorFactor(vc + d)) -
                                              20.0 * std::log10(g.attenuatorFactor(vc - d))) / (2.0 * d));
        }
        const double bound = slope > 0.0 ? 0.01 / slope : std::numeric_limits<double>::infinity();
        const lab::RealtimeLoopStats& s = enc.compressor(band).stats();
        std::printf("step ctl%d: max|d| %.3e V, bound %.3e V, ratio %.3e; iterations mean %.2f max %d, limited %lld, "
                    "out-of-table %ld; histogram%s\n",
                    band, worstControl[i], bound, worstControl[i] / bound,
                    static_cast<double>(s.totalIterations) / static_cast<double>(s.samples), s.maxIterations,
                    static_cast<long long>(s.limitedIterations), s.outOfTableEvaluations, histogram(s).c_str());
        CAPTURE(band);
        CHECK(worstControl[i] <= bound);
    }
}

}  // TEST_SUITE

// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-subnormal-test.cpp: the A-type encoder effect's float I/O and the engine's
// subnormal flush (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 4, operator amendment 2026-12-17; core/primitives/a-type-encoder/subnormal-flush.h).
//
// Models, each expectation from the operator's decision:
//   - the gate: after a loud burst (0.5 s of a 0.9 full-scale 200 Hz sine, every band on, so every
//     filter, make-up section and detector is driven) and 30 s of silence, no subnormal value in
//     any engine state (RealtimeEncoder::visitState: the filters, the make-up sections, the
//     detectors' unknowns and capacitor companions, the summing networks, y and the detector
//     samples), in the taps, or in the float output, checked at every 4096-sample block end, at
//     every rate the effect supports (7), on both paths. Before the flush, bands 3 and 4 reached
//     subnormals after about 11 s at 48 kHz and band 1 after about 25 s (the recorded finding);
//   - Level match's measurement (a-type-encoder-level-match.h: the dry and encoded K-weighting
//     filters and loudness sums, plan 2026-12-19-a-type-encoder-level-match, final review finding 1):
//     in the same silence run, no subnormal in the tracker's state; and the tracker alone, in stereo
//     at every rate, after a burst and 30 s of silence on both signals;
//   - the flush itself: a subnormal becomes a zero of its own sign; zero, −0, the smallest normal,
//     infinities and NaN pass unchanged (so the engine is bit for bit as before wherever no
//     subnormal arises; the baseline and the effect's bit-identity tests show it on their inputs).
// Omits: the flush's cost (the cost benchmark, reported with Task 7).

#include <doctest/doctest.h>

#include "core/a-type-encoder-effect-test-access.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "effects/a-type-encoder/a-type-encoder-level-match.h"
#include "primitives/a-type-encoder/subnormal-flush.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
namespace eng = acfx::a_type_encoder;
constexpr double kPi = 3.14159265358979323846;

bool subnormal(double v) { return std::fpclassify(v) == FP_SUBNORMAL; }

}  // namespace

TEST_SUITE("a-type-encoder effect subnormals") {

TEST_CASE("the flush: subnormals to a zero of their sign, everything else unchanged bit for bit") {
    const double dmin = std::numeric_limits<double>::min();
    const double tiny = std::numeric_limits<double>::denorm_min();
    for (double v : {tiny, -tiny, dmin / 2.0, -dmin / 3.0, std::nextafter(dmin, 0.0)}) {
        double x = v;
        eng::flushSubnormal(x);
        CHECK(x == 0.0);
        CHECK(std::signbit(x) == std::signbit(v));
    }
    for (double v : {0.0, -0.0, dmin, -dmin, 1e-300, 1.0, std::numeric_limits<double>::infinity(),
                     -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        double x = v;
        eng::flushSubnormal(x);
        CHECK(std::memcmp(&x, &v, sizeof x) == 0);
    }
}

TEST_CASE("the gate: no subnormal in any engine state, tap or output after a burst and 30 s of silence") {
    for (double rate : ATypeEncoderEffect::kSupportedRatesHz) {
        for (bool vector : {false, true}) {
            if (vector && !eng::vectorPathAvailable()) continue;
            CAPTURE(rate);
            CAPTURE(vector);
            ATypeEncoderEffect fx;
            fx.setEnginePath(vector ? ATypeEncoderEffect::EnginePath::vector : ATypeEncoderEffect::EnginePath::scalar);
            acfx::a_type_encoder_effect::PlainValues v = acfx::a_type_encoder_effect::defaultValues();
            for (std::size_t b = 0; b < 4; ++b) v[acfx::kATypeBand1 + b] = 1.0f;
            fx.setPlainValues(v);
            fx.prepare(acfx::ProcessContext{rate, 4096, 1});
            std::vector<float> x(4096);
            float* ch = x.data();
            const long burst = std::lround(0.5 * rate), total = burst + std::lround(30.0 * rate);
            std::size_t outputs = 0, states = 0, taps = 0, matchStates = 0, firstBlock = 0;
            for (long at = 0, blk = 0; at < total; at += 4096, ++blk) {
                for (long n = 0; n < 4096; ++n)
                    x[static_cast<std::size_t>(n)] =
                        at + n < burst ? static_cast<float>(0.9 * std::sin(2.0 * kPi * 200.0 * static_cast<double>(at + n) / rate)) : 0.0f;
                acfx::AudioBlock io(&ch, 1, 4096);
                fx.process(io);
                const std::size_t before = outputs + states + taps + matchStates;
                for (float s : x) outputs += std::fpclassify(s) == FP_SUBNORMAL ? 1 : 0;
                fx.engine(0).visitState([&](double s) { states += subnormal(s) ? 1 : 0; });
                const eng::EncoderTaps& t = fx.lastTaps(0);
                taps += (subnormal(t.tp33) ? 1 : 0) + (subnormal(t.pin8) ? 1 : 0) + (subnormal(t.pin4) ? 1 : 0);
                acfx::ATypeEncoderEffectTestAccess::levelMatch(fx).visitState([&](double s) { matchStates += subnormal(s) ? 1 : 0; });
                if (before == 0 && outputs + states + taps + matchStates != 0) firstBlock = static_cast<std::size_t>(blk);
            }
            CHECK_FALSE(fx.status().failed);
            CHECK_MESSAGE(outputs + states + taps + matchStates == 0,
                          "subnormal outputs " << outputs << ", state values " << states << ", taps " << taps
                                               << ", Level match state values " << matchStates << ", first at block " << firstBlock);
        }
    }
}

TEST_CASE("Level match's measurement: no subnormal in stereo after a burst and 30 s of silence, at every rate") {
    for (double rate : ATypeEncoderEffect::kSupportedRatesHz) {
        CAPTURE(rate);
        acfx::a_type_encoder_effect::LevelMatch lm;
        lm.prepare(rate, 2);
        const long burst = std::lround(0.5 * rate), total = burst + std::lround(30.0 * rate);
        std::size_t matchStates = 0, checks = 0;
        long firstAt = -1;
        for (long n = 0; n < total; ++n) {
            const double x = n < burst ? 0.9 * std::sin(2.0 * kPi * 200.0 * static_cast<double>(n) / rate) : 0.0;
            lm.measure(0, x, 0.5 * x);
            lm.measure(1, -x, 2.0 * x);
            lm.endSample(false);
            if (n % 4096 != 4095) continue;
            ++checks;
            const std::size_t before = matchStates;
            lm.visitState([&](double s) { matchStates += subnormal(s) ? 1 : 0; });
            if (before == 0 && matchStates != 0) firstAt = n;
        }
        CHECK(checks > 0);
        CHECK_MESSAGE(matchStates == 0, "subnormal state values " << matchStates << ", first at sample " << firstAt);
    }
}

}  // TEST_SUITE

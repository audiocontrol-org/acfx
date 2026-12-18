// a-type-encoder-stereo-pair-test.cpp: the stereo ceiling measurement's engine pair runs as the
// effect runs a stereo instance (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7, operator decision
// "re-measure both ways", 2026-12-17).
//
// Models: at reference positions with all four bands on (Original encoder), unlinked and linked,
//   on the scalar path at 48 kHz, the effect's stereo output equals float(pin4 / k) of the pair
//   (a-type-encoder-stereo-pair.h) fed x·k, bit for bit, sample by sample, on two different
//   inputs (the right channel 20 dB below the left, so the link acts), over blocks of 32.
// Omits: the timing itself (a-type-encoder-realtime-benchmark-support.h).

#include <doctest/doctest.h>

#include "core/a-type-encoder-stereo-pair.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "support/a-type-encoder-engine-baseline.h"

#include <cmath>
#include <cstring>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
namespace eng = acfx::a_type_encoder;
namespace fx = acfx::a_type_encoder_effect;
namespace base = acfx::test_support::a_type_encoder_engine_baseline;
namespace sp = acfx::test_support::a_type_encoder_stereo_pair;

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

bool sameBits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }

}  // namespace

TEST_SUITE("a-type-encoder stereo pair") {

TEST_CASE("the pair's output is the effect's, unlinked and linked") {
    for (bool linked : {false, true}) {
        CAPTURE(linked);
        ATypeEncoderEffect e;
        e.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
        fx::PlainValues v = fx::presetValues(fx::kPresets[0]);
        v[acfx::kATypeStereoLink] = linked ? 1.0f : 0.0f;
        e.setPlainValues(v);
        e.prepare(acfx::ProcessContext{kRate, 32, 2});
        sp::StereoPair pair;
        pair.prepare(kRate, {true, true, true, true}, base::liveLimiterTables(), base::liveStringTables(), eng::RealtimeNewtonOptions{},
                     eng::RealtimeEnginePath::scalar, linked);
        const double k = e.voltsPerUnit();
        const int n = 9600;
        std::vector<float> l(n), r(n);
        for (int i = 0; i < n; ++i) {
            const double env = i < n / 2 ? 0.05 : 0.9;
            l[static_cast<std::size_t>(i)] = static_cast<float>(env * std::sin(2.0 * kPi * 1000.0 * i / kRate));
            r[static_cast<std::size_t>(i)] = static_cast<float>(0.1 * env * std::sin(2.0 * kPi * 3000.0 * i / kRate));
        }
        const std::vector<float> inL = l, inR = r;
        for (int at = 0; at < n; at += 32) {
            float* chans[2] = {l.data() + at, r.data() + at};
            acfx::AudioBlock io(chans, 2, 32);
            e.process(io);
        }
        REQUIRE_FALSE(e.status().failed);
        int first = n;
        for (int i = 0; i < n; ++i) {
            eng::EncoderTaps t0{}, t1{};
            pair.step(static_cast<double>(inL[static_cast<std::size_t>(i)]) * k, static_cast<double>(inR[static_cast<std::size_t>(i)]) * k, t0, t1);
            const bool same = sameBits(l[static_cast<std::size_t>(i)], static_cast<float>(t0.pin4 / k)) &&
                              sameBits(r[static_cast<std::size_t>(i)], static_cast<float>(t1.pin4 / k));
            if (!same && first == n) first = i;
        }
        CHECK(pair.ok());
        CHECK_MESSAGE(first == n, "first difference at sample " << first);
    }
}

}  // TEST_SUITE

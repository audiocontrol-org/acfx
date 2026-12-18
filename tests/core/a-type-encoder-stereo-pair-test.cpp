// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-stereo-pair-test.cpp: the stereo ceiling measurement's engine pair runs as the
// effect runs a stereo instance (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7, operator decision
// "re-measure both ways", 2026-12-17).
//
// Models: at reference positions with all four bands on (Original encoder), unlinked and linked,
//   at 48 kHz, the effect's stereo output equals float(pin4 / k) of the pair
//   (a-type-encoder-stereo-pair.h) fed x·k, bit for bit, sample by sample, over blocks of 32, on
//   two materials: a different signal per channel (the right a 3 kHz sine 20 dB below the left's
//   1 kHz) and the linked measurement's differing-level material (the same sine, the right 10 dB
//   lower; operator decision M-g, 2026-12-18), so the link acts; on the scalar path, and on the
//   AVX2 path where the CPU has it (review M-e).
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

// The two channels' material: a different signal on each (the right a 3 kHz sine 20 dB below the
// left's 1 kHz), or the ceiling measurement's differing-level material (the same 1 kHz sine, the
// right 10 dB below the left; operator decision M-g, 2026-12-18).
enum class Material { different, sameSineTenDbLower };

// The first sample at which the effect's stereo output (Original encoder, the link as given, the
// path given, 48 kHz, blocks of 32) differs in its bits from float(pin4 / k) of the pair fed x·k;
// n when none does.
int firstDifference(ATypeEncoderEffect::EnginePath effectPath, eng::RealtimeEnginePath pairPath, bool linked, Material material, int n) {
    ATypeEncoderEffect e;
    e.setEnginePath(effectPath);
    fx::PlainValues v = fx::presetValues(fx::kPresets[0]);
    v[acfx::kATypeStereoLink] = linked ? 1.0f : 0.0f;
    e.setPlainValues(v);
    e.prepare(acfx::ProcessContext{kRate, 32, 2});
    sp::StereoPair pair;
    pair.prepare(kRate, {true, true, true, true}, base::liveLimiterTables(), base::liveStringTables(), eng::RealtimeNewtonOptions{}, pairPath,
                 linked);
    const double k = e.voltsPerUnit();
    const double tenDbLower = std::pow(10.0, -10.0 / 20.0);
    std::vector<float> l(static_cast<std::size_t>(n)), r(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const double env = i < n / 2 ? 0.05 : 0.9;
        const double left = env * std::sin(2.0 * kPi * 1000.0 * i / kRate);
        l[static_cast<std::size_t>(i)] = static_cast<float>(left);
        r[static_cast<std::size_t>(i)] = static_cast<float>(material == Material::different ? 0.1 * env * std::sin(2.0 * kPi * 3000.0 * i / kRate)
                                                                                              : tenDbLower * left);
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
    return first;
}

}  // namespace

TEST_SUITE("a-type-encoder stereo pair") {

TEST_CASE("the pair's output is the effect's, unlinked and linked, on both materials, scalar") {
    const int n = 9600;
    for (Material material : {Material::different, Material::sameSineTenDbLower}) {
        for (bool linked : {false, true}) {
            CAPTURE(static_cast<int>(material));
            CAPTURE(linked);
            const int first = firstDifference(ATypeEncoderEffect::EnginePath::scalar, eng::RealtimeEnginePath::scalar, linked, material, n);
            CHECK_MESSAGE(first == n, "first difference at sample " << first);
        }
    }
}

TEST_CASE("the pair's output is the effect's on the AVX2 path, where the CPU has it (M-e)") {
    if (!eng::vectorPathAvailable()) {
        MESSAGE("no AVX2 and FMA on this CPU: the vector path is not compared here");
        return;
    }
    const int n = 9600;
    for (Material material : {Material::different, Material::sameSineTenDbLower}) {
        for (bool linked : {false, true}) {
            CAPTURE(static_cast<int>(material));
            CAPTURE(linked);
            const int first = firstDifference(ATypeEncoderEffect::EnginePath::vector, eng::RealtimeEnginePath::vector, linked, material, n);
            CHECK_MESSAGE(first == n, "first difference at sample " << first);
        }
    }
}

}  // TEST_SUITE

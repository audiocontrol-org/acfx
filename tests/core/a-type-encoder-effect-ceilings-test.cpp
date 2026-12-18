// a-type-encoder-effect-ceilings-test.cpp: the real-time warning's state from the pinned ceilings
// (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7;
// design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5, R4).
//
// Models, each expectation from the design §5 table (the status at the defaults, FS = +7.54 dBV):
//   | 44.1 kHz | AVX2 and scalar | within |
//   | 48 kHz | AVX2 and scalar | within |
//   | 96 kHz | AVX2 within, scalar warning |
//   | 192 kHz | any path | warning |
//   read from the pinned table (core/primitives/a-type-encoder/a-type-encoder-ceilings.h) for the
//   shipping baseline build, x86_64; the margin rule (R4): warning exactly when FS > C − 6 dB; a
//   ceiling at or below the search's floor always warns; an unpinned build, rate or path reads
//   "unmeasured", never a pass. Every rate the effect supports is pinned on both paths, mono and
//   stereo, for x86_64 and x86_64_v3. The lookup is by channel count (operator amendment to R5,
//   2026-12-17): a stereo row is no higher than its mono row, and the effect reads the stereo row
//   when two channels run; at 48 kHz on the scalar path a stereo instance at the defaults is
//   a warning (its stereo row is at or below the floor, design §5).
// Omits: the measurement itself (a-type-encoder-effect-benchmark-test.cpp, in the shipping-flag
//   targets).

#include <doctest/doctest.h>

#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include <cmath>
#include <cstdio>

namespace {

using acfx::ATypeEncoderEffect;
namespace fx = acfx::a_type_encoder_effect;
namespace eng = acfx::a_type_encoder;

fx::RealtimeWarning atDefaults(double rate, bool vector, int channels = 1) {
    return fx::realtimeWarningFor(fx::fullScaleDbv(-18.0, 0.0), eng::realtimeCeilingDbv("x86_64", rate, vector, channels));
}

}  // namespace

TEST_SUITE("a-type-encoder effect ceilings") {

TEST_CASE("the margin rule: warning exactly when FS exceeds the ceiling less 6 dB") {
    CHECK(fx::realtimeWarningFor(10.0, 16.0) == fx::RealtimeWarning::within);
    CHECK(fx::realtimeWarningFor(std::nextafter(10.0, 11.0), 16.0) == fx::RealtimeWarning::warning);
    CHECK(fx::realtimeWarningFor(-100.0, eng::kAtOrBelowFloor) == fx::RealtimeWarning::warning);
    CHECK(fx::realtimeWarningFor(7.54, std::nan("")) == fx::RealtimeWarning::unmeasured);
    CHECK(std::isnan(eng::realtimeCeilingDbv("no such build", 48000.0, false, 1)));
    CHECK(std::isnan(eng::realtimeCeilingDbv(nullptr, 48000.0, false, 1)));
    CHECK(std::isnan(eng::realtimeCeilingDbv("x86_64", 48000.0, false, 3)));
}

TEST_CASE("every supported rate is pinned on both paths, mono and stereo, for both builds") {
    for (const char* build : {"x86_64", "x86_64_v3"}) {
        for (double rate : ATypeEncoderEffect::kSupportedRatesHz) {
            for (bool vector : {false, true}) {
                const double mono = eng::realtimeCeilingDbv(build, rate, vector, 1), stereo = eng::realtimeCeilingDbv(build, rate, vector, 2);
                CAPTURE(build);
                CAPTURE(rate);
                CAPTURE(vector);
                CHECK_FALSE(std::isnan(mono));
                CHECK_FALSE(std::isnan(stereo));
                std::printf("%s %s %.1f kHz: mono %+.1f dBV, stereo %+.1f dBV\n", build, vector ? "AVX2" : "scalar", rate / 1000.0, mono, stereo);
            }
        }
    }
}

TEST_CASE("the lookup is by channel count, and the effect reads the stereo row when two channels run") {
    for (double rate : ATypeEncoderEffect::kSupportedRatesHz) {
        for (bool vector : {false, true}) {
            CAPTURE(rate);
            CAPTURE(vector);
            CHECK(eng::realtimeCeilingDbv("x86_64", rate, vector, 2) <= eng::realtimeCeilingDbv("x86_64", rate, vector, 1));
        }
    }
    // The x86_64 rows read through the effect (the build injected, so no timing and no build flag
    // is involved): at 48 kHz on the scalar path the mono row is within at the defaults and the
    // stereo row warns, so the status shows which row the effect read.
    REQUIRE(atDefaults(48000.0, false, 1) == fx::RealtimeWarning::within);
    REQUIRE(atDefaults(48000.0, false, 2) == fx::RealtimeWarning::warning);
    for (int channels : {1, 2}) {
        CAPTURE(channels);
        ATypeEncoderEffect effect;
        effect.setCeilingBuild("x86_64");
        effect.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
        effect.prepare(acfx::ProcessContext{48000.0, 512, channels});
        CHECK(effect.status().ceilingDbv == eng::realtimeCeilingDbv("x86_64", 48000.0, false, channels));
        CHECK(effect.status().realtime == (channels == 1 ? fx::RealtimeWarning::within : fx::RealtimeWarning::warning));
    }
}

TEST_CASE("a scalar stereo instance at 48 kHz at the defaults, from the pinned table") {
    CHECK(atDefaults(48000.0, false, 2) == fx::RealtimeWarning::warning);
}

TEST_CASE("the design's 5 table: the status at the defaults per rate and path") {
    CHECK(atDefaults(44100.0, true) == fx::RealtimeWarning::within);
    CHECK(atDefaults(44100.0, false) == fx::RealtimeWarning::within);
    CHECK(atDefaults(48000.0, true) == fx::RealtimeWarning::within);
    CHECK(atDefaults(48000.0, false) == fx::RealtimeWarning::within);
    CHECK(atDefaults(96000.0, true) == fx::RealtimeWarning::within);
    CHECK(atDefaults(96000.0, false) == fx::RealtimeWarning::warning);
    CHECK(atDefaults(192000.0, true) == fx::RealtimeWarning::warning);
    CHECK(atDefaults(192000.0, false) == fx::RealtimeWarning::warning);
}

}  // TEST_SUITE

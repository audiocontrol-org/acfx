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
//   "unmeasured", never a pass. Every rate the effect supports is pinned on both paths for x86_64.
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

fx::RealtimeWarning atDefaults(double rate, bool vector) {
    return fx::realtimeWarningFor(fx::fullScaleDbv(-18.0, 0.0), eng::realtimeCeilingDbv("x86_64", rate, vector));
}

}  // namespace

TEST_SUITE("a-type-encoder effect ceilings") {

TEST_CASE("the margin rule: warning exactly when FS exceeds the ceiling less 6 dB") {
    CHECK(fx::realtimeWarningFor(10.0, 16.0) == fx::RealtimeWarning::within);
    CHECK(fx::realtimeWarningFor(std::nextafter(10.0, 11.0), 16.0) == fx::RealtimeWarning::warning);
    CHECK(fx::realtimeWarningFor(-100.0, eng::kAtOrBelowFloor) == fx::RealtimeWarning::warning);
    CHECK(fx::realtimeWarningFor(7.54, std::nan("")) == fx::RealtimeWarning::unmeasured);
    CHECK(std::isnan(eng::realtimeCeilingDbv("no such build", 48000.0, false)));
    CHECK(std::isnan(eng::realtimeCeilingDbv(nullptr, 48000.0, false)));
}

TEST_CASE("every supported rate is pinned on both paths for the x86_64 build") {
    for (double rate : ATypeEncoderEffect::kSupportedRatesHz) {
        for (bool vector : {false, true}) {
            const double c = eng::realtimeCeilingDbv("x86_64", rate, vector);
            CAPTURE(rate);
            CAPTURE(vector);
            CHECK_FALSE(std::isnan(c));
            std::printf("x86_64 %s %.1f kHz: ceiling %+.1f dBV, at the defaults %s\n", vector ? "AVX2" : "scalar", rate / 1000.0, c,
                        atDefaults(rate, vector) == fx::RealtimeWarning::within ? "within" : "warning");
        }
    }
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

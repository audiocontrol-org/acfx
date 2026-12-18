// a-type-encoder-effect-ceilings-test.cpp: the real-time warning's state from the pinned ceilings
// (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 7;
// design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5, R4, R5).
//
// Models:
//   - the design §5 table's statuses at the defaults (FS = +7.54 dBV), one channel, read from the
//     pinned rows (core/primitives/a-type-encoder/a-type-encoder-ceilings.h) of the shipping
//     baseline build, x86_64:
//       | 44.1 kHz | AVX2 within | scalar within  |
//       | 48 kHz   | AVX2 within | scalar within  |
//       | 96 kHz   | AVX2 within | scalar warning |
//       | 192 kHz  | AVX2 warning | scalar warning |
//   - the margin rule (R4): warning exactly when FS > C − 6 dB; a ceiling at or below the search's
//     floor always warns; an unpinned build, rate, path, channel count or link reads "unmeasured",
//     never a pass;
//   - every rate the effect supports is pinned on both paths for both builds: mono, and stereo
//     unlinked and linked (operator amendments to R5, 2026-12-17); a stereo row is no higher than
//     its mono row (M4);
//   - the build identity (operator decision "detect and use", 2026-12-17): this test target
//     compiles baseline x86-64, so its identity is "x86_64" there, and the effect at its defaults
//     reads that build's rows; elsewhere no identity and "unmeasured";
//   - the effect reads the row for its channel count and its Stereo link setting, resolved at
//     prepare (through a test-only access that names the build, since a production caller cannot
//     pick one);
//   - a scalar stereo instance at 48 kHz at the defaults: a warning (design §5).
// Omits: the measurement itself (a-type-encoder-effect-benchmark-test.cpp, in the shipping-flag
//   targets); whether linked rows lie below unlinked ones (reported, not asserted: M4).

#include <doctest/doctest.h>

#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace acfx {

// The test-only seam (a friend of the effect): the build whose rows the effect reads.
struct ATypeEncoderEffectTestAccess {
    static void setCeilingBuild(ATypeEncoderEffect& e, const char* build) noexcept { e.ceilingBuild_ = build; }
};

}  // namespace acfx

namespace {

using acfx::ATypeEncoderEffect;
using acfx::ATypeEncoderEffectTestAccess;
namespace fx = acfx::a_type_encoder_effect;
namespace eng = acfx::a_type_encoder;

constexpr double kFsAtDefaults = -10.457574905606752 + 18.0;

fx::RealtimeWarning atDefaults(double rate, bool vector, int channels = 1, bool linked = false) {
    return fx::realtimeWarningFor(fx::fullScaleDbv(-18.0, 0.0), eng::realtimeCeilingDbv("x86_64", rate, vector, channels, linked));
}

// An x86_64 effect at the defaults (Stereo link as given), on the path given, prepared at the rate.
ATypeEncoderEffect& preparedX86_64(ATypeEncoderEffect& e, double rate, int channels, bool linked, bool vector = false) {
    ATypeEncoderEffectTestAccess::setCeilingBuild(e, "x86_64");
    e.setEnginePath(vector ? ATypeEncoderEffect::EnginePath::vector : ATypeEncoderEffect::EnginePath::scalar);
    if (linked) e.setParameter(acfx::ParamId{acfx::kATypeStereoLink}, 1.0f);
    e.prepare(acfx::ProcessContext{rate, 512, channels});
    return e;
}

}  // namespace

TEST_SUITE("a-type-encoder effect ceilings") {

TEST_CASE("the margin rule: warning exactly when FS exceeds the ceiling less 6 dB") {
    CHECK(fx::realtimeWarningFor(10.0, 16.0) == fx::RealtimeWarning::within);
    CHECK(fx::realtimeWarningFor(std::nextafter(10.0, 11.0), 16.0) == fx::RealtimeWarning::warning);
    CHECK(fx::realtimeWarningFor(-100.0, eng::kAtOrBelowFloor) == fx::RealtimeWarning::warning);
    CHECK(fx::realtimeWarningFor(7.54, std::nan("")) == fx::RealtimeWarning::unmeasured);
    CHECK(std::isnan(eng::realtimeCeilingDbv("no such build", 48000.0, false, 1, false)));
    CHECK(std::isnan(eng::realtimeCeilingDbv(nullptr, 48000.0, false, 1, false)));
    CHECK(std::isnan(eng::realtimeCeilingDbv("x86_64", 48000.0, false, 3, false)));
    CHECK(std::isnan(eng::realtimeCeilingDbv("x86_64", 48000.0, false, 1, true)));  // mono has no linked row
    CHECK(std::fabs(fx::fullScaleDbv(-18.0, 0.0) - kFsAtDefaults) < 1e-9);
}

TEST_CASE("every supported rate is pinned on both paths for both builds: mono, stereo unlinked and linked") {
    for (const char* build : {"x86_64", "x86_64_v3"}) {
        for (double rate : ATypeEncoderEffect::kSupportedRatesHz) {
            for (bool vector : {false, true}) {
                const double mono = eng::realtimeCeilingDbv(build, rate, vector, 1, false);
                const double unlinked = eng::realtimeCeilingDbv(build, rate, vector, 2, false);
                const double linked = eng::realtimeCeilingDbv(build, rate, vector, 2, true);
                CAPTURE(build);
                CAPTURE(rate);
                CAPTURE(vector);
                CHECK_FALSE(std::isnan(mono));
                CHECK_FALSE(std::isnan(unlinked));
                CHECK_FALSE(std::isnan(linked));
                CHECK(unlinked <= mono);
                CHECK(linked <= mono);
                std::printf("%s %s %.1f kHz: mono %+.0f, stereo %+.0f, linked %+.0f dBV%s\n", build, vector ? "AVX2" : "scalar", rate / 1000.0,
                            mono, unlinked, linked, linked > unlinked ? " (linked above unlinked)" : "");
            }
        }
    }
}

TEST_CASE("the build identity: baseline x86-64 here is x86_64, and the effect reads its rows") {
#if defined(__x86_64__) && !defined(__AVX2__) && defined(__linux__)
    REQUIRE(eng::thisBuild() != nullptr);
    CHECK(std::strcmp(eng::thisBuild(), "x86_64") == 0);
    ATypeEncoderEffect e;
    e.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    e.prepare(acfx::ProcessContext{48000.0, 512, 1});
    CHECK(e.status().ceilingDbv == eng::realtimeCeilingDbv("x86_64", 48000.0, false, 1, false));
    CHECK(e.status().realtime == fx::RealtimeWarning::within);
#else
    CHECK(eng::thisBuild() == nullptr);
#endif
    ATypeEncoderEffect unmeasured;
    ATypeEncoderEffectTestAccess::setCeilingBuild(unmeasured, nullptr);
    unmeasured.prepare(acfx::ProcessContext{48000.0, 512, 1});
    CHECK(unmeasured.status().realtime == fx::RealtimeWarning::unmeasured);
    CHECK(std::isnan(unmeasured.status().ceilingDbv));
}

TEST_CASE("the effect reads the row for its channel count") {
    // 48 kHz scalar: mono within, stereo a warning at the defaults (checked here, so the status
    // shows which row was read).
    REQUIRE(atDefaults(48000.0, false, 1) == fx::RealtimeWarning::within);
    REQUIRE(atDefaults(48000.0, false, 2) == fx::RealtimeWarning::warning);
    for (int channels : {1, 2}) {
        CAPTURE(channels);
        ATypeEncoderEffect e;
        preparedX86_64(e, 48000.0, channels, false);
        CHECK(e.status().ceilingDbv == eng::realtimeCeilingDbv("x86_64", 48000.0, false, channels, false));
        CHECK(e.status().realtime == (channels == 1 ? fx::RealtimeWarning::within : fx::RealtimeWarning::warning));
    }
}

TEST_CASE("the effect reads the row for its Stereo link setting, and mono ignores the link") {
    // A rate and path whose unlinked and linked stereo rows differ (the vector path only where this
    // machine runs it), so the status shows which row was read.
    double rate = 0.0;
    bool vector = false;
    for (bool v : {false, true}) {
        if (v && !eng::vectorPathAvailable()) continue;
        for (double r : ATypeEncoderEffect::kSupportedRatesHz) {
            if (rate == 0.0 && eng::realtimeCeilingDbv("x86_64", r, v, 2, false) != eng::realtimeCeilingDbv("x86_64", r, v, 2, true)) {
                rate = r;
                vector = v;
            }
        }
    }
    REQUIRE_MESSAGE(rate != 0.0, "no x86_64 rate and path (that this machine runs) whose unlinked and linked stereo rows differ");
    CAPTURE(rate);
    CAPTURE(vector);
    for (bool linked : {false, true}) {
        CAPTURE(linked);
        ATypeEncoderEffect stereo, mono;
        preparedX86_64(stereo, rate, 2, linked, vector);
        preparedX86_64(mono, rate, 1, linked, vector);
        CHECK(stereo.status().ceilingDbv == eng::realtimeCeilingDbv("x86_64", rate, vector, 2, linked));
        CHECK(mono.status().ceilingDbv == eng::realtimeCeilingDbv("x86_64", rate, vector, 1, false));
    }
    // The link setting latched after prepare moves the status at the next block.
    ATypeEncoderEffect e;
    preparedX86_64(e, rate, 2, false, vector);
    e.setParameter(acfx::ParamId{acfx::kATypeStereoLink}, 1.0f);
    std::vector<float> l(64, 0.0f), r(64, 0.0f);
    float* chans[2] = {l.data(), r.data()};
    acfx::AudioBlock io(chans, 2, 64);
    e.process(io);
    CHECK(e.status().ceilingDbv == eng::realtimeCeilingDbv("x86_64", rate, vector, 2, true));
}

TEST_CASE("a scalar stereo instance at 48 kHz at the defaults, from the pinned table") {
    CHECK(atDefaults(48000.0, false, 2) == fx::RealtimeWarning::warning);
    CHECK(atDefaults(48000.0, false, 2, true) == fx::RealtimeWarning::warning);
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

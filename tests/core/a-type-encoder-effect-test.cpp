// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-test.cpp: the A-type encoder effect's parameters, mapping, latch, ramps and
// status (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4;
// design docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4-§6).
//
// Models, each expectation from the design:
//   - the parameter table is §4.1's, row for row (names, units, ranges, defaults, kinds, the
//     timing's log skew), and satisfies acfx::Effect;
//   - the mapping (§5): a −18 dBFS RMS 850 Hz sine at the defaults is 300 mV RMS at pin 10, within
//     1e-9 relative (plan Task 4); FS at the defaults is −10.46 − (−18) + 0 = +7.54 dBV (to the
//     design's two decimals);
//   - the latch (§6): a value written by setParameter changes nothing until the next process
//     call, which latches the whole committed set; a host's normalized default lands exactly on
//     the reference position;
//   - the ramps (§6): an Output gain change from 0 to −6 dB ramps linearly over 20 ms
//     (960 samples at 48 kHz): sample j of the block after the change is the unchanged output times
//     1 + (j/960)·(10^(−6/20) − 1) (j = 1..960), then times 10^(−6/20), to float rounding (1e-6
//     relative of the block's peak); the engine is untouched (its control voltages bit for bit);
//   - prepare refuses an unsupported rate (32 and 320 kHz) and more than 2 channels, naming what is
//     supported;
//   - status: at the defaults (the studio trick, Estimated) reference is false; with all four bands
//     on it is false while the mask crossfades and true after; the real-time warning reads this
//     build's pinned row (its identity detected by CMake: x86_64 on a baseline x86-64 Linux build),
//     and "unmeasured" (never a pass) where the build has no identity.
//   - review fixes (2026-12-17): snapping (a value within 1e-5 of its range of its reference
//     position is that position, 0.5e-5 snaps, 2e-5 does not); the warning's margin at its boundary
//     (FS = C − 6 dB is within, the next double above warns, a NaN ceiling is unmeasured); every
//     value sanitized (NaN → the default, out of range → clamped), so the configuration is what the
//     engine runs (its Amount and timing read back equal) and no NaN comes out; a ramp in flight
//     stays linear while another parameter is written every block; in mono the Stereo link
//     setting does not affect the reference indicator; a block whose channel count differs from
//     the prepared one is silent and flagged, and the next matching block runs; a value written
//     before prepare is the prepared configuration, one written after it latches at the first block.
// Omits: stereo, link and failure (a-type-encoder-effect-channels-test.cpp); presets (Task 5).

#include <doctest/doctest.h>

#include "dsp/effect.h"
#include "core/a-type-encoder-effect-test-access.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include <array>
#include <limits>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
namespace fx = acfx::a_type_encoder_effect;

static_assert(acfx::Effect<ATypeEncoderEffect>);

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

std::vector<float> sine(double dbfs, double hz, int samples) {
    std::vector<float> x(static_cast<std::size_t>(samples));
    const double a = std::pow(10.0, dbfs / 20.0);
    for (int n = 0; n < samples; ++n) x[static_cast<std::size_t>(n)] = static_cast<float>(a * std::sin(2.0 * kPi * hz * n / kRate));
    return x;
}

void prepareMono(ATypeEncoderEffect& fx, int block = 4096) {
    fx.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    fx.prepare(acfx::ProcessContext{kRate, block, 1});
}

void run(ATypeEncoderEffect& fx, std::vector<float>& x) {
    float* ch = x.data();
    acfx::AudioBlock io(&ch, 1, static_cast<int>(x.size()));
    fx.process(io);
}

void setPlain(ATypeEncoderEffect& fx, acfx::ATypeEncoderParam p, float plain) {
    fx.setParameter(acfx::ParamId{p}, acfx::normalize(acfx::kATypeEncoderParams[p], plain));
}

}  // namespace

TEST_SUITE("a-type-encoder effect") {

TEST_CASE("the parameter table is the design's 4.1 table") {
    struct Row {
        const char* name;
        acfx::ParamUnit unit;
        float min, max, def;
        acfx::ParamKind kind;
    };
    using U = acfx::ParamUnit;
    using K = acfx::ParamKind;
    const std::array<Row, 16> rows{{{"Input", U::decibels, -24, 24, 0, K::continuous},
                                    {"Output", U::decibels, -24, 24, 0, K::continuous},
                                    {"Reference", U::decibels, -30, -10, -18, K::continuous},
                                    {"Band 1", U::none, 0, 1, 0, K::discrete},
                                    {"Band 2", U::none, 0, 1, 0, K::discrete},
                                    {"Band 3", U::none, 0, 1, 1, K::discrete},
                                    {"Band 4", U::none, 0, 1, 1, K::discrete},
                                    {"Amount", U::percent, 0, 100, 100, K::continuous},
                                    {"Stereo link", U::none, 0, 1, 0, K::discrete},
                                    {"Bypass", U::none, 0, 1, 0, K::discrete},
                                    {"Band 1 correction gain", U::decibels, -12, 6, 0, K::continuous},
                                    {"Band 2 correction gain", U::decibels, -12, 6, 0, K::continuous},
                                    {"Band 3 correction gain", U::decibels, -12, 6, 0, K::continuous},
                                    {"Band 4 correction gain", U::decibels, -12, 6, 0, K::continuous},
                                    {"Detector timing", U::ratio, 0.25f, 4, 1, K::continuous},
                                    // Level match plan (2026-12-19-a-type-encoder-level-match): appended.
                                    {"Level match", U::none, 0, 1, 1, K::discrete}}};
    const auto params = ATypeEncoderEffect::parameters();
    REQUIRE(params.size() == rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        CAPTURE(rows[i].name);
        CHECK(params[i].name == rows[i].name);
        CHECK(params[i].unit == rows[i].unit);
        CHECK(params[i].min == rows[i].min);
        CHECK(params[i].max == rows[i].max);
        CHECK(params[i].defaultValue == rows[i].def);
        CHECK(params[i].kind == rows[i].kind);
        CHECK(params[i].skew == (i == acfx::kATypeTiming ? acfx::ParamSkew::logarithmic : acfx::ParamSkew::linear));
    }
    CHECK(params[acfx::kATypeStereoLink].choices[0] == "independent");
    CHECK(params[acfx::kATypeStereoLink].choices[1] == "linked");
}

TEST_CASE("a -18 dBFS RMS 850 Hz sine at the defaults is 300 mV RMS at pin 10, FS is +7.54 dBV") {
    ATypeEncoderEffect fx;
    prepareMono(fx);
    // 960 samples are exactly 17 periods of 850 Hz at 48 kHz.
    const double a = std::pow(10.0, -18.0 / 20.0), k = fx.voltsPerUnit();
    double sum = 0.0;
    for (int n = 0; n < 960; ++n) {
        const double pin10 = k * a * std::sin(2.0 * kPi * 850.0 * n / kRate);
        sum += pin10 * pin10;
    }
    const double rms = std::sqrt(sum / 960.0);
    MESSAGE("pin 10 RMS " << rms << " V");
    CHECK(std::fabs(rms - 0.300) <= 1e-9 * 0.300);
    CHECK(std::fabs(fx.status().fullScaleDbv - 7.54) < 0.005);
    CHECK(fx.status().fullScaleDbv == doctest::Approx(20.0 * std::log10(0.3) + 18.0).epsilon(1e-14));
}

TEST_CASE("a parameter changes nothing until the next process call latches it, normalized defaults are exact") {
    ATypeEncoderEffect fx;
    prepareMono(fx);
    for (std::size_t p = 0; p < acfx::kATypeParamCount; ++p) {
        const acfx::ParameterDescriptor& d = acfx::kATypeEncoderParams[p];
        fx.setParameter(d.id, acfx::normalize(d, d.defaultValue));
    }
    setPlain(fx, acfx::kATypeAmount, 50.0f);
    CHECK(fx.configuration().amount == 1.0);
    std::vector<float> x(64, 0.0f);
    run(fx, x);
    CHECK(fx.configuration().amount == 0.5);
    CHECK(fx.configuration().referenceDbfs == -18.0);
    CHECK(fx.configuration().timing == 1.0);
    CHECK(fx.configuration().inputGain == 1.0);
    CHECK(std::isfinite(fx.configuration().outputGain));  // a normalized NaN: whatever denormalize makes of it, in range
}

TEST_CASE("an Output gain change ramps linearly over 20 ms, the engine is untouched") {
    ATypeEncoderEffect plain, ramped;
    prepareMono(plain);
    prepareMono(ramped);
    std::vector<float> a = sine(-20.0, 1000.0, 2048), b = a;
    run(plain, a);
    run(ramped, b);
    setPlain(ramped, acfx::kATypeOutput, -6.0f);
    std::vector<float> c = sine(-20.0, 1000.0, 2048), d = c;
    run(plain, c);
    run(ramped, d);
    const double g = std::pow(10.0, -6.0 / 20.0);
    double peak = 0.0, worst = 0.0;
    for (std::size_t n = 0; n < c.size(); ++n) {
        const double j = static_cast<double>(n + 1);
        const double factor = j < 960.0 ? 1.0 + (j / 960.0) * (g - 1.0) : g;
        peak = std::fmax(peak, std::fabs(c[n]));
        worst = std::fmax(worst, std::fabs(d[n] - c[n] * factor));
    }
    MESSAGE("Output ramp: worst difference " << worst << ", peak " << peak);
    CHECK(worst <= 1e-6 * peak);
    for (int band = 1; band <= 4; ++band)
        CHECK(plain.engine(0).bandControlVolts(band) == ramped.engine(0).bandControlVolts(band));
}

TEST_CASE("prepare refuses an unsupported rate or channel count, naming what is supported") {
    ATypeEncoderEffect fx;
    for (double rate : {32000.0, 320000.0}) {
        try {
            fx.prepare(acfx::ProcessContext{rate, 512, 1});
            FAIL("prepared at " << rate);
        } catch (const std::invalid_argument& e) {
            CHECK(std::string(e.what()).find("supported: 44100, 48000, 64000, 88200, 96000, 176400, 192000 Hz") != std::string::npos);
        }
    }
    CHECK_THROWS_AS(fx.prepare(acfx::ProcessContext{kRate, 512, 3}), std::invalid_argument);
    CHECK_THROWS_AS(fx.prepare(acfx::ProcessContext{kRate, 512, 0}), std::invalid_argument);
    for (double rate : ATypeEncoderEffect::kSupportedRatesHz) CHECK_NOTHROW(fx.prepare(acfx::ProcessContext{rate, 512, 2}));
}

TEST_CASE("status: reference only for all bands on at reference, not while crossfading, real time from the build's row") {
    ATypeEncoderEffect fx;
    // This target has no build identity (not the measured flags), so the build is named through
    // the test-only seam: the x86_64 rows, read for this path, one channel, unlinked.
    acfx::ATypeEncoderEffectTestAccess::setCeilingBuild(fx, "x86_64");
    prepareMono(fx, 512);
    CHECK_FALSE(fx.status().reference);  // the studio trick is Estimated
    const double pinned = acfx::a_type_encoder::realtimeCeilingDbv("x86_64", kRate, fx.status().vectorPath, 1, false);
    REQUIRE_FALSE(std::isnan(pinned));
    CHECK(fx.status().ceilingDbv == pinned);
    CHECK(fx.status().realtime == fx::realtimeWarningFor(fx.status().fullScaleDbv, pinned));
    ATypeEncoderEffect unnamed;
    prepareMono(unnamed, 512);
    CHECK(unnamed.status().realtime == fx::RealtimeWarning::unmeasured);  // this target's own build: none
    setPlain(fx, acfx::kATypeBand1, 1.0f);
    setPlain(fx, acfx::kATypeBand2, 1.0f);
    std::vector<float> x = sine(-20.0, 1000.0, 512);
    run(fx, x);
    CHECK_FALSE(fx.status().reference);  // the line is crossfading
    std::vector<float> y = sine(-20.0, 1000.0, 512);
    run(fx, y);
    CHECK(fx.status().reference);
    setPlain(fx, acfx::kATypeAmount, 99.0f);
    std::vector<float> z = sine(-20.0, 1000.0, 2048);
    run(fx, z);
    CHECK_FALSE(fx.status().reference);
}

TEST_CASE("snapping: within 1e-5 of the range snaps to the reference position, 2e-5 does not") {
    for (std::size_t p = 0; p < acfx::kATypeParamCount; ++p) {
        const acfx::ParameterDescriptor& d = acfx::kATypeEncoderParams[p];
        if (d.kind != acfx::ParamKind::continuous) continue;
        CAPTURE(d.name);
        const float ref = acfx::kATypeReferencePositions[p], range = d.max - d.min;
        for (float sign : {-1.0f, 1.0f}) {
            const float near = ref + sign * 0.5e-5f * range, far = ref + sign * 2e-5f * range;
            if (near < d.min || near > d.max) continue;
            CHECK(fx::snapToReference(p, near) == ref);
            CHECK(fx::snapToReference(p, far) == far);
        }
    }
}

TEST_CASE("the real-time warning at its margin's boundary") {
    const double c = 20.0, fsAtBoundary = c - fx::kRealtimeWarningMarginDb;
    CHECK(fx::realtimeWarningFor(fsAtBoundary, c) == fx::RealtimeWarning::within);
    CHECK(fx::realtimeWarningFor(std::nextafter(fsAtBoundary, 100.0), c) == fx::RealtimeWarning::warning);
    CHECK(fx::realtimeWarningFor(fsAtBoundary, std::nan("")) == fx::RealtimeWarning::unmeasured);
}

TEST_CASE("every value is sanitized: NaN to its default, out of range clamped, no NaN out, config is what runs") {
    ATypeEncoderEffect fx;
    prepareMono(fx, 512);
    fx::PlainValues v = fx::defaultValues();
    v[acfx::kATypeInput] = std::nanf("");
    v[acfx::kATypeOutput] = 100.0f;
    v[acfx::kATypeReference] = -1000.0f;
    v[acfx::kATypeAmount] = 500.0f;
    v[acfx::kATypeTiming] = 0.0f;
    v[acfx::kATypeBand3Gain] = std::nanf("");
    v[acfx::kATypeBand4Gain] = -std::numeric_limits<float>::infinity();
    fx.setPlainValues(v);
    std::vector<float> x = sine(-20.0, 1000.0, 2048);
    run(fx, x);
    const ATypeEncoderEffect::Configuration& c = fx.configuration();
    CHECK(c.inputGain == 1.0);
    CHECK(c.outputGain == fx::decibelsToFactor(24.0));
    CHECK(c.referenceDbfs == -30.0);
    CHECK(c.amount == 1.0);
    CHECK(c.timing == 0.25);
    CHECK(c.bandGains[2] == 1.0);
    CHECK(c.bandGains[3] == fx::decibelsToFactor(-12.0));
    CHECK(fx.engine(0).amount() == c.amount);
    CHECK(fx.engine(0).timingFactor() == c.timing);
    bool finite = true;
    for (float s : x) finite = finite && std::isfinite(s);
    CHECK(finite);
    fx.setParameter(acfx::ParamId{acfx::kATypeOutput}, std::nanf(""));
    std::vector<float> y = sine(-20.0, 1000.0, 2048);
    run(fx, y);
    CHECK(std::isfinite(fx.configuration().outputGain));  // a normalized NaN: whatever denormalize makes of it, in range
    for (float s : y) finite = finite && std::isfinite(s);
    CHECK(finite);
}

TEST_CASE("a ramp in flight stays linear while another parameter is written every block") {
    ATypeEncoderEffect plain, ramped;
    prepareMono(plain, 64);
    prepareMono(ramped, 64);
    const auto runBlocks = [](ATypeEncoderEffect& e, std::vector<float>& x) {
        for (std::size_t at = 0; at < x.size(); at += 64) {
            setPlain(e, acfx::kATypeInput, 0.0f);  // the same value, written (and latched) every block
            float* ch = x.data() + at;
            acfx::AudioBlock io(&ch, 1, 64);
            e.process(io);
        }
    };
    std::vector<float> a = sine(-20.0, 1000.0, 2048), b = a;
    runBlocks(plain, a);
    runBlocks(ramped, b);
    setPlain(ramped, acfx::kATypeOutput, -6.0f);
    std::vector<float> c = sine(-20.0, 1000.0, 2048), d = c;
    runBlocks(plain, c);
    runBlocks(ramped, d);
    const double g = std::pow(10.0, -6.0 / 20.0);
    double peak = 0.0, worst = 0.0;
    for (std::size_t n = 0; n < c.size(); ++n) {
        const double j = static_cast<double>(n + 1);
        const double factor = j < 960.0 ? 1.0 + (j / 960.0) * (g - 1.0) : g;
        peak = std::fmax(peak, std::fabs(c[n]));
        worst = std::fmax(worst, std::fabs(d[n] - c[n] * factor));
    }
    MESSAGE("Output ramp under per-block writes: worst difference " << worst << ", peak " << peak);
    CHECK(worst <= 1e-6 * peak);
}

TEST_CASE("in mono the Stereo link setting does not affect the reference indicator") {
    ATypeEncoderEffect fx;
    fx::PlainValues v = fx::presetValues(fx::kPresets[0]);
    v[acfx::kATypeStereoLink] = 1.0f;
    fx.setPlainValues(v);
    prepareMono(fx, 512);
    CHECK(fx.status().reference);
    ATypeEncoderEffect stereo;
    stereo.setPlainValues(v);
    stereo.prepare(acfx::ProcessContext{kRate, 512, 2});
    CHECK_FALSE(stereo.status().reference);
}

TEST_CASE("a block with a channel count other than the prepared one is silent and flagged") {
    ATypeEncoderEffect fx;
    prepareMono(fx, 512);
    std::vector<float> l = sine(-20.0, 1000.0, 512), r = l;
    float* chans[2] = {l.data(), r.data()};
    acfx::AudioBlock io(chans, 2, 512);
    fx.process(io);
    bool silent = true;
    for (std::size_t n = 0; n < l.size(); ++n) silent = silent && l[n] == 0.0f && r[n] == 0.0f;
    CHECK(silent);
    CHECK(fx.status().channelMismatch);
    CHECK(fx.status().mismatchedChannels == 2);
    CHECK(fx.status().channelMismatches == 1);
    std::vector<float> m = sine(-20.0, 1000.0, 512);
    run(fx, m);
    CHECK(std::fabs(m[100]) > 0.0f);
    CHECK(fx.status().channelMismatch);  // sticky
    fx.clearFailure();
    CHECK_FALSE(fx.status().channelMismatch);
    CHECK(fx.status().channelMismatches == 1);
}

TEST_CASE("prepare takes the committed set, a later value latches at the first block") {
    ATypeEncoderEffect fx;
    setPlain(fx, acfx::kATypeAmount, 40.0f);
    prepareMono(fx, 512);
    CHECK(fx.configuration().amount == doctest::Approx(0.4).epsilon(1e-6));
    setPlain(fx, acfx::kATypeAmount, 70.0f);
    std::vector<float> x(64, 0.0f);
    run(fx, x);
    CHECK(fx.configuration().amount == doctest::Approx(0.7).epsilon(1e-6));
}

}  // TEST_SUITE

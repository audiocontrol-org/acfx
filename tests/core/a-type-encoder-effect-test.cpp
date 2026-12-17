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
//     on it is false while the mask crossfades and true after; the real-time warning is
//     "unmeasured" on a build with no pinned ceiling (this test build), never a pass.
// Omits: stereo, link and failure (a-type-encoder-effect-channels-test.cpp); presets (Task 5).

#include <doctest/doctest.h>

#include "dsp/effect.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include <array>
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
    const std::array<Row, 15> rows{{{"Input", U::decibels, -24, 24, 0, K::continuous},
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
                                    {"Detector timing", U::ratio, 0.25f, 4, 1, K::continuous}}};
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

TEST_CASE("a -18 dBFS RMS 850 Hz sine at the defaults is 300 mV RMS at pin 10; FS is +7.54 dBV") {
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

TEST_CASE("a parameter changes nothing until the next process call latches it; normalized defaults are exact") {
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
    CHECK(fx.configuration().outputGain == 1.0);
}

TEST_CASE("an Output gain change ramps linearly over 20 ms; the engine is untouched") {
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

TEST_CASE("status: reference only for all bands on at reference, not while crossfading; real time unmeasured here") {
    ATypeEncoderEffect fx;
    prepareMono(fx, 512);
    CHECK_FALSE(fx.status().reference);  // the studio trick is Estimated
    CHECK(fx.status().realtime == fx::RealtimeWarning::unmeasured);
    CHECK(std::isnan(fx.status().ceilingDbv));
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

}  // TEST_SUITE

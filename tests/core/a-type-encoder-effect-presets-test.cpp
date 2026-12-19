// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-presets-test.cpp: the A-type encoder effect's presets, the reference
// indicator and automation sweeps (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 5; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.3, §9).
//
// Models, each expectation from the design:
//   - the four presets of §9, their band sets and classes; each label carries its class; the
//     default preset is "Studio trick (estimated)" and equals the parameter defaults; each preset
//     sets every parameter;
//   - a recall is one configuration: a writer thread alternates "Original encoder" (bands 1234,
//     Amount 100) and a set that differs from it in every parameter (bands off, every value off
//     its reference position) as fast as it can, while the audio thread processes 1-sample blocks;
//     every latched configuration is one of the two, never a mix (no partial-latch block);
//     on x86 (TSO, stores seen in order) this checks the seqlock's logic, not its memory orders: a
//     missing fence or a too-weak order cannot show here; those are argued in
//     a-type-encoder-configuration.h and would need a weakly ordered machine (ARM) to test;
//   - the reference indicator (§4.3) is true only for "Original encoder" at reference positions,
//     not for the estimated presets, and false while any ramp or crossfade runs (each continuous
//     control moved off and back);
//   - automation sweeps: band switches, timing (0.25× to 4×, log) and link changed every block on
//     a stereo −20 dBV-equivalent 1 kHz sine; the configuration follows, nothing fails, every
//     output is finite.
// Omits: clicks and allocation across transitions (Task 6).

#include <doctest/doctest.h>

#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "effects/a-type-encoder/a-type-encoder-presets.h"

#include <atomic>
#include <cmath>
#include <string_view>
#include <thread>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
namespace fx = acfx::a_type_encoder_effect;

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

void runBlock(ATypeEncoderEffect& e, std::vector<float>& l, std::vector<float>& r, int offset) {
    for (std::size_t n = 0; n < l.size(); ++n) {
        const float s = static_cast<float>(0.1 * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(offset + static_cast<int>(n)) / kRate));
        l[n] = s;
        r[n] = 0.5f * s;
    }
    float* chans[2] = {l.data(), r.data()};
    acfx::AudioBlock io(chans, 2, static_cast<int>(l.size()));
    e.process(io);
}

void setPlain(ATypeEncoderEffect& e, acfx::ATypeEncoderParam p, float plain) {
    e.setParameter(acfx::ParamId{p}, acfx::normalize(acfx::kATypeEncoderParams[p], plain));
}

}  // namespace

TEST_SUITE("a-type-encoder effect presets") {

TEST_CASE("the four presets of design 9, labelled with their class, the default is the studio trick") {
    REQUIRE(fx::kPresets.size() == 4);
    const std::array<std::array<bool, 4>, 4> bands{{{true, true, true, true}, {false, false, true, true}, {false, false, true, false}, {false, false, false, true}}};
    for (std::size_t i = 0; i < 4; ++i) {
        const fx::Preset& p = fx::kPresets[i];
        CAPTURE(p.label);
        CHECK(p.bandsOn == bands[i]);
        const bool reference = p.presetClass == fx::PresetClass::hardwareReference;
        CHECK(reference == (i == 0));
        CHECK(p.label.find(reference ? "(hardware reference)" : "(estimated)") != std::string_view::npos);
    }
    CHECK(fx::kPresets[fx::kDefaultPreset].label == "Studio trick (estimated)");
    CHECK(fx::presetValues(fx::kPresets[fx::kDefaultPreset]) == fx::defaultValues());
    const fx::PlainValues orig = fx::presetValues(fx::kPresets[0]);
    for (std::size_t p = 0; p < acfx::kATypeParamCount; ++p) {
        if (acfx::hasReferencePosition(p)) CHECK(orig[p] == acfx::kATypeReferencePositions[p]);
    }
}

TEST_CASE("a preset recall is one configuration: never a partial latch under a concurrent writer") {
    ATypeEncoderEffect e;
    e.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    e.prepare(acfx::ProcessContext{kRate, 1, 2});
    const fx::PlainValues a = fx::presetValues(fx::kPresets[0]);
    fx::PlainValues b{};
    for (std::size_t p = 0; p < b.size(); ++p) {
        const acfx::ParameterDescriptor& d = acfx::kATypeEncoderParams[p];
        b[p] = d.kind == acfx::ParamKind::discrete ? (a[p] >= 0.5f ? 0.0f : 1.0f) : (a[p] == d.max ? d.min : d.max);
    }
    const fx::Configuration ca = fx::configurationFrom(a), cb = fx::configurationFrom(b);
    const auto same = [](const fx::Configuration& x, const fx::Configuration& y) {
        return x.bandsOn == y.bandsOn && x.inputGain == y.inputGain && x.outputGain == y.outputGain && x.amount == y.amount &&
               x.timing == y.timing && x.bandGains == y.bandGains && x.referenceDbfs == y.referenceDbfs && x.linked == y.linked &&
               x.bypass == y.bypass;
    };
    std::vector<float> l(1), r(1);
    e.setPlainValues(a);
    runBlock(e, l, r, 0);
    REQUIRE(same(e.configuration(), ca));
    std::atomic<bool> stop{false};
    std::thread writer([&] {
        bool flip = false;
        while (!stop.load(std::memory_order_relaxed)) {
            e.setPlainValues(flip ? b : a);
            flip = !flip;
        }
    });
    int mixed = 0, seenA = 0, seenB = 0;
    for (int n = 0; n < 200000; ++n) {
        runBlock(e, l, r, n);
        const fx::Configuration& c = e.configuration();
        if (same(c, ca)) ++seenA;
        else if (same(c, cb)) ++seenB;
        else ++mixed;
    }
    stop = true;
    writer.join();
    MESSAGE("1-sample blocks: original " << seenA << ", opposite " << seenB << ", mixed " << mixed);
    CHECK(mixed == 0);
    CHECK(seenA > 0);
    CHECK(seenB > 0);
}

TEST_CASE("the reference indicator: only Original encoder at reference positions, and not while ramping") {
    ATypeEncoderEffect e;
    e.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    e.prepare(acfx::ProcessContext{kRate, 1024, 2});
    std::vector<float> l(1024), r(1024), lShort(256), rShort(256);  // 256 < the 960-sample ramps
    int at = 0;
    const auto settle = [&] {
        for (int i = 0; i < 3; ++i, at += 1024) runBlock(e, l, r, at);
    };
    for (std::size_t i = 0; i < fx::kPresets.size(); ++i) {
        CAPTURE(fx::kPresets[i].label);
        e.applyPreset(fx::kPresets[i]);
        settle();
        CHECK(e.status().reference == (i == 0));
    }
    e.applyPreset(fx::kPresets[0]);
    settle();
    REQUIRE(e.status().reference);
    for (std::size_t p = 0; p < acfx::kATypeParamCount; ++p) {
        const acfx::ParameterDescriptor& d = acfx::kATypeEncoderParams[p];
        if (!acfx::hasReferencePosition(p)) continue;
        CAPTURE(d.name);
        const float ref = acfx::kATypeReferencePositions[p];
        const float off = d.kind == acfx::ParamKind::discrete ? 1.0f - ref : (ref == d.max ? d.max - 0.1f * (d.max - d.min) : ref + 0.01f * (d.max - d.min));
        setPlain(e, static_cast<acfx::ATypeEncoderParam>(p), off);
        runBlock(e, lShort, rShort, at);
        at += 256;
        CHECK_FALSE(e.status().reference);
        setPlain(e, static_cast<acfx::ATypeEncoderParam>(p), ref);
        runBlock(e, lShort, rShort, at);
        at += 256;
        const bool ramps = d.kind == acfx::ParamKind::continuous && p != acfx::kATypeTiming;
        if (ramps || p == acfx::kATypeBypass) CHECK_FALSE(e.status().reference);  // back at reference, still ramping
        settle();
        CHECK(e.status().reference);
    }
}

TEST_CASE("automation sweeps of the band switches, timing and link, every block") {
    for (bool vector : {false, true}) {
        if (vector && !acfx::a_type_encoder::vectorPathAvailable()) continue;
        CAPTURE(vector);
        ATypeEncoderEffect e;
        e.setEnginePath(vector ? ATypeEncoderEffect::EnginePath::vector : ATypeEncoderEffect::EnginePath::scalar);
        e.prepare(acfx::ProcessContext{kRate, 256, 2});
        std::vector<float> l(256), r(256);
        bool finite = true, followed = true;
        int crossfadeWaits = 0;
        for (int blk = 0; blk < 400; ++blk) {
            const int mask = 1 + (blk * 7) % 15;  // every non-empty band set
            for (int b = 0; b < 4; ++b) setPlain(e, static_cast<acfx::ATypeEncoderParam>(acfx::kATypeBand1 + b), ((mask >> b) & 1) ? 1.0f : 0.0f);
            const float timing = static_cast<float>(0.25 * std::pow(16.0, (blk % 50) / 49.0));
            setPlain(e, acfx::kATypeTiming, timing);
            setPlain(e, acfx::kATypeStereoLink, (blk / 3) % 2 == 0 ? 0.0f : 1.0f);
            runBlock(e, l, r, blk * 256);
            for (std::size_t n = 0; n < l.size(); ++n) finite = finite && std::isfinite(l[n]) && std::isfinite(r[n]);
            const fx::Configuration& c = e.configuration();
            for (int b = 0; b < 4; ++b) followed = followed && c.bandsOn[static_cast<std::size_t>(b)] == (((mask >> b) & 1) != 0);
            followed = followed && std::fabs(c.timing - timing) <= 1e-5 * timing && c.linked == ((blk / 3) % 2 != 0);
            if (e.engine(0).bandsOn() != c.bandsOn) ++crossfadeWaits;
        }
        MESSAGE("sweep: blocks where the band change waited for a running crossfade: " << crossfadeWaits);
        CHECK(finite);
        CHECK(followed);
        CHECK_FALSE(e.status().failed);
        CHECK(e.status().failures == 0);
    }
}

}  // TEST_SUITE

// Operator decision 2026-12-18 (design §9): a preset sets every parameter except Bypass.
TEST_CASE("presets leave Bypass alone: every other parameter is the preset's, Bypass is kept") {
    // Level match (plan 2026-12-19-a-type-encoder-level-match) is left alone too.
    for (std::size_t p = 0; p < acfx::kATypeParamCount; ++p)
        CHECK(fx::presetSetsParameter(p) == (p != acfx::kATypeBypass && p != acfx::kATypeLevelMatch));
    for (const float bypass : {1.0f, 0.0f}) {
        for (const fx::Preset& preset : fx::kPresets) {
            INFO("preset " << preset.id << ", bypass " << bypass);
            ATypeEncoderEffect e;
            e.prepare(acfx::ProcessContext{kRate, 64, 2});
            std::vector<float> l(64), r(64);
            setPlain(e, acfx::kATypeBypass, bypass);
            setPlain(e, acfx::kATypeAmount, 40.0f);
            runBlock(e, l, r, 0);
            e.applyPreset(preset);
            runBlock(e, l, r, 64);
            fx::PlainValues want = fx::presetValues(preset);
            want[acfx::kATypeBypass] = bypass;
            const fx::Configuration c = e.configuration(), w = fx::configurationFrom(want);
            CHECK(c.bypass == (bypass >= 0.5f));
            CHECK(c.bandsOn == w.bandsOn);
            CHECK(c.amount == w.amount);
            // Over an explicit base, only Bypass comes from the base.
            fx::PlainValues base = fx::defaultValues();
            base[acfx::kATypeBypass] = bypass;
            base[acfx::kATypeAmount] = 40.0f;
            const fx::PlainValues over = fx::presetValues(preset, base);
            for (std::size_t p = 0; p < over.size(); ++p) CHECK(over[p] == (p == acfx::kATypeBypass ? bypass : fx::presetValues(preset)[p]));
        }
    }
}

TEST_CASE("presets: each preset matches its own values") {
    for (std::size_t i = 0; i < fx::kPresets.size(); ++i) CHECK(fx::matchesPreset(fx::presetValues(fx::kPresets[i]), i));
}

TEST_CASE("presets: Bypass does not affect a match") {
    for (std::size_t i = 0; i < fx::kPresets.size(); ++i) {
        fx::PlainValues v = fx::presetValues(fx::kPresets[i]);
        v[acfx::kATypeBypass] = 1.0f;
        CHECK(fx::matchesPreset(v, i));
    }
}

TEST_CASE("presets: moving one band gain by 0.1 dB breaks the match") {
    fx::PlainValues v = fx::presetValues(fx::kPresets[0]);
    v[acfx::kATypeBand2Gain] += 0.1f;
    CHECK_FALSE(fx::matchesPreset(v, 0));
}

TEST_CASE("presets: a value within the tolerance still matches") {
    const acfx::ParameterDescriptor& d = acfx::kATypeEncoderParams[acfx::kATypeBand2Gain];
    fx::PlainValues v = fx::presetValues(fx::kPresets[0]);
    v[acfx::kATypeBand2Gain] += 0.5e-5f * (d.max - d.min);
    CHECK(fx::matchesPreset(v, 0));
}

TEST_CASE("presets: an out-of-range index matches nothing") {
    CHECK_FALSE(fx::matchesPreset(fx::presetValues(fx::kPresets[0]), fx::kPresets.size()));
}

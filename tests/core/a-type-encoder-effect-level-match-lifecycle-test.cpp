// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-level-match-lifecycle-test.cpp: Level match in the A-type encoder effect,
// across reset and prepare, presets, the reference status, the meter frame, and allocation (split
// from a-type-encoder-effect-level-match-test.cpp, whose header lists the models; plan
// 2026-12-19-a-type-encoder-level-match, Task 3).

#include <doctest/doctest.h>

#include "core/a-type-encoder-effect-level-match-support.h"

using namespace a_type_level_match_test;

TEST_CASE("level match: reset keeps the applied gain") {
    Audio in;
    appendSine(in, -30.0, 7000.0, 4.0);
    Audio out = in;
    ATypeEncoderEffect e;
    prepare(e, 2);
    run(e, out, 0, in.samples(), 512);
    const double before = e.levelMatchDb();
    const double target = Access::levelMatch(e).targetDb();
    REQUIRE(std::abs(before) > 1.0);
    e.reset();
    CHECK(e.levelMatchDb() == before);
    CHECK(Access::levelMatch(e).targetDb() == target);
}

TEST_CASE("level match: prepare keeps the gain unless the rate or channel count changes") {
    Audio in;
    appendSine(in, -30.0, 7000.0, 4.0);
    const auto converge = [&in](ATypeEncoderEffect& e) {
        Audio out = in;
        run(e, out, 0, in.samples(), 512);
        REQUIRE(std::abs(e.levelMatchDb()) > 1.0);
    };
    ATypeEncoderEffect e;
    prepare(e, 2);
    converge(e);
    const double gain = Access::levelMatch(e).gainDb(), target = Access::levelMatch(e).targetDb(), applied = e.levelMatchDb();
    e.prepare(acfx::ProcessContext{kRate, 64, 2});  // nothing changed but the block size
    CHECK(Access::levelMatch(e).gainDb() == gain);
    CHECK(Access::levelMatch(e).targetDb() == target);
    CHECK(std::abs(e.levelMatchDb() - applied) < 1e-3);  // the kept g (the last sample applied g one sample earlier)
    Audio more = in;
    run(e, more, 0, 4800, 64);  // the history kept too: no restart from an empty window
    CHECK(std::abs(Access::levelMatch(e).targetDb() - target) < 0.1);
    SUBCASE("a rate change clears it") {
        e.prepare(acfx::ProcessContext{96000.0, 512, 2});
        CHECK(Access::levelMatch(e).gainDb() == 0.0);
        CHECK(Access::levelMatch(e).targetDb() == 0.0);
        CHECK(e.levelMatchDb() == 0.0);
    }
    SUBCASE("a channel-count change clears it") {
        prepare(e, 1);
        CHECK(Access::levelMatch(e).gainDb() == 0.0);
        CHECK(Access::levelMatch(e).targetDb() == 0.0);
        CHECK(e.levelMatchDb() == 0.0);
    }
}

TEST_CASE("level match: a prepare that keeps the tracker recovers a non-finite meter state") {
    ATypeEncoderEffect e;
    prepare(e, 2);
    fx::LevelMatch& tracker = Access::levelMatch(e);
    for (int n = 0; n < kSecond; ++n) {
        const double d = 0.01 * std::sin(2.0 * kPi * 1000.0 * n / kRate);
        for (int c = 0; c < 2; ++c) tracker.measure(c, d, 2.0 * d);
        tracker.endSample(false);
    }
    const double gain = tracker.gainDb();
    for (int i = 0; i < 64; ++i) {  // a finite but huge input overflows the filters
        tracker.measure(0, (i % 2 == 0 ? 1.0 : -1.0) * 1e308, 1e308);
        tracker.endSample(false);
    }
    const auto allFinite = [&tracker] {
        bool finite = true;
        tracker.visitState([&finite](double s) { finite = finite && std::isfinite(s); });
        return finite;
    };
    REQUIRE_FALSE(allFinite());
    e.prepare(acfx::ProcessContext{kRate, 64, 2});  // nothing changed but the block size: the tracker is kept
    CHECK(allFinite());
    CHECK(std::abs(tracker.gainDb() - gain) < 0.1);  // g kept
}

TEST_CASE("level match: presets leave Level match alone") {
    ATypeEncoderEffect e;
    setPlain(e, acfx::kATypeLevelMatch, 0.0f);
    prepare(e, 2);
    CHECK_FALSE(e.configuration().levelMatch);
    e.applyPreset(fx::kPresets[0]);
    Audio a;
    appendSine(a, -30.0, 1000.0, 0.01);
    run(e, a, 0, a.samples(), 512);
    CHECK(e.configuration().bandsOn == fx::kPresets[0].bandsOn);
    CHECK_FALSE(e.configuration().levelMatch);
    CHECK_FALSE(fx::presetSetsParameter(acfx::kATypeLevelMatch));
    fx::PlainValues v = fx::presetValues(fx::kPresets[1]);
    CHECK(v[acfx::kATypeLevelMatch] == 1.0f);  // over the defaults: on
    v[acfx::kATypeLevelMatch] = 0.0f;
    CHECK(fx::matchesPreset(v, 1));
    fx::PlainValues base = fx::defaultValues();
    base[acfx::kATypeLevelMatch] = 0.0f;
    CHECK(fx::presetValues(fx::kPresets[2], base)[acfx::kATypeLevelMatch] == 0.0f);
}

TEST_CASE("level match: the reference status ignores Level match") {
    fx::PlainValues v = fx::presetValues(fx::kPresets[0]);
    v[acfx::kATypeLevelMatch] = 0.0f;
    CHECK(fx::configurationFrom(v).referencePositions);
    CHECK_FALSE(acfx::hasReferencePosition(acfx::kATypeLevelMatch));
    ATypeEncoderEffect e;
    e.applyPreset(fx::kPresets[0]);
    setPlain(e, acfx::kATypeLevelMatch, 0.0f);
    prepare(e, 2);
    Audio a;
    appendSine(a, -30.0, 1000.0, 0.05);
    run(e, a, 0, a.samples(), 512);
    CHECK(e.status().reference);
    setPlain(e, acfx::kATypeLevelMatch, 1.0f);
    run(e, a, 0, a.samples(), 512);  // the switch's ramp does not leave reference either
    CHECK(e.status().reference);
}

TEST_CASE("level match: the meter frame carries levelMatchDb and levelMatchOn") {
    Audio in;
    appendSine(in, -30.0, 7000.0, 4.0);
    Audio out = in;
    ATypeEncoderEffect e;
    prepare(e, 2);
    run(e, out, 0, in.samples(), 512);
    fx::MeterFrame last{};
    e.meterRing().drain([&](const fx::MeterFrame& f) { last = f; });
    CHECK(last.levelMatchOn);
    CHECK(std::abs(last.levelMatchDb) > 1.0f);
    CHECK(last.levelMatchDb == static_cast<float>(e.levelMatchDb()));
    CHECK(e.levelMatchDb() == doctest::Approx(20.0 * std::log10(Access::matchFactor(e))));
    setPlain(e, acfx::kATypeLevelMatch, 0.0f);
    run(e, out, 0, 2048, 512);
    e.meterRing().drain([&](const fx::MeterFrame& f) { last = f; });
    CHECK_FALSE(last.levelMatchOn);
    CHECK(last.levelMatchDb == 0.0f);
}

TEST_CASE("level match: the meter frame says when the gain is held at the limit") {
    ATypeEncoderEffect e;
    prepare(e, 2);
    // The tracker seeded through the test seam with a 54 dB gap (beyond the 48 dB limit).
    fx::LevelMatch& tracker = Access::levelMatch(e);
    for (int n = 0; n < 4 * kSecond; ++n) {
        const double d = 0.01 * std::sin(2.0 * kPi * 1000.0 * n / kRate);
        for (int c = 0; c < 2; ++c) tracker.measure(c, d, std::pow(10.0, (fx::kLevelMatchLimitDb + 6.0) / 20.0) * d);
        tracker.endSample(false);
    }
    REQUIRE(tracker.gainDb() == fx::kLevelMatchLimitDb);
    Audio silence;
    appendSine(silence, -300.0, 1000.0, 0.05);  // gated: the target holds
    run(e, silence, 0, silence.samples(), 512);
    fx::MeterFrame last{};
    e.meterRing().drain([&](const fx::MeterFrame& f) { last = f; });
    CHECK(last.levelMatchOn);
    CHECK(last.levelMatchDb == static_cast<float>(fx::kLevelMatchLimitDb));
    CHECK(last.levelMatchClamped);
    setPlain(e, acfx::kATypeLevelMatch, 0.0f);
    run(e, silence, 0, 256, 256);  // the switch ramping off: no longer at the limit
    e.meterRing().drain([&](const fx::MeterFrame& f) { last = f; });
    CHECK_FALSE(last.levelMatchClamped);
    run(e, silence, 0, silence.samples(), 512);
    e.meterRing().drain([&](const fx::MeterFrame& f) { last = f; });
    CHECK_FALSE(last.levelMatchOn);
    CHECK_FALSE(last.levelMatchClamped);
}

TEST_CASE("level match: within the limit, the meter frame does not say clamped") {
    Audio in;
    appendSine(in, -30.0, 7000.0, 4.0);
    ATypeEncoderEffect e;
    prepare(e, 2);
    run(e, in, 0, in.samples(), 512);
    fx::MeterFrame last{};
    e.meterRing().drain([&](const fx::MeterFrame& f) { last = f; });
    REQUIRE(std::abs(last.levelMatchDb) > 1.0f);
    CHECK_FALSE(last.levelMatchClamped);
}

TEST_CASE("level match: process allocates nothing") {
    for (int channels : {1, 2}) {
        CAPTURE(channels);
        const std::unique_ptr<ATypeEncoderEffect> e = std::make_unique<ATypeEncoderEffect>();
        prepare(*e, channels);
        Audio a;
        a.channels = channels;
        appendSine(a, -30.0, 7000.0, 1.0);
        run(*e, a, 0, kSecond / 2, 512);  // NR in: g follows the gap
        setPlain(*e, acfx::kATypeBypass, 1.0f);
        acfx::test::AllocationSentinel::reset();
        run(*e, a, kSecond / 2, kSecond, 512);  // NR out, Level match on, the crossfade and g moving
        const std::size_t allocations = acfx::test::AllocationSentinel::allocations();
        CHECK(allocations == 0);
        CHECK(e->levelMatchDb() != 0.0);
    }
}

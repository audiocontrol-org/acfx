// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-level-match-test.cpp: Level match in the A-type encoder effect (plan
// 2026-12-19-a-type-encoder-level-match, Task 3; design docs/superpowers/specs/
// 2026-12-19-a-type-encoder-level-match-design.md).
//
// Models, each expectation from the plan (stereo, 48 kHz, unless named; the program is a 1 kHz
//   sine at -40 dBFS AES17 for 5 s, then a 7 kHz sine at -30 dBFS for 5 s, the right channel 3 dB
//   below the left):
//   - with NR fully in, the output is bit-identical with Level match on, off, or switched;
//   - with NR out and Level match off, the output is the input bit for bit;
//   - with NR out after 4 s of NR in, the output's K-weighted short-term loudness over the 3 s
//     after the crossfade is within 0.5 dB of an NR-in run's over the same 3 s, per section, in
//     stereo, in mono, and in stereo with the right channel all zeros (plan Review Focus 4);
//   - blocks of 1, 7, 64 and 512 give a bit-identical output and gain;
//   - Bypass toggled every 5 ms for 1 s (controller ruling R1): the applied gain moves by at most
//     1/rate dB per sample (plus 1e-9), and every output sample is the crossfade
//     (1 - wet)·f·x + wet·processed for the ramps' values (processed from an NR-in twin);
//   - Level match switched off with NR out reaches exactly unity in 20 ms (the output is the
//     input from then on, bit for bit); switched on, it starts from the measured gap;
//   - a failed channel outputs (1 - wet)·f·x with f != 1, and never a NaN;
//   - reset() keeps the applied gain; prepare() keeps it when the rate and channel count are the
//     previous prepare's (a host's prepare with nothing changed, e.g. a new block size) and
//     returns it to 0 dB on a rate or channel-count change;
//   - presets leave Level match alone, and the reference status ignores it;
//   - the meter frame carries levelMatchDb, levelMatchOn and levelMatchClamped (the gain held at the
//     48 dB limit, the measured gap beyond it: final review finding 3);
//   - process allocates nothing with NR out and Level match on.
// Omits: the tracker's own laws (a-type-encoder-level-match-test.cpp); the plugin's parameter.

#include <doctest/doctest.h>

#include "core/a-type-encoder-effect-test-access.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "effects/a-type-encoder/a-type-encoder-presets.h"
#include "primitives/metering/short-term-loudness.h"
#include "support/allocation-sentinel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
using Access = acfx::ATypeEncoderEffectTestAccess;
namespace fx = acfx::a_type_encoder_effect;
namespace eng = acfx::a_type_encoder;

constexpr double kRate = 48000.0;
constexpr int kSecond = 48000;
constexpr int kTransition = 960;  // the effect's 20 ms
constexpr double kPi = 3.14159265358979323846;

struct Audio {
    int channels = 2;
    std::array<std::vector<float>, 2> ch;
    int samples() const { return static_cast<int>(ch[0].size()); }
};

// `seconds` of a sine at `dbfsRms` dBFS AES17 (peak 10^(L/20)) appended; the right channel 3 dB below.
void appendSine(Audio& a, double dbfsRms, double hz, double seconds) {
    const double peak = std::pow(10.0, dbfsRms / 20.0);
    const int n = static_cast<int>(std::lround(seconds * kRate));
    for (int i = 0; i < n; ++i) {
        const double s = std::sin(2.0 * kPi * hz * i / kRate);
        a.ch[0].push_back(static_cast<float>(peak * s));
        if (a.channels == 2) a.ch[1].push_back(static_cast<float>(peak * std::pow(10.0, -3.0 / 20.0) * s));
    }
}

Audio program(int channels) {
    Audio a;
    a.channels = channels;
    appendSine(a, -40.0, 1000.0, 5.0);
    appendSine(a, -30.0, 7000.0, 5.0);
    return a;
}

void setPlain(ATypeEncoderEffect& e, acfx::ATypeEncoderParam p, float plain) {
    e.setParameter(acfx::ParamId{p}, acfx::normalize(acfx::kATypeEncoderParams[p], plain));
}

void prepare(ATypeEncoderEffect& e, int channels) { e.prepare(acfx::ProcessContext{kRate, 512, channels}); }

// Samples [from, to) of `a` through `e` in blocks of `block` (the last one shorter).
void run(ATypeEncoderEffect& e, Audio& a, int from, int to, int block) {
    for (int at = from; at < to; at += block) {
        const int n = std::min(block, to - at);
        float* chans[2] = {a.ch[0].data() + at, a.channels == 2 ? a.ch[1].data() + at : nullptr};
        acfx::AudioBlock io(chans, a.channels, n);
        e.process(io);
    }
}

bool sameBits(const Audio& a, const Audio& b, int from = 0) {
    for (int c = 0; c < a.channels; ++c) {
        const std::size_t n = a.ch[static_cast<std::size_t>(c)].size() - static_cast<std::size_t>(from);
        if (std::memcmp(a.ch[static_cast<std::size_t>(c)].data() + from, b.ch[static_cast<std::size_t>(c)].data() + from,
                        n * sizeof(float)) != 0)
            return false;
    }
    return true;
}

// The K-weighted short-term loudness (Task 1's meter) of samples [from, from + 3 s).
double lufs(const Audio& a, int from) {
    acfx::metering::ShortTermLoudness<2> m;
    m.prepare(kRate, a.channels);
    for (int i = from; i < from + 3 * kSecond; ++i) {
        for (int c = 0; c < a.channels; ++c) m.push(c, a.ch[static_cast<std::size_t>(c)][static_cast<std::size_t>(i)]);
        m.endSample();
    }
    return m.lufs();
}

// Per section: 4 s NR in, then Bypass on; the 3 s after the crossfade against an NR-in run's.
// rightSilent: in stereo, the right channel is all zeros.
void checkConverges(int channels, bool rightSilent = false) {
    struct Section {
        double dbfs, hz;
    };
    for (const Section s : {Section{-40.0, 1000.0}, Section{-30.0, 7000.0}}) {
        CAPTURE(s.hz);
        Audio in;
        in.channels = channels;
        appendSine(in, s.dbfs, s.hz, 7.0 + kTransition / kRate);
        if (rightSilent) std::fill(in.ch[1].begin(), in.ch[1].end(), 0.0f);
        Audio switched = in, nrIn = in;
        const int end = in.samples(), measureFrom = 4 * kSecond + kTransition;
        ATypeEncoderEffect a, b;
        prepare(a, channels);
        prepare(b, channels);
        run(a, switched, 0, 4 * kSecond, 512);
        setPlain(a, acfx::kATypeBypass, 1.0f);
        run(a, switched, 4 * kSecond, end, 512);
        run(b, nrIn, 0, end, 512);
        const double out = lufs(switched, measureFrom), encoded = lufs(nrIn, measureFrom), dry = lufs(in, measureFrom);
        MESSAGE("section " << s.hz << " Hz: dry " << dry << " LUFS, encoded " << encoded << ", matched NR out " << out);
        CHECK(std::abs(encoded - dry) > 0.1);  // there is a gap to match (+8.7 dB at 7 kHz, -0.46 dB at 1 kHz)
        CHECK(std::abs(out - encoded) <= 0.5);
        CHECK(std::abs(out - encoded) < 0.1 * std::abs(dry - encoded));  // matched, not merely near
    }
}

}  // namespace

TEST_CASE("level match: NR in, output identical with Level match on and off") {
    const Audio in = program(2);
    Audio on = in, off = in, toggled = in;
    ATypeEncoderEffect a, b, c;
    setPlain(b, acfx::kATypeLevelMatch, 0.0f);
    prepare(a, 2);
    prepare(b, 2);
    prepare(c, 2);
    run(a, on, 0, in.samples(), 512);
    run(b, off, 0, in.samples(), 512);
    // Level match switched every 0.5 s while NR is in.
    for (int at = 0; at < in.samples(); at += kSecond / 2) {
        setPlain(c, acfx::kATypeLevelMatch, (at / (kSecond / 2)) % 2 == 0 ? 0.0f : 1.0f);
        run(c, toggled, at, at + kSecond / 2, 512);
    }
    CHECK(std::abs(a.levelMatchDb()) > 1.0);  // matching was live, on the dry side only
    CHECK(sameBits(on, off));
    CHECK(sameBits(on, toggled));
}

TEST_CASE("level match: NR out, Level match off, output equals the input bit for bit") {
    const Audio in = program(2);
    Audio out = in;
    ATypeEncoderEffect e;
    setPlain(e, acfx::kATypeBypass, 1.0f);
    setPlain(e, acfx::kATypeLevelMatch, 0.0f);
    prepare(e, 2);
    run(e, out, 0, in.samples(), 512);
    CHECK(sameBits(in, out));
    CHECK(e.levelMatchDb() == 0.0);
}

TEST_CASE("level match: NR out, the output's loudness is within 0.5 dB of NR in") { checkConverges(2); }

TEST_CASE("level match: mono converges as stereo does") { checkConverges(1); }

TEST_CASE("level match: stereo with one channel silent converges") { checkConverges(2, true); }

TEST_CASE("level match: the output is independent of block size") {
    Audio first;
    double firstDb = 0.0;
    for (int block : {1, 7, 64, 512}) {
        CAPTURE(block);
        Audio a = program(2);
        ATypeEncoderEffect e;
        prepare(e, 2);
        run(e, a, 0, 4 * kSecond, block);
        setPlain(e, acfx::kATypeBypass, 1.0f);
        run(e, a, 4 * kSecond, a.samples(), block);
        if (block == 1) {
            first = a;
            firstDb = e.levelMatchDb();
            CHECK(firstDb != 0.0);
        } else {
            CHECK(sameBits(first, a));
            CHECK(e.levelMatchDb() == firstDb);
        }
    }
}

TEST_CASE("level match: rapid NR toggling never jumps") {
    // 4 s NR in on the quiet 1 kHz sine, then 1 s of the steady 7 kHz sine with Bypass toggled
    // every 5 ms: the target moves, and g follows it under the slew limit throughout.
    Audio in;
    appendSine(in, -40.0, 1000.0, 4.0);
    appendSine(in, -30.0, 7000.0, 1.0);
    Audio out = in, encoded = in;
    ATypeEncoderEffect e, twin;  // the twin stays NR in: its output is the processed signal
    prepare(e, 2);
    prepare(twin, 2);
    run(e, out, 0, 4 * kSecond, 512);
    run(twin, encoded, 0, 4 * kSecond, 512);
    double previousDb = e.levelMatchDb(), largestStep = 0.0, largestDeviation = 0.0;
    const double startDb = previousDb;
    int mismatches = 0;
    bool bypass = false;
    for (int i = 4 * kSecond; i < in.samples(); ++i) {
        if ((i - 4 * kSecond) % 240 == 0) {
            bypass = !bypass;
            setPlain(e, acfx::kATypeBypass, bypass ? 1.0f : 0.0f);
        }
        run(e, out, i, i + 1, 1);
        run(twin, encoded, i, i + 1, 1);
        const double w = Access::wet(e), f = Access::matchFactor(e), db = e.levelMatchDb();
        largestStep = std::max(largestStep, std::abs(db - previousDb));
        previousDb = db;
        for (std::size_t c = 0; c < 2; ++c) {
            const std::size_t n = static_cast<std::size_t>(i);
            const double x = in.ch[c][n], p = encoded.ch[c][n], y = out.ch[c][n];
            if (w == 1.0) {
                mismatches += y != p;
            } else if (w == 0.0) {
                mismatches += out.ch[c][n] != static_cast<float>(f * x);
            } else {
                // p is the twin's float output; the effect mixes the double: a float rounding apart.
                const double deviation = std::abs(y - ((1.0 - w) * f * x + w * p));
                largestDeviation = std::max(largestDeviation, deviation);
                mismatches += deviation > 1e-6;
            }
        }
    }
    MESSAGE("g moved " << startDb << " -> " << previousDb << " dB; largest step " << largestStep * kRate << " dB/s");
    CHECK(std::abs(previousDb - startDb) > 0.1);  // g moved during the toggling
    CHECK(largestStep <= 1.0 / kRate + 1e-9);
    CHECK(largestStep > 0.5 / kRate);  // the slew limit was what bounded it
    CHECK(mismatches == 0);
    CHECK(largestDeviation <= 1e-6);
}

TEST_CASE("level match: switching it off with NR out ramps to exactly unity in 20 ms") {
    Audio in;
    appendSine(in, -30.0, 7000.0, 6.0);
    Audio out = in;
    ATypeEncoderEffect e;
    prepare(e, 2);
    run(e, out, 0, 4 * kSecond, 64);
    setPlain(e, acfx::kATypeBypass, 1.0f);
    run(e, out, 4 * kSecond, 5 * kSecond, 64);
    const double before = e.levelMatchDb();
    REQUIRE(std::abs(before) > 1.0);
    setPlain(e, acfx::kATypeLevelMatch, 0.0f);
    run(e, out, 5 * kSecond, 5 * kSecond + 512, 64);
    const double midway = e.levelMatchDb();
    CHECK(std::abs(midway) > 0.0);
    CHECK(std::abs(midway) < std::abs(before));
    const int settled = 5 * kSecond + kTransition + 64;
    run(e, out, 5 * kSecond + 512, in.samples(), 64);
    CHECK(e.levelMatchDb() == 0.0);
    CHECK(Access::matchFactor(e) == 1.0);
    CHECK(sameBits(in, out, settled));
}

TEST_CASE("level match: switching it on starts from the measured gap") {
    Audio in = program(2);
    Audio out = in;
    ATypeEncoderEffect e;
    setPlain(e, acfx::kATypeLevelMatch, 0.0f);
    prepare(e, 2);
    run(e, out, 0, 6 * kSecond, 512);
    REQUIRE(e.levelMatchDb() == 0.0);
    REQUIRE(std::abs(Access::levelMatch(e).targetDb()) > 1.0);
    setPlain(e, acfx::kATypeLevelMatch, 1.0f);
    setPlain(e, acfx::kATypeBypass, 1.0f);
    run(e, out, 6 * kSecond, 6 * kSecond + 1200, 64);  // 25 ms
    CHECK(std::abs(e.levelMatchDb() - Access::levelMatch(e).targetDb()) <= 0.1);
}

TEST_CASE("level match: a failed channel with NR out outputs (1 - wet)*f*x and no NaN") {
    eng::RealtimeNewtonOptions cap;
    cap.maxIterations = 1;
    cap.rescueMaxIterations = 1;
    ATypeEncoderEffect e;
    e.setEngineOptions(cap);
    e.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    prepare(e, 1);
    Audio in;
    in.channels = 1;
    appendSine(in, -40.0, 7000.0, 1.0);
    const int burstFrom = in.samples();
    appendSine(in, -1.0, 5000.0, 0.1);
    Audio out = in;
    // The capped engine fails at the first sample of every block: the encoded signal is never
    // measured, so the tracker holds at 0 dB, finite (the silenced wet side does not poison it).
    run(e, out, 0, burstFrom, 512);
    REQUIRE(e.status().failures > 0);
    CHECK(Access::levelMatch(e).targetDb() == 0.0);
    CHECK(e.levelMatchDb() == 0.0);
    // The tracker seeded through the test seam with a 6 dB gap, so that f != 1 when it fails.
    fx::LevelMatch& tracker = Access::levelMatch(e);
    for (int n = 0; n < 4 * kSecond; ++n) {
        const double d = 0.01 * std::sin(2.0 * kPi * 1000.0 * n / kRate);
        tracker.measure(0, d, 2.0 * d);
        tracker.endSample(false);
    }
    REQUIRE(tracker.gainDb() > 5.5);
    setPlain(e, acfx::kATypeBypass, 1.0f);
    int failedSamples = 0, mismatches = 0, crossfading = 0;
    bool finite = true;
    std::int64_t failures = e.status().failures;
    for (int i = burstFrom; i < in.samples(); ++i) {
        run(e, out, i, i + 1, 1);  // one sample per block: each block restores, then fails again
        const std::size_t n = static_cast<std::size_t>(i);
        finite = finite && std::isfinite(out.ch[0][n]) && std::isfinite(Access::levelMatch(e).gainDb());
        if (e.status().failures == failures) continue;
        failures = e.status().failures;
        ++failedSamples;
        const double w = Access::wet(e), f = Access::matchFactor(e), x = in.ch[0][n];
        crossfading += w > 0.0 && w < 1.0;
        const double want = w == 0.0 ? f * x : (1.0 - w) * f * x;
        mismatches += out.ch[0][n] != static_cast<float>(want);
        mismatches += f == 1.0;  // a naive dry-only (1 - wet)·x would pass with f = 1
    }
    CHECK(failedSamples > 0);
    CHECK(crossfading > 0);
    CHECK(mismatches == 0);
    CHECK(finite);
}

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

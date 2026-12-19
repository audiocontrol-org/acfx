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
// Split for the 500-line gate: reset and prepare, presets, the reference status, the meter frame and
// allocation are in a-type-encoder-effect-level-match-lifecycle-test.cpp; the shared helpers in
// a-type-encoder-effect-level-match-support.h.
// Omits: the tracker's own laws (a-type-encoder-level-match-test.cpp); the plugin's parameter.

#include <doctest/doctest.h>

#include "core/a-type-encoder-effect-level-match-support.h"

using namespace a_type_level_match_test;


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

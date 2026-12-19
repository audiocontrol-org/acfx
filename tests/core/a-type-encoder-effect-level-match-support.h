// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-level-match-support.h: shared helpers for the A-type effect's Level match
// tests (a-type-encoder-effect-level-match-test.cpp and a-type-encoder-effect-level-match-lifecycle-
// test.cpp): the stereo/mono program, running an effect over it, bit comparison, the K-weighted
// short-term loudness and the NR-out convergence check.
#pragma once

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

namespace a_type_level_match_test {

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
inline void appendSine(Audio& a, double dbfsRms, double hz, double seconds) {
    const double peak = std::pow(10.0, dbfsRms / 20.0);
    const int n = static_cast<int>(std::lround(seconds * kRate));
    for (int i = 0; i < n; ++i) {
        const double s = std::sin(2.0 * kPi * hz * i / kRate);
        a.ch[0].push_back(static_cast<float>(peak * s));
        if (a.channels == 2) a.ch[1].push_back(static_cast<float>(peak * std::pow(10.0, -3.0 / 20.0) * s));
    }
}

inline Audio program(int channels) {
    Audio a;
    a.channels = channels;
    appendSine(a, -40.0, 1000.0, 5.0);
    appendSine(a, -30.0, 7000.0, 5.0);
    return a;
}

inline void setPlain(ATypeEncoderEffect& e, acfx::ATypeEncoderParam p, float plain) {
    e.setParameter(acfx::ParamId{p}, acfx::normalize(acfx::kATypeEncoderParams[p], plain));
}

inline void prepare(ATypeEncoderEffect& e, int channels) { e.prepare(acfx::ProcessContext{kRate, 512, channels}); }

// Samples [from, to) of `a` through `e` in blocks of `block` (the last one shorter).
inline void run(ATypeEncoderEffect& e, Audio& a, int from, int to, int block) {
    for (int at = from; at < to; at += block) {
        const int n = std::min(block, to - at);
        float* chans[2] = {a.ch[0].data() + at, a.channels == 2 ? a.ch[1].data() + at : nullptr};
        acfx::AudioBlock io(chans, a.channels, n);
        e.process(io);
    }
}

inline bool sameBits(const Audio& a, const Audio& b, int from = 0) {
    for (int c = 0; c < a.channels; ++c) {
        const std::size_t n = a.ch[static_cast<std::size_t>(c)].size() - static_cast<std::size_t>(from);
        if (std::memcmp(a.ch[static_cast<std::size_t>(c)].data() + from, b.ch[static_cast<std::size_t>(c)].data() + from,
                        n * sizeof(float)) != 0)
            return false;
    }
    return true;
}

// The K-weighted short-term loudness (Task 1's meter) of samples [from, from + 3 s).
inline double lufs(const Audio& a, int from) {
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
inline void checkConverges(int channels, bool rightSilent = false) {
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

}  // namespace a_type_level_match_test

// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-verification-test.cpp: the A-type encoder effect against the bare engine,
// across block sizes, and under forced failures (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 6; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §5, §6, §8).
//
// Models, each expectation from the plan:
//   - bit-identity: at reference positions, unlinked, nothing ramping, the effect's output equals
//     float(pin 4 / k) of the bare engine run on the effect's own input in volts, double(x)·k (the
//     Input gain is exactly 1), on the Task 0 inputs (the C3 ramp, 0.2 s of −20 dBV noise, the C6
//     step; a-type-encoder-engine-baseline.h, scaled to units by 1/k and rounded to float, as a
//     host would hand them over), at every supported rate (7), on both paths, for the
//     hardware-reference band set (Original encoder) and the default (Studio trick);
//   - block-size independence: block sizes 1, 32, 512 and 4096 give the same output bit for bit
//     on the C3 ramp, the eight C6 steps (the C6 fixture's from/to levels at 1 kHz; 0.1 s at the
//     first level, 0.2 s at the second, shortened from the scoring's 2 s and 4 s to keep the
//     test short; phase continuous) and 10 s of −20 dBV noise, at 44.1 and 96 kHz, default
//     configuration, automatic path;
//   - NaN (design §8): forced failures (a cap of 1 iteration and 1 rescue, the engine's cap tests'
//     setting) at every position of a 16-sample block (the loud burst delayed by 0 to 15 samples of
//     silence, so the failing sample moves through every position, asserted), mono and linked
//     stereo: no output sample is ever NaN or infinite, before, during or after the restore.
// Omits: transitions and allocation (a-type-encoder-effect-transitions-test.cpp); C1-C6 through
//   the effect (the scoring runner's --engine effect).

#include <doctest/doctest.h>

#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "support/a-type-encoder-engine-baseline.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
namespace eng = acfx::a_type_encoder;
namespace fx = acfx::a_type_encoder_effect;
namespace base = acfx::test_support::a_type_encoder_engine_baseline;

constexpr double kPi = 3.14159265358979323846;

bool sameBits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }

std::vector<float> toUnits(const std::vector<double>& volts, double k) {
    std::vector<float> x(volts.size());
    for (std::size_t i = 0; i < volts.size(); ++i) x[i] = static_cast<float>(volts[i] / k);
    return x;
}

void runMono(ATypeEncoderEffect& e, std::vector<float>& x, int block) {
    for (std::size_t at = 0; at < x.size(); at += static_cast<std::size_t>(block)) {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), x.size() - at));
        float* ch = x.data() + at;
        acfx::AudioBlock io(&ch, 1, n);
        e.process(io);
    }
}

void applyBands(ATypeEncoderEffect& e, const std::array<bool, 4>& bands) {
    fx::PlainValues v = fx::defaultValues();
    for (std::size_t b = 0; b < 4; ++b) v[acfx::kATypeBand1 + b] = bands[b] ? 1.0f : 0.0f;
    e.setPlainValues(v);
}

}  // namespace

TEST_SUITE("a-type-encoder effect verification") {

TEST_CASE("bit-identity: the effect at reference positions is float(pin 4 / k) of the bare engine") {
    const std::array<std::array<bool, 4>, 2> masks{{{true, true, true, true}, {false, false, true, true}}};
    for (double rate : ATypeEncoderEffect::kSupportedRatesHz) {
        for (bool vector : {false, true}) {
            if (vector && !eng::vectorPathAvailable()) continue;
            for (const std::array<bool, 4>& mask : masks) {
                for (base::BaselineInput input : {base::BaselineInput::c3Ramp, base::BaselineInput::noise, base::BaselineInput::c6Step}) {
                    CAPTURE(rate);
                    CAPTURE(vector);
                    CAPTURE(mask[0]);
                    CAPTURE(base::inputName(input));
                    ATypeEncoderEffect e;
                    e.setEnginePath(vector ? ATypeEncoderEffect::EnginePath::vector : ATypeEncoderEffect::EnginePath::scalar);
                    applyBands(e, mask);  // before prepare: prepared at it, nothing ramps
                    e.prepare(acfx::ProcessContext{rate, 512, 1});
                    REQUIRE(e.status().reference == mask[0]);
                    const double k = e.voltsPerUnit();
                    std::vector<float> x = toUnits(base::renderInput(input, rate), k);
                    const std::vector<float> in = x;
                    runMono(e, x, 512);
                    REQUIRE_FALSE(e.status().failed);
                    eng::RealtimeEncoder bare;
                    bare.prepare(rate, mask, base::liveLimiterTables(), base::liveStringTables(), eng::RealtimeNewtonOptions{},
                                 vector ? eng::RealtimeEnginePath::vector : eng::RealtimeEnginePath::scalar);
                    std::size_t first = in.size();
                    for (std::size_t n = 0; n < in.size(); ++n) {
                        const float want = static_cast<float>(bare.processSample(static_cast<double>(in[n]) * k).pin4 / k);
                        if (first == in.size() && !sameBits(x[n], want)) first = n;
                    }
                    CHECK_MESSAGE(first == in.size(), "first difference at sample " << first);
                }
            }
        }
    }
}

TEST_CASE("block-size independence: 1, 32, 512 and 4096 give the same output bit for bit") {
    const std::array<std::array<double, 2>, 8> steps{{{-50, -40}, {-40, -50}, {-50, -30}, {-30, -50}, {-50, -60}, {-60, -50}, {-50, -70}, {-70, -50}}};
    for (double rate : {44100.0, 96000.0}) {
        const double k = fx::voltsPerUnit(-18.0);
        std::vector<std::pair<std::string, std::vector<float>>> inputs;
        inputs.emplace_back("C3 ramp", toUnits(base::renderInput(base::BaselineInput::c3Ramp, rate), k));
        for (const auto& st : steps) {
            std::vector<double> v;
            const long n1 = std::lround(0.1 * rate), n = n1 + std::lround(0.2 * rate);
            for (long i = 0; i < n; ++i) {
                const double level = i < n1 ? st[0] : st[1];
                v.push_back(std::sqrt(2.0) * std::pow(10.0, level / 20.0) * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / rate));
            }
            inputs.emplace_back("C6 " + std::to_string(static_cast<int>(st[0])) + " to " + std::to_string(static_cast<int>(st[1])), toUnits(v, k));
        }
        inputs.emplace_back("10 s noise", toUnits(base::renderInput(base::BaselineInput::noise, rate, 10.0), k));
        for (const auto& [name, input] : inputs) {
            CAPTURE(rate);
            CAPTURE(name);
            std::vector<float> reference;
            for (int block : {1, 32, 512, 4096}) {
                ATypeEncoderEffect e;
                e.prepare(acfx::ProcessContext{rate, block, 1});
                std::vector<float> x = input;
                runMono(e, x, block);
                REQUIRE_FALSE(e.status().failed);
                if (reference.empty()) {
                    reference = x;
                    continue;
                }
                std::size_t first = x.size();
                for (std::size_t n = 0; n < x.size() && first == x.size(); ++n)
                    if (!sameBits(x[n], reference[n])) first = n;
                CHECK_MESSAGE(first == x.size(), "block " << block << ": first difference from block 1 at sample " << first);
            }
        }
    }
}

TEST_CASE("forced failures at every position of a block: never a NaN or infinity out") {
    constexpr int kBlock = 16;
    for (bool stereo : {false, true}) {
        std::set<std::int64_t> positions;
        for (int delay = 0; delay < kBlock; ++delay) {
            CAPTURE(stereo);
            CAPTURE(delay);
            ATypeEncoderEffect e;
            eng::RealtimeNewtonOptions cap;
            cap.maxIterations = 1;
            cap.rescueMaxIterations = 1;
            e.setEngineOptions(cap);
            e.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
            if (stereo) {
                fx::PlainValues v = fx::defaultValues();
                v[acfx::kATypeStereoLink] = 1.0f;
                e.setPlainValues(v);
            }
            const int channels = stereo ? 2 : 1;
            e.prepare(acfx::ProcessContext{48000.0, kBlock, channels});
            std::array<std::vector<float>, 2> x;
            for (int c = 0; c < channels; ++c) {
                x[static_cast<std::size_t>(c)].assign(4800, 0.0f);
                for (int n = delay; n < 4800; ++n)
                    x[static_cast<std::size_t>(c)][static_cast<std::size_t>(n)] =
                        static_cast<float>((c == 0 ? 0.9 : 0.3) * std::sin(2.0 * kPi * 5000.0 * (n - delay) / 48000.0));
            }
            bool finite = true;
            std::int64_t firstFailure = -1;
            for (int at = 0; at < 4800; at += kBlock) {
                float* chans[2] = {x[0].data() + at, stereo ? x[1].data() + at : nullptr};
                acfx::AudioBlock io(chans, channels, kBlock);
                const std::int64_t before = e.status().failures;
                e.process(io);
                if (before == 0 && e.status().failures > 0) {
                    // The failing sample (counted from prepare) and its position in the block; the
                    // failed channel is silent from it to the block's end.
                    const std::int64_t index = e.status().failure.sampleIndex;
                    REQUIRE(index >= at);
                    REQUIRE(index < at + kBlock);
                    firstFailure = index % kBlock;
                    const float* out = chans[e.status().failedChannel];
                    for (std::int64_t n = firstFailure; n < kBlock; ++n) CHECK(out[n] == 0.0f);
                }
                for (int c = 0; c < channels; ++c)
                    for (int n = 0; n < kBlock; ++n) finite = finite && std::isfinite(chans[c][n]);
            }
            REQUIRE(e.status().failures > 0);
            CHECK(e.status().resets > 0);
            CHECK(finite);
            positions.insert(firstFailure);
        }
        MESSAGE(std::string(stereo ? "linked stereo" : "mono") << ": the first failure fell at " << positions.size() << " distinct block positions");
        CHECK(positions.size() == static_cast<std::size_t>(kBlock));
    }
}

}  // TEST_SUITE

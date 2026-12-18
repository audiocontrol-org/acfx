// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-transitions-test.cpp: the A-type encoder effect's transitions, for clicks
// and for allocation (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 6; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §6, §8).
//
// Models, each expectation from the plan:
//   - no clicks (the bound approved by the operator with the plan, 2026-12-17): for each
//     transition, on a 1 kHz −20 dBV sine and on −20 dBV noise (both at pin 10 by the default
//     mapping), the largest |second difference| of the output over the transition window (20 ms
//     from the change) plus 20 ms after it is at most 2× the larger of the same measure over the
//     20 ms before the change and the 20 ms after that span; both channels, 48 kHz stereo,
//     256-sample blocks, 0.5 s of settling before the change. The transitions: Input 0 to +6 dB,
//     Output 0 to −6 dB, band 3 correction gain 0 to +6 dB, Amount 100 to 50 %, Reference −18 to
//     −24 dBFS, the band set studio trick to all four, timing 1× to 4×, link off to on (the right
//     channel 20 dB below the left, so the link acts), bypass off to on, and a preset recall
//     (Presence, from Input +6 dB, Amount 50 %, timing 2×, linked); and the reverse directions the
//     review ran: link on to off, bypass on to off, timing 4× to 0.25× and 1× to 0.25×, the band set
//     all four to the studio trick and the studio trick to none, Reference −18 to −30 dBFS, Input
//     +24 to −24 dB, and recalling Original encoder from linked;
//   - allocation (engine Task 8's sentinel): 0 heap allocations through setParameter, preset
//     recalls and process at every supported rate, mono and stereo, linked and not, across every
//     transition above, and, on an instance with a forced failure (a cap of 1 iteration and 1
//     rescue), across the failure and the restore at the next block.
// Omits: the engine's own allocation tests (a-type-encoder-realtime-no-allocation-test.cpp).

#include <doctest/doctest.h>

#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "effects/a-type-encoder/a-type-encoder-presets.h"
#include "support/allocation-sentinel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
using acfx::test::AllocationSentinel;
namespace fx = acfx::a_type_encoder_effect;

constexpr double kPi = 3.14159265358979323846;
constexpr int kBlock = 256;

void setPlain(ATypeEncoderEffect& e, acfx::ATypeEncoderParam p, float plain) {
    e.setParameter(acfx::ParamId{p}, acfx::normalize(acfx::kATypeEncoderParams[p], plain));
}

struct Transition {
    std::string name;
    std::function<void(ATypeEncoderEffect&)> before;  // applied before prepare (the starting state)
    std::function<void(ATypeEncoderEffect&)> change;  // applied at the change
};

std::vector<Transition> transitions() {
    using P = acfx::ATypeEncoderParam;
    const auto none = [](ATypeEncoderEffect&) {};
    const auto one = [](P p, float v) { return [p, v](ATypeEncoderEffect& e) { setPlain(e, p, v); }; };
    return {
        {"Input 0 to +6 dB", none, one(acfx::kATypeInput, 6.0f)},
        {"Output 0 to -6 dB", none, one(acfx::kATypeOutput, -6.0f)},
        {"band 3 gain 0 to +6 dB", none, one(acfx::kATypeBand3Gain, 6.0f)},
        {"Amount 100 to 50 %", none, one(acfx::kATypeAmount, 50.0f)},
        {"Reference -18 to -24 dBFS", none, one(acfx::kATypeReference, -24.0f)},
        {"band set studio trick to all four",
         none,
         [](ATypeEncoderEffect& e) {
             setPlain(e, acfx::kATypeBand1, 1.0f);
             setPlain(e, acfx::kATypeBand2, 1.0f);
         }},
        {"timing 1x to 4x", none, one(acfx::kATypeTiming, 4.0f)},
        {"link off to on", none, one(acfx::kATypeStereoLink, 1.0f)},
        {"bypass off to on", none, one(acfx::kATypeBypass, 1.0f)},
        {"preset recall: Presence",
         [](ATypeEncoderEffect& e) {
             setPlain(e, acfx::kATypeInput, 6.0f);
             setPlain(e, acfx::kATypeAmount, 50.0f);
             setPlain(e, acfx::kATypeTiming, 2.0f);
             setPlain(e, acfx::kATypeStereoLink, 1.0f);
         },
         [](ATypeEncoderEffect& e) { e.applyPreset(fx::kPresets[2]); }},
        // The reverse directions (review 2026-12-17).
        {"link on to off", one(acfx::kATypeStereoLink, 1.0f), one(acfx::kATypeStereoLink, 0.0f)},
        {"bypass on to off", one(acfx::kATypeBypass, 1.0f), one(acfx::kATypeBypass, 0.0f)},
        {"timing 4x to 0.25x", one(acfx::kATypeTiming, 4.0f), one(acfx::kATypeTiming, 0.25f)},
        {"timing 1x to 0.25x", none, one(acfx::kATypeTiming, 0.25f)},
        {"band set all four to studio trick",
         [](ATypeEncoderEffect& e) {
             setPlain(e, acfx::kATypeBand1, 1.0f);
             setPlain(e, acfx::kATypeBand2, 1.0f);
         },
         [](ATypeEncoderEffect& e) {
             setPlain(e, acfx::kATypeBand1, 0.0f);
             setPlain(e, acfx::kATypeBand2, 0.0f);
         }},
        {"band set studio trick to none",
         none,
         [](ATypeEncoderEffect& e) {
             setPlain(e, acfx::kATypeBand3, 0.0f);
             setPlain(e, acfx::kATypeBand4, 0.0f);
         }},
        {"Reference -18 to -30 dBFS", none, one(acfx::kATypeReference, -30.0f)},
        {"Input +24 to -24 dB", one(acfx::kATypeInput, 24.0f), one(acfx::kATypeInput, -24.0f)},
        {"preset recall: Original encoder, from linked", one(acfx::kATypeStereoLink, 1.0f),
         [](ATypeEncoderEffect& e) { e.applyPreset(fx::kPresets[0]); }},
    };
}

// The input in units for pin 10 at −20 dBV by the default mapping; the right channel 20 dB lower.
std::array<std::vector<float>, 2> stimulus(bool noise, double rate, int samples) {
    const double k = fx::voltsPerUnit(-18.0), rms = 0.1 / k;
    std::array<std::vector<float>, 2> x;
    std::uint64_t s = 0x9E3779B97F4A7C15ull;
    for (int n = 0; n < samples; ++n) {
        double v = 0.0;
        if (noise) {
            s ^= s << 13;
            s ^= s >> 7;
            s ^= s << 17;
            const double u = static_cast<double>(s >> 11) * (1.0 / 9007199254740992.0);
            v = rms * std::sqrt(3.0) * (2.0 * u - 1.0);
        } else {
            v = rms * std::sqrt(2.0) * std::sin(2.0 * kPi * 1000.0 * n / rate);
        }
        x[0].push_back(static_cast<float>(v));
        x[1].push_back(static_cast<float>(0.1 * v));
    }
    return x;
}

double maxSecondDifference(const std::vector<float>& y, std::size_t from, std::size_t to) {
    double m = 0.0;
    for (std::size_t n = std::max<std::size_t>(from, 2); n < to; ++n)
        m = std::max(m, std::fabs(static_cast<double>(y[n]) - 2.0 * y[n - 1] + static_cast<double>(y[n - 2])));
    return m;
}

}  // namespace

TEST_SUITE("a-type-encoder effect transitions") {

TEST_CASE("no clicks: every transition within 2x of the second difference before and after") {
    constexpr double kRate = 48000.0;
    const std::size_t w = static_cast<std::size_t>(std::lround(0.020 * kRate));
    const int changeBlock = static_cast<int>(std::lround(0.5 * kRate)) / kBlock;
    const std::size_t change = static_cast<std::size_t>(changeBlock * kBlock);
    const int total = static_cast<int>(change + 4 * w) + kBlock;
    for (const Transition& t : transitions()) {
        for (bool noise : {false, true}) {
            CAPTURE(t.name);
            CAPTURE(noise);
            ATypeEncoderEffect e;
            t.before(e);
            e.prepare(acfx::ProcessContext{kRate, kBlock, 2});
            std::array<std::vector<float>, 2> y = stimulus(noise, kRate, total);
            for (int blk = 0; (blk + 1) * kBlock <= total; ++blk) {
                if (blk == changeBlock) t.change(e);
                float* chans[2] = {y[0].data() + blk * kBlock, y[1].data() + blk * kBlock};
                acfx::AudioBlock io(chans, 2, kBlock);
                e.process(io);
            }
            REQUIRE_FALSE(e.status().failed);
            for (std::size_t c = 0; c < 2; ++c) {
                const double before = maxSecondDifference(y[c], change - w, change);
                const double during = maxSecondDifference(y[c], change, change + 2 * w);
                const double after = maxSecondDifference(y[c], change + 2 * w, change + 3 * w);
                const double ratio = during / std::max(before, after);
                MESSAGE(t.name << (noise ? ", noise" : ", sine") << ", channel " << c << ": during/max(before, after) = " << ratio);
                CHECK(ratio <= 2.0);
            }
        }
    }
}

TEST_CASE("no allocation through process at every rate, mono and stereo, linked or not, every transition and a failure") {
    std::vector<Transition> ts = transitions();
    for (double rate : ATypeEncoderEffect::kSupportedRatesHz) {
        for (int channels : {1, 2}) {
            for (bool linked : {false, true}) {
                if (linked && channels == 1) continue;
                CAPTURE(rate);
                CAPTURE(channels);
                CAPTURE(linked);
                ATypeEncoderEffect e, failing;
                acfx::a_type_encoder::RealtimeNewtonOptions cap;
                cap.maxIterations = 1;
                cap.rescueMaxIterations = 1;
                failing.setEngineOptions(cap);
                if (linked) {
                    setPlain(e, acfx::kATypeStereoLink, 1.0f);
                    setPlain(failing, acfx::kATypeStereoLink, 1.0f);
                }
                e.prepare(acfx::ProcessContext{rate, kBlock, channels});
                failing.prepare(acfx::ProcessContext{rate, kBlock, channels});
                const int perTransition = static_cast<int>(std::ceil(0.025 * rate / kBlock));
                const int blocks = perTransition * static_cast<int>(ts.size() + 1);
                std::array<std::vector<float>, 2> x = stimulus(false, rate, blocks * kBlock);
                std::array<std::vector<float>, 2> loud;
                for (int c = 0; c < 2; ++c) loud[static_cast<std::size_t>(c)].assign(4 * kBlock, 0.0f);
                for (int n = 0; n < 4 * kBlock; ++n) loud[0][static_cast<std::size_t>(n)] = loud[1][static_cast<std::size_t>(n)] =
                    static_cast<float>(0.9 * std::sin(2.0 * kPi * 5000.0 * n / rate));
                AllocationSentinel::reset();
                for (int blk = 0; blk < blocks; ++blk) {
                    if (blk % perTransition == 0 && blk / perTransition < static_cast<int>(ts.size())) {
                        const Transition& t = ts[static_cast<std::size_t>(blk / perTransition)];
                        t.before(e);
                        t.change(e);
                    }
                    float* chans[2] = {x[0].data() + blk * kBlock, x[1].data() + blk * kBlock};
                    acfx::AudioBlock io(chans, channels, kBlock);
                    e.process(io);
                }
                for (int blk = 0; blk < 4; ++blk) {
                    float* chans[2] = {loud[0].data() + blk * kBlock, loud[1].data() + blk * kBlock};
                    acfx::AudioBlock io(chans, channels, kBlock);
                    failing.process(io);
                }
                const std::size_t allocations = AllocationSentinel::allocations();
                CHECK(allocations == 0);
                CHECK(failing.status().failures > 0);
                CHECK(failing.status().resets > 0);
            }
        }
    }
}

}  // TEST_SUITE

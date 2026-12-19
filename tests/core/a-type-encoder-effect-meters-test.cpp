// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-meters-test.cpp: the A-type encoder effect's per-block meter feed and its
// clear-failure request (plugin panel plan
// docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 2).
//
// Models, each expectation from the plan:
//   - metering only reads: an effect drained after every block writes the same output, bit for bit,
//     as one never drained (the effect's existing goldens show the metering changed no output);
//   - one MeterFrame per block, carrying the block's sample count;
//   - levels, on the AES17 scale (a-type-encoder-calibration.h: a full-scale sine is 0 dBFS RMS, the
//     level 10·log10(2·sum/samples); ruling R3): a −20 dBFS RMS 1 kHz sine (peak 0.1) with Bypass on
//     and settled reads −20 dB (within 0.05 dB) in and out, its peak 0.1 (within 1e-4); the card level
//     (x·g_in) reads 6 dB above the input at Input +6 dB; stereo takes the louder channel; mono
//     fills its frames from channel 0 alone (ruling R2: the levels equal those computed from
//     channel 0's input and output);
//   - band compression (1 − the attenuator factor at the band's effective control voltage: its own,
//     or its linked one when that is higher, ruling R4): band 4 alone, a 10 kHz tone 40 dB below
//     Reference reads at most 0.5 and the tone 10 dB above reads more than 0.3 higher; a band that is
//     off reads exactly 0; linked (ruling R4), the factor is at the attenuator's effective control
//     voltage, so with a loud left and a quiet right channel the frame reads the loud channel's
//     compression, not the quiet channel's own; unlinked, the more compressed channel's;
//   - status bits: reference, failed and channelMismatch as EffectStatus has them after the block;
//     requestClearFailure clears the flag at the start of the next block (clearFailureRequested
//     true until then, ruling R1); a mismatched block pushes a flagged frame with no levels;
//   - a ring never drained drops what it cannot hold (2000 blocks: 2000 − 1024 dropped), and the
//     output is unchanged.
// Omits: allocation (a-type-encoder-no-allocation-test.cpp); the panel that drains the ring.

#include <doctest/doctest.h>

#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "effects/a-type-encoder/a-type-encoder-meters.h"
#include "effects/a-type-encoder/a-type-encoder-presets.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
namespace fx = acfx::a_type_encoder_effect;
namespace eng = acfx::a_type_encoder;

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

// A sine at `dbfsRms` dBFS RMS, AES17 (a-type-encoder-calibration.h): peak 10^(dBFS/20).
std::vector<float> sineRms(double dbfsRms, double hz, int samples) {
    const double a = std::pow(10.0, dbfsRms / 20.0);
    std::vector<float> x(static_cast<std::size_t>(samples));
    for (int n = 0; n < samples; ++n) x[static_cast<std::size_t>(n)] = static_cast<float>(a * std::sin(2.0 * kPi * hz * n / kRate));
    return x;
}

void setPlain(ATypeEncoderEffect& e, acfx::ATypeEncoderParam p, float plain) {
    e.setParameter(acfx::ParamId{p}, acfx::normalize(acfx::kATypeEncoderParams[p], plain));
}

// Every block of `l` (and `r` in stereo) through the effect; `afterBlock` after each.
template <class AfterBlock>
void runBlocks(ATypeEncoderEffect& e, std::vector<float>& l, std::vector<float>* r, int block, AfterBlock&& afterBlock) {
    for (std::size_t at = 0; at < l.size(); at += static_cast<std::size_t>(block)) {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), l.size() - at));
        float* chans[2] = {l.data() + at, r != nullptr ? r->data() + at : nullptr};
        acfx::AudioBlock io(chans, r != nullptr ? 2 : 1, n);
        e.process(io);
        afterBlock();
    }
}

std::vector<fx::MeterFrame> drainAll(ATypeEncoderEffect& e) {
    std::vector<fx::MeterFrame> frames;
    e.meterRing().drain([&](const fx::MeterFrame& f) { frames.push_back(f); });
    return frames;
}

// dBFS RMS, AES17 (a full-scale sine reads 0): 10·log10(2·sum/samples).
double levelDb(double sumSquares, int samples) { return 10.0 * std::log10(2.0 * sumSquares / samples); }

bool sameBits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// One block of 100 cycles of 1 kHz at 48 kHz, so the block's RMS is the sine's.
constexpr int kWholeCycles = 4800;

}  // namespace

TEST_SUITE("a-type-encoder effect meters") {

TEST_CASE("meters: output is bit-identical with metering") {
    ATypeEncoderEffect drained, undrained;
    for (ATypeEncoderEffect* e : {&drained, &undrained}) e->prepare(acfx::ProcessContext{kRate, 256, 1});
    std::vector<float> a = sineRms(-30.0, 1000.0, static_cast<int>(kRate)), b = a;
    runBlocks(drained, a, nullptr, 256, [&] { (void)drainAll(drained); });
    runBlocks(undrained, b, nullptr, 256, [] {});
    bool same = true;
    for (std::size_t n = 0; n < a.size(); ++n) same = same && sameBits(a[n], b[n]);
    CHECK(same);
}

TEST_CASE("meters: one frame per block with the block's sample count") {
    ATypeEncoderEffect e;
    e.prepare(acfx::ProcessContext{kRate, 64, 1});
    std::vector<float> x = sineRms(-30.0, 1000.0, 640);
    runBlocks(e, x, nullptr, 64, [] {});
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE(frames.size() == 10);
    for (const fx::MeterFrame& f : frames) CHECK(f.samples == 64);
}

TEST_CASE("meters: input and output levels") {
    ATypeEncoderEffect e;
    setPlain(e, acfx::kATypeBypass, 1.0f);  // before prepare: settled
    setPlain(e, acfx::kATypeLevelMatch, 0.0f);  // the output is the input (Level match would scale it)
    e.prepare(acfx::ProcessContext{kRate, kWholeCycles, 1});
    std::vector<float> x = sineRms(-20.0, 1000.0, 2 * kWholeCycles);
    runBlocks(e, x, nullptr, kWholeCycles, [] {});
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE(frames.size() == 2);
    const fx::MeterFrame& f = frames.back();
    CHECK(std::fabs(levelDb(f.inputSumSquares, f.samples) + 20.0) <= 0.05);
    CHECK(std::fabs(f.inputPeak - 0.1f) <= 1e-4f);
    CHECK(std::fabs(levelDb(f.outputSumSquares, f.samples) - levelDb(f.inputSumSquares, f.samples)) <= 0.05);
    CHECK(std::fabs(f.outputPeak - f.inputPeak) <= 1e-6f);
}

TEST_CASE("meters: card level follows Input gain") {
    ATypeEncoderEffect e;
    setPlain(e, acfx::kATypeInput, 6.0f);
    e.prepare(acfx::ProcessContext{kRate, kWholeCycles, 1});
    std::vector<float> x = sineRms(-30.0, 1000.0, kWholeCycles);
    runBlocks(e, x, nullptr, kWholeCycles, [] {});
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE(frames.size() == 1);
    const fx::MeterFrame& f = frames.back();
    CHECK(std::fabs(levelDb(f.cardSumSquares, f.samples) - levelDb(f.inputSumSquares, f.samples) - 6.0) <= 0.05);
}

TEST_CASE("meters: a quiet band reads low compression and a loud one high") {
    const auto band4After = [](double relativeToReferenceDb) {
        ATypeEncoderEffect e;
        e.applyPreset(fx::kPresets[3]);  // Air: band 4 alone
        e.prepare(acfx::ProcessContext{kRate, 480, 1});
        std::vector<float> x = sineRms(-18.0 + relativeToReferenceDb, 10000.0, static_cast<int>(0.5 * kRate));
        runBlocks(e, x, nullptr, 480, [] {});
        const std::vector<fx::MeterFrame> frames = drainAll(e);
        REQUIRE_FALSE(frames.empty());
        REQUIRE_FALSE(e.status().failed);
        MESSAGE("Reference " << relativeToReferenceDb << " dB: band 4 attenuator factor (unclamped) "
                             << e.engine(0).bandAttenuatorFactor(4));
        return frames.back().bandCompression[3];
    };
    const float quiet = band4After(-40.0), loud = band4After(10.0);
    MESSAGE("band 4 compression: quiet (Reference -40 dB) " << quiet << ", loud (Reference +10 dB) " << loud);
    CHECK(quiet <= 0.5f);
    CHECK(loud > quiet + 0.3f);
}

TEST_CASE("meters: linked, band compression is at the effective control voltage") {
    ATypeEncoderEffect e;
    e.applyPreset(fx::kPresets[3]);  // Air: band 4 alone
    setPlain(e, acfx::kATypeStereoLink, 1.0f);  // before prepare: settled
    e.prepare(acfx::ProcessContext{kRate, 480, 2});
    const int n = static_cast<int>(0.5 * kRate);
    std::vector<float> l = sineRms(-18.0 + 10.0, 10000.0, n), r = sineRms(-18.0 - 40.0, 10000.0, n);
    runBlocks(e, l, &r, 480, [] {});
    REQUIRE_FALSE(e.status().failed);
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE_FALSE(frames.empty());
    const float compression = frames.back().bandCompression[3];
    const auto& loud = e.engine(0).compressor(4);
    const auto& quiet = e.engine(1).compressor(4);
    const double loudOwn = 1.0 - loud.attenuatorFactor(loud.controlVolts());
    const double quietOwn = 1.0 - quiet.attenuatorFactor(quiet.controlVolts());
    const double factor0 = e.engine(0).bandAttenuatorFactor(4), factor1 = e.engine(1).bandAttenuatorFactor(4);
    MESSAGE("linked band 4: frame " << compression << ", loud channel's own " << loudOwn << ", quiet channel's own " << quietOwn);
    CHECK(compression == static_cast<float>(1.0 - std::min(factor0, factor1)));
    CHECK(static_cast<double>(compression) == doctest::Approx(loudOwn).epsilon(0.01));
    CHECK(quietOwn < 0.5);
}

TEST_CASE("meters: unlinked stereo takes the more compressed channel") {
    ATypeEncoderEffect e;
    e.applyPreset(fx::kPresets[3]);  // Air: band 4 alone
    setPlain(e, acfx::kATypeStereoLink, 0.0f);  // before prepare: settled
    e.prepare(acfx::ProcessContext{kRate, 480, 2});
    const int n = static_cast<int>(0.5 * kRate);
    std::vector<float> l = sineRms(-18.0 - 40.0, 10000.0, n), r = sineRms(-18.0 + 10.0, 10000.0, n);
    runBlocks(e, l, &r, 480, [] {});
    REQUIRE_FALSE(e.status().failed);
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE_FALSE(frames.empty());
    const double factor0 = e.engine(0).bandAttenuatorFactor(4), factor1 = e.engine(1).bandAttenuatorFactor(4);
    MESSAGE("unlinked band 4: frame " << frames.back().bandCompression[3] << ", factors " << factor0 << " and " << factor1);
    CHECK(factor1 < factor0);
    CHECK(frames.back().bandCompression[3] == static_cast<float>(1.0 - std::min(factor0, factor1)));
}

TEST_CASE("meters: a band that is off reads 0") {
    ATypeEncoderEffect e;  // the default preset: bands 3 and 4
    e.prepare(acfx::ProcessContext{kRate, 480, 1});
    std::vector<float> x = sineRms(-18.0, 1000.0, 4800);
    runBlocks(e, x, nullptr, 480, [] {});
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE(frames.size() == 10);
    for (const fx::MeterFrame& f : frames) {
        CHECK(f.bandCompression[0] == 0.0f);
        CHECK(f.bandCompression[1] == 0.0f);
        for (std::size_t b : {2u, 3u}) {  // on, a -18 dBFS 1 kHz sine may not compress them: finite, in range
            CHECK(std::isfinite(f.bandCompression[b]));
            CHECK(f.bandCompression[b] >= 0.0f);
            CHECK(f.bandCompression[b] <= 1.0f);
        }
    }
}

TEST_CASE("meters: stereo takes the louder channel") {
    ATypeEncoderEffect e;
    e.prepare(acfx::ProcessContext{kRate, kWholeCycles, 2});
    std::vector<float> l = sineRms(-20.0, 1000.0, kWholeCycles), r = sineRms(-40.0, 1000.0, kWholeCycles);
    runBlocks(e, l, &r, kWholeCycles, [] {});
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE(frames.size() == 1);
    CHECK(std::fabs(levelDb(frames[0].inputSumSquares, frames[0].samples) + 20.0) <= 0.05);
    CHECK(std::fabs(frames[0].inputPeak - 0.1f) <= 1e-4f);
}

TEST_CASE("meters: mono fills one channel only") {
    ATypeEncoderEffect e;
    e.prepare(acfx::ProcessContext{kRate, 100, 1});
    const std::vector<float> in = sineRms(-24.0, 1000.0, 300);
    std::vector<float> out = in;
    runBlocks(e, out, nullptr, 100, [] {});
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE(frames.size() == 3);
    for (std::size_t blk = 0; blk < frames.size(); ++blk) {
        CAPTURE(blk);
        double inSum = 0.0, outSum = 0.0;
        float inPeak = 0.0f, outPeak = 0.0f;
        for (std::size_t n = blk * 100; n < (blk + 1) * 100; ++n) {
            const double x = static_cast<double>(in[n]), y = static_cast<double>(out[n]);
            inSum += x * x;
            outSum += y * y;
            inPeak = std::max(inPeak, std::fabs(in[n]));
            outPeak = std::max(outPeak, std::fabs(out[n]));
        }
        const fx::MeterFrame& f = frames[blk];
        CHECK(f.samples == 100);
        CHECK(f.inputSumSquares == doctest::Approx(inSum).epsilon(1e-12));
        CHECK(f.outputSumSquares == doctest::Approx(outSum).epsilon(1e-12));
        CHECK(f.cardSumSquares == doctest::Approx(inSum).epsilon(1e-12));  // Input 0 dB
        CHECK(f.inputPeak == inPeak);
        CHECK(f.outputPeak == outPeak);
    }
}

TEST_CASE("meters: status bits match EffectStatus") {
    SUBCASE("reference at the Original-encoder preset") {
        ATypeEncoderEffect e;
        e.applyPreset(fx::kPresets[0]);
        e.prepare(acfx::ProcessContext{kRate, 256, 1});
        std::vector<float> x = sineRms(-30.0, 1000.0, 1024);
        runBlocks(e, x, nullptr, 256, [] {});
        const std::vector<fx::MeterFrame> frames = drainAll(e);
        REQUIRE_FALSE(frames.empty());
        CHECK(frames.back().reference);
        CHECK(frames.back().reference == e.status().reference);
        CHECK(frames.back().warning == e.status().realtime);
        CHECK_FALSE(frames.back().failed);
        CHECK_FALSE(frames.back().channelMismatch);
        CHECK(frames.back().failedChannel == -1);
    }
    SUBCASE("a forced failure, then a clear request") {
        ATypeEncoderEffect e;
        eng::RealtimeNewtonOptions cap;
        cap.maxIterations = 1;
        cap.rescueMaxIterations = 1;
        e.setEngineOptions(cap);
        e.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
        e.prepare(acfx::ProcessContext{kRate, 256, 1});
        std::vector<float> loud(256);
        for (int n = 0; n < 256; ++n) loud[static_cast<std::size_t>(n)] = static_cast<float>(0.9 * std::sin(2.0 * kPi * 5000.0 * n / kRate));
        runBlocks(e, loud, nullptr, 256, [] {});
        REQUIRE(e.status().failed);
        std::vector<fx::MeterFrame> frames = drainAll(e);
        REQUIRE(frames.size() == 1);
        CHECK(frames[0].failed);
        CHECK(frames[0].failedChannel == e.status().failedChannel);
        CHECK(frames[0].failedChannel == 0);  // mono: the one channel
        CHECK_FALSE(e.clearFailureRequested());
        e.requestClearFailure();
        CHECK(e.clearFailureRequested());
        CHECK(e.status().failed);  // nothing changes until the next block
        std::vector<float> silence(256, 0.0f);
        runBlocks(e, silence, nullptr, 256, [] {});
        CHECK_FALSE(e.clearFailureRequested());
        frames = drainAll(e);
        REQUIRE(frames.size() == 1);
        CHECK_FALSE(frames[0].failed);
        CHECK(frames[0].failedChannel == -1);
        CHECK_FALSE(e.status().failed);
    }
}

TEST_CASE("meters: a mismatched block pushes a flagged frame with no levels") {
    ATypeEncoderEffect e;
    e.prepare(acfx::ProcessContext{kRate, 64, 2});
    std::vector<float> x = sineRms(-20.0, 1000.0, 64);
    runBlocks(e, x, nullptr, 64, [] {});  // one channel into a stereo effect
    const std::vector<fx::MeterFrame> frames = drainAll(e);
    REQUIRE(frames.size() == 1);
    const fx::MeterFrame& f = frames[0];
    CHECK(f.channelMismatch);
    CHECK(f.samples == 64);
    CHECK(f.inputPeak == 0.0f);
    CHECK(f.inputSumSquares == 0.0);
    CHECK(f.outputPeak == 0.0f);
    CHECK(f.outputSumSquares == 0.0);
    CHECK(f.cardSumSquares == 0.0);
    for (float a : f.bandCompression) CHECK(a == 0.0f);
}

TEST_CASE("meters: a full ring drops without blocking") {
    constexpr int kBlocks = 2000, kSmall = 16;
    ATypeEncoderEffect full, drained;
    for (ATypeEncoderEffect* e : {&full, &drained}) e->prepare(acfx::ProcessContext{kRate, kSmall, 1});
    std::vector<float> a = sineRms(-24.0, 1000.0, kBlocks * kSmall), b = a;
    runBlocks(full, a, nullptr, kSmall, [] {});
    runBlocks(drained, b, nullptr, kSmall, [&] { (void)drainAll(drained); });
    CHECK(full.meterRing().dropped() == static_cast<std::uint64_t>(kBlocks) - fx::kMeterRingCapacity);
    CHECK(drained.meterRing().dropped() == 0);
    bool same = true;
    for (std::size_t n = 0; n < a.size(); ++n) same = same && sameBits(a[n], b[n]);
    CHECK(same);
}

}  // TEST_SUITE

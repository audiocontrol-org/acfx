// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-no-allocation-test.cpp: the A-type encoder lab's audio path allocates nothing
// and stays finite (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 15;
// repo standard: no heap allocation or locks in any per-sample path).
//
// Models: as compressor-no-allocation-test.cpp. Outside the measured region it builds the
//   LimiterTables, prepares three encoders (stock, studio trick, all off) and one band compressor
//   per band at 48 kHz, and sizes every input and output buffer. Inside it (the shared thread-local
//   AllocationSentinel, reset just before) every instance runs the same 1.25 s of input: 0.25 s each
//   of silence, a −60 dBV and a +9.5 dBV 1 kHz sine, a 1 kHz sine stepping from −50 to −30 dBV
//   halfway, and a +9.5 dBV 5 kHz burst for the first half followed by silence, whose release
//   takes Qn09 through cut-off (Vbe ≤ 0 from the committed solution: in every band compressor, and
//   in at least one band of each encoder with bands on). The count is
//   captured before any assertion. A fourth stock encoder runs the same input through process() in
//   64-sample blocks inside the region (equal to processSample(), checked after). Then: 0 allocations, every output finite (an off band's control
//   voltage is NaN by design and is excluded), every status clear.
//   The effect's meter feed (plugin panel plan docs/superpowers/plans/2026-12-18-a-type-encoder-
//   plugin-panel.md, Task 2): with its meter ring filled outside the region (1024 blocks, never
//   drained), one more block and one channel-mismatched block through process() inside it allocate
//   nothing, and both frames are dropped and counted. (The effect's process across rates,
//   transitions and a failure is checked in a-type-encoder-effect-transitions-test.cpp.)
// Omits: the cost per sample and the real-time target (≤ 50% of one core with a worst-case
//   single-sample check), which belong to the later reformulation (operator note); this test
//   checks safety only. Locks are not counted (the lab takes none; nothing here could observe
//   one).

#include <doctest/doctest.h>

#include "dsp/span.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "effects/a-type-encoder/a-type-encoder-meters.h"
#include "labs/a-type-encoder/band-compressor.h"
#include "labs/a-type-encoder/detector-circuit.h"
#include "labs/a-type-encoder/encoder.h"
#include "primitives/a-type-encoder/limiter-tables.h"
#include "support/allocation-sentinel.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;
using acfx::test::AllocationSentinel;
using Splitter = lab::DetectorLayout<lab::DriveNode::splitter>;

constexpr double kRateHz = 48000.0;
constexpr std::size_t kSegment = 12000;  // 0.25 s
constexpr std::size_t kSegments = 5;
constexpr std::size_t kSamples = kSegment * kSegments;
constexpr std::size_t kReleaseStart = 4 * kSegment + kSegment / 2;  // the 5 kHz burst's release
constexpr double kPi = 3.14159265358979323846;

double peakVolts(double dbv) {
    return std::sqrt(2.0) * std::pow(10.0, dbv / 20.0);
}

std::vector<double> stimulus() {
    std::vector<double> x(kSamples, 0.0);
    for (std::size_t n = 0; n < kSamples; ++n) {
        const std::size_t segment = n / kSegment, i = n % kSegment;
        const double t = static_cast<double>(n) / kRateHz;
        switch (segment) {
            case 0: x[n] = 0.0; break;
            case 1: x[n] = peakVolts(-60.0) * std::sin(2.0 * kPi * 1000.0 * t); break;
            case 2: x[n] = peakVolts(9.5) * std::sin(2.0 * kPi * 1000.0 * t); break;
            case 3: x[n] = peakVolts(i < kSegment / 2 ? -50.0 : -30.0) * std::sin(2.0 * kPi * 1000.0 * t); break;
            default: x[n] = i < kSegment / 2 ? peakVolts(9.5) * std::sin(2.0 * kPi * 5000.0 * t) : 0.0; break;
        }
    }
    return x;
}

struct EncoderRun {
    const char* name;
    std::array<bool, 4> bandsOn;
    lab::Encoder encoder;
    std::array<std::vector<double>, 7> out;  // tp33, pin 8, pin 4, control voltages 1-4
    std::array<double, 4> releaseVbeMin;
};

struct CompressorRun {
    lab::BandCompressor<lab::DetectorCircuit<lab::DriveNode::splitter>> compressor;
    std::array<std::vector<double>, 6> out;  // y, control voltage, tp67, tp66, tp65, line
    double releaseVbeMin;
};

}  // namespace

TEST_SUITE("a-type-encoder no allocation") {

TEST_CASE("the A-type encoder lab allocates nothing in its audio path, and every output is finite") {
    lab::LimiterTables tables;
    tables.build();
    const std::vector<double> x = stimulus();

    std::array<EncoderRun, 3> encoders{{
        {"stock", {true, true, true, true}, {}, {}, {}},
        {"studio trick", {false, false, true, true}, {}, {}, {}},
        {"all off", {false, false, false, false}, {}, {}, {}},
    }};
    for (EncoderRun& r : encoders) {
        r.encoder.prepare(kRateHz, r.bandsOn, tables, eng::kReferenceSolverTolerances);
        for (std::vector<double>& v : r.out) v.assign(kSamples, 0.0);
        r.releaseVbeMin.fill(HUGE_VAL);
    }
    // A fourth stock encoder runs the same input through process() in 48-sample blocks.
    lab::Encoder byBlock;
    byBlock.prepare(kRateHz, {true, true, true, true}, tables, eng::kReferenceSolverTolerances);
    std::array<std::vector<double>, 3> blockOut;  // tp33, pin 8, pin 4
    for (std::vector<double>& v : blockOut) v.assign(kSamples, 0.0);
    constexpr std::size_t kBlock = 48;
    static_assert(kSamples % kBlock == 0, "whole blocks");
    bool blocksAccepted = true;
    std::array<CompressorRun, 4> compressors{};
    for (std::size_t b = 0; b < 4; ++b) {
        compressors[b].compressor.prepare(static_cast<int>(b) + 1, kRateHz, tables, eng::kReferenceSolverTolerances);
        for (std::vector<double>& v : compressors[b].out) v.assign(kSamples, 0.0);
        compressors[b].releaseVbeMin = HUGE_VAL;
    }

    AllocationSentinel::reset();
    for (EncoderRun& r : encoders) {
        for (std::size_t n = 0; n < kSamples; ++n) {
            const lab::EncoderTaps t = r.encoder.processSample(x[n]);
            r.out[0][n] = t.tp33;
            r.out[1][n] = t.pin8;
            r.out[2][n] = t.pin4;
            for (int band = 1; band <= 4; ++band) {
                r.out[static_cast<std::size_t>(2 + band)][n] = r.encoder.controlVolts(band);
                if (n >= kReleaseStart && r.bandsOn[static_cast<std::size_t>(band - 1)]) {
                    const double vbe = r.encoder.compressor(band).detector().committedSolution()[Splitter::vbe];
                    double& least = r.releaseVbeMin[static_cast<std::size_t>(band - 1)];
                    least = vbe < least ? vbe : least;
                }
            }
        }
    }
    for (CompressorRun& c : compressors) {
        for (std::size_t n = 0; n < kSamples; ++n) {
            c.out[0][n] = c.compressor.step(x[n]);
            c.out[1][n] = c.compressor.controlVolts();
            const lab::DetectorSample& s = c.compressor.lastSample();
            c.out[2][n] = s.tp67;
            c.out[3][n] = s.tp66;
            c.out[4][n] = s.tp65;
            c.out[5][n] = s.line;
            if (n >= kReleaseStart) {
                const double vbe = c.compressor.detector().committedSolution()[Splitter::vbe];
                c.releaseVbeMin = vbe < c.releaseVbeMin ? vbe : c.releaseVbeMin;
            }
        }
    }
    for (std::size_t start = 0; start < kSamples; start += kBlock) {
        blocksAccepted = byBlock.process(acfx::span<const double>(x.data() + start, kBlock),
                                         acfx::span<double>(blockOut[0].data() + start, kBlock),
                                         acfx::span<double>(blockOut[1].data() + start, kBlock),
                                         acfx::span<double>(blockOut[2].data() + start, kBlock)) &&
                         blocksAccepted;
    }
    const std::size_t allocations = AllocationSentinel::allocations();

    CHECK(allocations == 0);
    CHECK(blocksAccepted);
    CHECK(byBlock.status().ok());
    for (std::size_t c = 0; c < 3; ++c) {
        std::size_t differing = 0;
        for (std::size_t n = 0; n < kSamples; ++n) differing += blockOut[c][n] == encoders[0].out[c][n] ? 0 : 1;
        CHECK(differing == 0);  // process() equals processSample(), so it is finite too
    }
    for (const EncoderRun& r : encoders) {
        const std::string name = r.name;
        CAPTURE(name);
        CHECK(r.encoder.status().ok());
        for (std::size_t c = 0; c < 7; ++c) {
            if (c >= 3 && !r.bandsOn[c - 3]) continue;  // an off band's control voltage is NaN by design
            CAPTURE(c);
            std::size_t nonFinite = 0;
            for (double v : r.out[c]) nonFinite += std::isfinite(v) ? 0 : 1;
            CHECK(nonFinite == 0);
        }
        double least = HUGE_VAL;
        for (std::size_t b = 0; b < 4; ++b) {
            if (!r.bandsOn[b]) continue;
            MESSAGE("encoder " << std::string(r.name) << ", band " << b + 1 << ": least Qn09 Vbe in the burst's release "
                               << r.releaseVbeMin[b] << " V");
            least = r.releaseVbeMin[b] < least ? r.releaseVbeMin[b] : least;
        }
        // Through the band filters the 5 kHz burst reaches bands 2 and 3 strongly enough for Qn09 to
        // cut off in at least one band of every encoder with a band on.
        if (r.bandsOn != std::array<bool, 4>{false, false, false, false}) CHECK(least <= 0.0);
    }
    for (std::size_t b = 0; b < 4; ++b) {
        const CompressorRun& c = compressors[b];
        CAPTURE(b + 1);
        CHECK(c.compressor.status().ok());
        for (std::size_t k = 0; k < 6; ++k) {
            CAPTURE(k);
            std::size_t nonFinite = 0;
            for (double v : c.out[k]) nonFinite += std::isfinite(v) ? 0 : 1;
            CHECK(nonFinite == 0);
        }
        MESSAGE("compressor band " << b + 1 << ": least Qn09 Vbe in the burst's release " << c.releaseVbeMin << " V");
        CHECK(c.releaseVbeMin <= 0.0);  // Qn09 cut off during the release
    }
}

TEST_CASE("the allocation sentinel counts an over-aligned allocation") {
    struct alignas(64) Wide {
        double v[8];
    };
    // Kept through a volatile pointer, so the compiler cannot elide the new/delete pair.
    static Wide* volatile kept = nullptr;
    AllocationSentinel::reset();
    kept = new Wide{};
    const std::size_t allocations = AllocationSentinel::allocations();
    delete kept;
    const std::size_t deallocations = AllocationSentinel::deallocations();
    CHECK(allocations == 1);
    CHECK(deallocations == 1);
}

TEST_CASE("the effect's process allocates nothing when its frame meets a full meter ring") {
    for (int channels : {1, 2}) {
        CAPTURE(channels);
        constexpr int kSmall = 16;
        const std::unique_ptr<acfx::ATypeEncoderEffect> e = std::make_unique<acfx::ATypeEncoderEffect>();
        e->prepare(acfx::ProcessContext{kRateHz, kSmall, channels});
        std::array<std::vector<float>, 2> x;
        for (std::vector<float>& c : x) {
            c.assign(kSmall, 0.0f);
            for (int n = 0; n < kSmall; ++n) c[static_cast<std::size_t>(n)] = static_cast<float>(0.1 * std::sin(2.0 * kPi * 1000.0 * n / kRateHz));
        }
        float* chans[2] = {x[0].data(), x[1].data()};
        // Outside the measured region: fill the ring (never drained).
        for (std::size_t blk = 0; blk < acfx::a_type_encoder_effect::kMeterRingCapacity; ++blk) {
            acfx::AudioBlock io(chans, channels, kSmall);
            e->process(io);
        }
        REQUIRE(e->meterRing().dropped() == 0);
        AllocationSentinel::reset();
        {
            acfx::AudioBlock io(chans, channels, kSmall);
            e->process(io);
            acfx::AudioBlock wrong(chans, 3 - channels, kSmall);  // the channel-mismatch frame too
            e->process(wrong);
        }
        const std::size_t allocations = AllocationSentinel::allocations();
        CHECK(allocations == 0);
        CHECK(e->meterRing().dropped() == 2);
    }
}

}  // TEST_SUITE

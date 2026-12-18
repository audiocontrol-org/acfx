// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-realtime-no-allocation-test.cpp: the real-time engine's audio path allocates
// nothing (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 8; the
// lab's a-type-encoder-no-allocation-test.cpp extended to the engine; repo standard: no heap
// allocation or locks in any per-sample path).
//
// Models: on each engine path (scalar; the AVX2 four-band path where available, design §4a), at
//   every generated rate (44.1, 48, 64, 88.2, 96, 176.4, 192 and 320 kHz), four stock encoders
//   prepared outside the measured region: one with the engine's options; one with a cap of 1
//   Newton iteration and its rescue capped at 1 too (the forced cap failure, both failing); one
//   with the reduced solve capped at 1 and the rescue at its default, so that every sample that
//   needs more than one reduced iteration is rescued (design §4b); and one with every hook off its
//   reference position (core effect plan 2026-12-17, Task 3: band 2's output gain 0.5, Amount 0.7,
//   timing 2, every band linked at 4 V), its setters called again inside the region, then
//   restoreRest() after its run. Inside the region (the thread-local AllocationSentinel, reset
//   just before) all four run the same input through process() in blocks of 32: 40 ms each of
//   silence, a −60 dBV 1 kHz sine, a +9.5 dBV 5 kHz sine, the stress set's above-rail drive (+20
//   dBV at the rate's highest octave point), a +40 dBV burst at the same frequency (inside the
//   input range, design §5a, and loud enough that the strings reach beyond the tables), then
//   silence. The count is captured before any assertion. Then, per path:
//   - 0 allocations;
//   - the engine's encoder: status ok, every tap and control voltage finite;
//   - the out-of-range string path (the exact law beyond ±700 V) ran: its count, summed over the
//     rates, is above 0 (printed per rate);
//   - the capped encoder: notConverged (decision 7), every tap finite before the failure's sample
//     and quiet NaN from it on;
//   - the rescued encoder: status ok, every tap finite, its rescues counted (above 0);
//   - the hooked encoder: status ok before the restore, every tap finite; ok after it.
//   Without the vector path the vector half is skipped, saying so.
// Omits: locks (the engine takes none; nothing here could observe one); timing (Task 7).
// Reference: core/primitives/a-type-encoder/realtime-encoder.h, realtime-vector-newton.h.

#include <doctest/doctest.h>

#include "dsp/span.h"
#include "primitives/a-type-encoder/realtime-encoder.h"
#include "support/a-type-encoder-comparison-set.h"
#include "support/allocation-sentinel.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

namespace lab = acfx::a_type_encoder;
namespace cmp = acfx::test_support::a_type_encoder_comparison;
using acfx::test::AllocationSentinel;

constexpr std::array<double, 8> kRatesHz{44100.0, 48000.0, 64000.0, 88200.0, 96000.0, 176400.0, 192000.0, 320000.0};
constexpr std::size_t kBlock = 32;

struct RateRun {
    double rate = 0.0;
    std::vector<double> pin10;
    lab::RealtimeEncoder engine, capped, rescued, hooked;
    std::array<std::vector<double>, 3> engineTaps, cappedTaps, rescuedTaps, hookedTaps;
    bool hooksAccepted = true, hookedOk = false, restoredOk = false;
    std::array<double, 4> lastControl{};
    bool accepted = true;
};

std::vector<double> stimulus(double rate) {
    const double loud = cmp::octavePoints(rate).back();
    return cmp::render({{0.04, std::nan(""), 1000.0},
                        {0.04, -60.0, 1000.0},
                        {0.04, 9.5, 5000.0},
                        {0.04, 20.0, loud},
                        {0.04, 40.0, loud},
                        {0.04, std::nan(""), loud}},
                       rate);
}

void runBlocks(lab::RealtimeEncoder& enc, const std::vector<double>& x, std::array<std::vector<double>, 3>& taps, bool& accepted) {
    for (std::size_t at = 0; at < x.size(); at += kBlock) {
        const std::size_t len = x.size() - at < kBlock ? x.size() - at : kBlock;
        accepted = enc.process(acfx::span<const double>(x.data() + at, len), acfx::span<double>(taps[0].data() + at, len),
                               acfx::span<double>(taps[1].data() + at, len), acfx::span<double>(taps[2].data() + at, len)) &&
                   accepted;
    }
}

// Every hook off its reference position; whether each setter accepted.
bool setHooksOffReference(lab::RealtimeEncoder& enc) noexcept {
    bool ok = enc.setBandOutputGain(2, 0.5) && enc.setAmount(0.7) && enc.setTimingFactor(2.0);
    for (int band = 1; band <= 4; ++band) ok = enc.setLinkedControlVolts(band, 4.0) && ok;
    return ok;
}

void checkPath(lab::RealtimeEnginePath path, const char* name) {
    lab::LimiterTables limiter;
    limiter.build();
    lab::StringTables strings;
    strings.build();
    lab::RealtimeNewtonOptions cap;
    cap.maxIterations = 1;
    cap.rescueMaxIterations = 1;
    lab::RealtimeNewtonOptions rescue;
    rescue.maxIterations = 1;
    std::array<RateRun, kRatesHz.size()> runs;
    for (std::size_t i = 0; i < runs.size(); ++i) {
        RateRun& r = runs[i];
        r.rate = kRatesHz[i];
        r.pin10 = stimulus(r.rate);
        r.engine.prepare(r.rate, cmp::kStock, limiter, strings, lab::RealtimeNewtonOptions{}, path);
        r.capped.prepare(r.rate, cmp::kStock, limiter, strings, cap, path);
        r.rescued.prepare(r.rate, cmp::kStock, limiter, strings, rescue, path);
        r.hooked.prepare(r.rate, cmp::kStock, limiter, strings, lab::RealtimeNewtonOptions{}, path);
        r.hooksAccepted = setHooksOffReference(r.hooked);
        for (std::size_t c = 0; c < 3; ++c) {
            r.engineTaps[c].assign(r.pin10.size(), 0.0);
            r.cappedTaps[c].assign(r.pin10.size(), 0.0);
            r.rescuedTaps[c].assign(r.pin10.size(), 0.0);
            r.hookedTaps[c].assign(r.pin10.size(), 0.0);
        }
    }

    AllocationSentinel::reset();
    for (RateRun& r : runs) {
        runBlocks(r.engine, r.pin10, r.engineTaps, r.accepted);
        runBlocks(r.capped, r.pin10, r.cappedTaps, r.accepted);
        runBlocks(r.rescued, r.pin10, r.rescuedTaps, r.accepted);
        r.hooksAccepted = setHooksOffReference(r.hooked) && r.hooksAccepted;
        runBlocks(r.hooked, r.pin10, r.hookedTaps, r.accepted);
        r.hookedOk = r.hooked.status().ok();
        r.hooked.restoreRest();
        r.restoredOk = r.hooked.status().ok();
        for (int band = 1; band <= 4; ++band) r.lastControl[static_cast<std::size_t>(band - 1)] = r.engine.controlVolts(band);
    }
    const std::size_t allocations = AllocationSentinel::allocations();

    CAPTURE(name);
    CHECK(allocations == 0);
    long outOfRange = 0;
    for (const RateRun& r : runs) {
        CAPTURE(r.rate);
        CHECK(r.accepted);
        CHECK(r.engine.vectorPath() == (path == lab::RealtimeEnginePath::vector));
        CHECK(r.engine.status().ok());
        long here = 0;
        for (int band = 1; band <= 4; ++band) here += r.engine.compressor(band).stats().outOfTableEvaluations;
        outOfRange += here;
        std::size_t nonFinite = 0;
        for (const std::vector<double>& v : r.engineTaps)
            for (double s : v) nonFinite += std::isfinite(s) ? 0 : 1;
        for (double c : r.lastControl) nonFinite += std::isfinite(c) ? 0 : 1;
        CHECK(nonFinite == 0);
        const lab::SolveStatus& failed = r.capped.status().first;
        CHECK(failed.failure == lab::SolveFailure::notConverged);
        const std::size_t at = static_cast<std::size_t>(failed.sampleIndex);
        std::size_t wrongBefore = 0, wrongAfter = 0;
        for (const std::vector<double>& v : r.cappedTaps) {
            for (std::size_t n = 0; n < v.size(); ++n) {
                if (n < at) wrongBefore += std::isfinite(v[n]) ? 0 : 1;
                else wrongAfter += std::isnan(v[n]) ? 0 : 1;
            }
        }
        CHECK(at > 0);
        CHECK(at < r.pin10.size());
        CHECK(wrongBefore == 0);
        CHECK(wrongAfter == 0);
        CHECK(r.rescued.status().ok());
        std::size_t rescuedNonFinite = 0;
        for (const std::vector<double>& v : r.rescuedTaps)
            for (double s : v) rescuedNonFinite += std::isfinite(s) ? 0 : 1;
        CHECK(rescuedNonFinite == 0);
        std::int64_t rescues = 0;
        for (int band = 1; band <= 4; ++band) rescues += r.rescued.compressor(band).stats().rescues;
        CHECK(rescues > 0);
        CHECK(r.hooksAccepted);
        CHECK(r.hookedOk);
        CHECK(r.restoredOk);
        std::size_t hookedNonFinite = 0;
        for (const std::vector<double>& v : r.hookedTaps)
            for (double s : v) hookedNonFinite += std::isfinite(s) ? 0 : 1;
        CHECK(hookedNonFinite == 0);
        std::printf("%s path, %.1f kHz: the reduced solve capped at 1, %lld samples rescued\n", name, r.rate / 1000.0,
                    static_cast<long long>(rescues));
        std::printf("%s path, %.1f kHz: %zu samples, %ld out-of-range string evaluations; the capped encoder failed at "
                    "sample %zu (band %d)\n",
                    name, r.rate / 1000.0, r.pin10.size(), here, at, failed.band);
    }
    CHECK(outOfRange > 0);
}

}  // namespace

TEST_SUITE("a-type-encoder real-time no allocation") {

TEST_CASE("the real-time engine allocates nothing on the scalar path, at every rate") {
    checkPath(lab::RealtimeEnginePath::scalar, "scalar");
}

TEST_CASE("the real-time engine allocates nothing on the vector path, at every rate") {
    if (!lab::vectorPathAvailable()) {
        std::printf("SKIPPED: the AVX2 four-band path is not available here (no AVX2 and FMA, or not x86 GCC/Clang)\n");
        return;
    }
    checkPath(lab::RealtimeEnginePath::vector, "vector");
}

}  // TEST_SUITE

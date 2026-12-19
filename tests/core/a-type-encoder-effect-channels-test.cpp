// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-effect-channels-test.cpp: the A-type encoder effect's channels, stereo link and
// failure handling (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §7, §8, R7).
//
// Models, each expectation from the design:
//   - independent stereo: each channel is a mono effect, bit for bit;
//   - linked (R7): each channel's band n takes max(Vc_own, Vc_other) with Vc_other the other
//     channel's committed control voltage of the previous sample. The hand run: two bare engines,
//     per sample each one's links set from the other's running control voltages after the previous
//     sample, then both processed; the effect's output equals float(pin 4 / k) of that run, bit for
//     bit (L: a −10 dBV-equivalent 1 kHz sine, R: −40, so the link acts on R). Linked from
//     prepare, and switched on at the first block: then over the 20 ms crossfade (960 samples at
//     48 kHz) the j-th sample's link input is Vc_own,prev + (j/960)·(Vc_other − Vc_own,prev), and
//     Vc_other from j = 960;
//   - failure (§8; forced through the engine options, a cap of 1 iteration and 1 rescue, as the
//     engine's cap tests do): the failing channel's output is 0 from the failing sample to the end
//     of the block; the flag holds the engine's SolveStatus and the channel; at the next block the
//     channel is restored (one reset per failed channel) and runs; no output sample is ever NaN or
//     infinite; linked, both channels are restored; clearFailure clears the flag;
//   - linked, only one channel failing (the left driven hard, the right silent): at the next block
//     both are restored (failures 1, resets 2), and the next block's output equals a freshly
//     prepared linked effect's on the same input, bit for bit (review I2);
//   - the timing factor reaches the engine at the block boundary: Detector timing set to 2× before
//     the second block gives the output of a bare engine with setTimingFactor(2) at that sample, bit
//     for bit (review I3);
//   - a failure while bypassed (operator, 2026-12-17): with bypass fully on, the output is the dry
//     input bit for bit whatever the engine does, and the failure is still flagged, counted and
//     restored;
//   - float I/O and subnormals: a-type-encoder-effect-subnormal-test.cpp.
// Omits: presets (Task 5); transitions' clicks and allocation (Task 6).

#include <doctest/doctest.h>

#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "support/a-type-encoder-engine-baseline.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

using acfx::ATypeEncoderEffect;
namespace eng = acfx::a_type_encoder;
namespace base = acfx::test_support::a_type_encoder_engine_baseline;

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

std::vector<float> sine(double amplitude, double hz, int samples, int offset = 0) {
    std::vector<float> x(static_cast<std::size_t>(samples));
    for (int n = 0; n < samples; ++n)
        x[static_cast<std::size_t>(n)] = static_cast<float>(amplitude * std::sin(2.0 * kPi * hz * (n + offset) / kRate));
    return x;
}

void runStereo(ATypeEncoderEffect& fx, std::vector<float>& l, std::vector<float>& r, int block) {
    for (std::size_t at = 0; at < l.size(); at += static_cast<std::size_t>(block)) {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), l.size() - at));
        float* chans[2] = {l.data() + at, r.data() + at};
        acfx::AudioBlock io(chans, 2, n);
        fx.process(io);
    }
}

void runMono(ATypeEncoderEffect& fx, std::vector<float>& x, int block) {
    for (std::size_t at = 0; at < x.size(); at += static_cast<std::size_t>(block)) {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), x.size() - at));
        float* ch = x.data() + at;
        acfx::AudioBlock io(&ch, 1, n);
        fx.process(io);
    }
}

void setPlain(ATypeEncoderEffect& fx, acfx::ATypeEncoderParam p, float plain) {
    fx.setParameter(acfx::ParamId{p}, acfx::normalize(acfx::kATypeEncoderParams[p], plain));
}

bool sameBits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }

}  // namespace

TEST_SUITE("a-type-encoder effect channels") {

TEST_CASE("independent stereo: each channel is a mono effect, bit for bit") {
    ATypeEncoderEffect stereo, mono;
    stereo.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    mono.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    stereo.prepare(acfx::ProcessContext{kRate, 512, 2});
    mono.prepare(acfx::ProcessContext{kRate, 512, 1});
    std::vector<float> l = sine(0.5, 1000.0, 9600), r = sine(0.05, 3000.0, 9600), m = r;
    runStereo(stereo, l, r, 512);
    runMono(mono, m, 512);
    bool same = true;
    for (std::size_t n = 0; n < m.size(); ++n) same = same && sameBits(r[n], m[n]);
    CHECK(same);
}

TEST_CASE("linked: the one-sample lag, exactly as the hand run with two engines") {
    for (bool vector : {false, true})
    for (bool crossfade : {false, true}) {
        if (vector && !eng::vectorPathAvailable()) continue;
        CAPTURE(vector);
        CAPTURE(crossfade);
        ATypeEncoderEffect fx;
        fx.setEnginePath(vector ? ATypeEncoderEffect::EnginePath::vector : ATypeEncoderEffect::EnginePath::scalar);
        if (!crossfade) setPlain(fx, acfx::kATypeStereoLink, 1.0f);
        fx.prepare(acfx::ProcessContext{kRate, 512, 2});
        if (crossfade) setPlain(fx, acfx::kATypeStereoLink, 1.0f);
        const double k = fx.voltsPerUnit();
        const double lAmp = std::sqrt(2.0) * std::pow(10.0, -10.0 / 20.0) / k, rAmp = std::sqrt(2.0) * std::pow(10.0, -40.0 / 20.0) / k;
        std::vector<float> l = sine(lAmp, 1000.0, 9600), r = sine(rAmp, 1000.0, 9600);
        const std::vector<float> lIn = l, rIn = r;
        runStereo(fx, l, r, 512);
        REQUIRE_FALSE(fx.status().failed);
        std::array<eng::RealtimeEncoder, 2> e;
        for (eng::RealtimeEncoder& x : e)
            x.prepare(kRate, {false, false, true, true}, base::liveLimiterTables(), base::liveStringTables(), eng::RealtimeNewtonOptions{},
                      vector ? eng::RealtimeEnginePath::vector : eng::RealtimeEnginePath::scalar);
        std::array<std::array<double, 4>, 2> last{};
        for (std::size_t c = 0; c < 2; ++c)
            for (int b = 1; b <= 4; ++b) last[c][static_cast<std::size_t>(b - 1)] = e[c].bandControlVolts(b);
        bool same = true, linkActed = false;
        for (std::size_t n = 0; n < lIn.size(); ++n) {
            const float in[2] = {lIn[n], rIn[n]}, got[2] = {l[n], r[n]};
            const double a = crossfade && n + 1 < 960 ? static_cast<double>(n + 1) / 960.0 : 1.0;
            for (std::size_t c = 0; c < 2; ++c) {
                for (std::size_t b = 0; b < 4; ++b) {
                    const double v = a == 1.0 ? last[1 - c][b] : last[c][b] + a * (last[1 - c][b] - last[c][b]);
                    REQUIRE(e[c].setLinkedControlVolts(static_cast<int>(b) + 1, v));
                }
                const eng::EncoderTaps t = e[c].processSample(static_cast<double>(in[c]) * k);
                same = same && sameBits(got[c], static_cast<float>(t.pin4 / k));
            }
            for (std::size_t c = 0; c < 2; ++c)
                for (int b = 1; b <= 4; ++b) last[c][static_cast<std::size_t>(b - 1)] = e[c].bandControlVolts(b);
            linkActed = linkActed || last[0][2] > last[1][2] + 0.1;
        }
        CHECK(linkActed);
        CHECK(same);
    }
}

TEST_CASE("a forced failure: silence to the block's end, the flag, a restore at the next block, never a NaN") {
    for (bool linked : {false, true}) {
        CAPTURE(linked);
        ATypeEncoderEffect fx;
        eng::RealtimeNewtonOptions cap;
        cap.maxIterations = 1;
        cap.rescueMaxIterations = 1;
        fx.setEngineOptions(cap);
        fx.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
        fx.prepare(acfx::ProcessContext{kRate, 256, 2});
        if (linked) setPlain(fx, acfx::kATypeStereoLink, 1.0f);
        std::vector<float> l = sine(0.9, 5000.0, 256), r = sine(0.001, 1000.0, 256);
        runStereo(fx, l, r, 256);
        const ATypeEncoderEffect::Status s = fx.status();  // a copy: the status changes with the next block
        REQUIRE(s.failed);
        CHECK(s.failures >= 1);
        CHECK(s.failure.failure == eng::SolveFailure::notConverged);
        const int ch = s.failedChannel;
        REQUIRE((ch == 0 || ch == 1));
        const std::vector<float>& failedOut = ch == 0 ? l : r;
        const std::size_t at = static_cast<std::size_t>(s.failure.sampleIndex);
        bool silentAfter = true, finite = true;
        for (std::size_t n = 0; n < failedOut.size(); ++n) {
            if (n >= at) silentAfter = silentAfter && failedOut[n] == 0.0f;
            finite = finite && std::isfinite(l[n]) && std::isfinite(r[n]);
        }
        CHECK(silentAfter);
        CHECK(finite);
        CHECK(s.resets == 0);
        std::vector<float> l2(256, 0.0f), r2(256, 0.0f);
        runStereo(fx, l2, r2, 256);
        // Unlinked, each failed channel is restored (both may fail under the cap); linked, both are.
        const std::int64_t failedChannels = s.failures;
        CHECK(fx.status().resets == (linked ? 2 : failedChannels));
        CHECK(fx.status().failed);  // sticky
        CHECK(fx.engine(ch).status().ok());
        fx.clearFailure();
        CHECK_FALSE(fx.status().failed);
        for (std::size_t n = 0; n < l2.size(); ++n) CHECK((std::isfinite(l2[n]) && std::isfinite(r2[n])));
    }
}

TEST_CASE("linked, one channel failing: both channels restored at the next block, as freshly prepared") {
    eng::RealtimeNewtonOptions cap;
    cap.maxIterations = 1;
    cap.rescueMaxIterations = 1;
    const auto make = [&](ATypeEncoderEffect& e) {
        e.setEngineOptions(cap);
        e.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
        setPlain(e, acfx::kATypeStereoLink, 1.0f);
        e.prepare(acfx::ProcessContext{kRate, 256, 2});
    };
    ATypeEncoderEffect fx, fresh;
    make(fx);
    make(fresh);
    std::vector<float> l = sine(0.9, 5000.0, 256), r(256, 0.0f);
    runStereo(fx, l, r, 256);
    REQUIRE(fx.status().failed);
    REQUIRE(fx.status().failures == 1);
    CHECK(fx.status().failedChannel == 0);
    std::vector<float> l2 = sine(0.001, 1000.0, 256), r2 = sine(0.002, 3000.0, 256);
    std::vector<float> l3 = l2, r3 = r2;
    runStereo(fx, l2, r2, 256);
    runStereo(fresh, l3, r3, 256);
    CHECK(fx.status().resets == 2);
    bool same = true;
    for (std::size_t n = 0; n < l2.size(); ++n) same = same && sameBits(l2[n], l3[n]) && sameBits(r2[n], r3[n]);
    CHECK(same);
}

TEST_CASE("the timing factor reaches the engine at the block boundary") {
    ATypeEncoderEffect fx;
    fx.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    fx.prepare(acfx::ProcessContext{kRate, 512, 1});
    const double k = fx.voltsPerUnit();
    std::vector<float> x = sine(0.3, 1000.0, 4096);
    const std::vector<float> in = x;
    for (std::size_t at = 0; at < x.size(); at += 512) {
        if (at == 512) setPlain(fx, acfx::kATypeTiming, 2.0f);
        float* ch = x.data() + at;
        acfx::AudioBlock io(&ch, 1, 512);
        fx.process(io);
    }
    REQUIRE(fx.configuration().timing == 2.0);
    eng::RealtimeEncoder bare;
    bare.prepare(kRate, {false, false, true, true}, base::liveLimiterTables(), base::liveStringTables(), eng::RealtimeNewtonOptions{},
                 eng::RealtimeEnginePath::scalar);
    std::size_t first = in.size();
    for (std::size_t n = 0; n < in.size(); ++n) {
        if (n == 512) REQUIRE(bare.setTimingFactor(2.0));
        const float want = static_cast<float>(bare.processSample(static_cast<double>(in[n]) * k).pin4 / k);
        if (first == in.size() && !sameBits(x[n], want)) first = n;
    }
    CHECK_MESSAGE(first == in.size(), "first difference at sample " << first);
}

TEST_CASE("a failure while bypassed: the dry input out, the failure flagged, counted and restored") {
    ATypeEncoderEffect fx;
    eng::RealtimeNewtonOptions cap;
    cap.maxIterations = 1;
    cap.rescueMaxIterations = 1;
    fx.setEngineOptions(cap);
    fx.setEnginePath(ATypeEncoderEffect::EnginePath::scalar);
    setPlain(fx, acfx::kATypeBypass, 1.0f);
    fx.prepare(acfx::ProcessContext{kRate, 256, 1});
    std::vector<float> x = sine(0.9, 5000.0, 1024);
    const std::vector<float> in = x;
    runMono(fx, x, 256);
    CHECK(fx.status().failed);
    CHECK(fx.status().failures >= 1);
    CHECK(fx.status().resets >= 1);
    bool dry = true;
    for (std::size_t n = 0; n < x.size(); ++n) dry = dry && sameBits(x[n], in[n]);
    CHECK(dry);
}

}  // TEST_SUITE

// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-host-parameters-test.cpp: the host-parameter path of the "acfx A-Type
// Encoder" plugin (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 9 review I4, M10). Each parameter is set as a host sets it (setValueNotifyingHost), a block
// is processed, and the effect's latched configuration (and its audio) must show it:
//   - the band switches, both ways (a choice's mapping);
//   - Output at −24 dB (the gain, and the level 24 dB lower, Input untouched);
//   - Detector timing at the normalized 0.75 (2×, log skew);
//   - Bypass: 20 ms after it is switched on the output is the input exactly;
//   - each push carries only what changed: an unchanged block pushes nothing.
// The expectations come from the design §4.1 table (ranges, skew) and §6 (20 ms transitions).

#include "a-type-encoder-plugin-test-support.h"

#include <cmath>

using namespace plugin_test;

namespace {

double rms(const juce::AudioBuffer<float>& b, int ch) {
    double sum = 0.0;
    for (int i = 0; i < b.getNumSamples(); ++i) sum += static_cast<double>(b.getSample(ch, i)) * b.getSample(ch, i);
    return std::sqrt(sum / b.getNumSamples());
}

}  // namespace

TEST_CASE("host parameters: the band switches reach the effect, both ways") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    runSine(*proc, 2, 1);
    {
        const auto& c = proc->effect().configuration();
        CHECK(c.bandsOn == std::array<bool, 4>{false, false, true, true});  // the defaults
    }
    setPlain(*proc, "Band 1", 1.0f);
    setPlain(*proc, "Band 3", 0.0f);
    runSine(*proc, 2, 1);
    {
        const auto& c = proc->effect().configuration();
        CHECK(c.bandsOn == std::array<bool, 4>{true, false, false, true});
    }
    setPlain(*proc, "Band 1", 0.0f);
    setPlain(*proc, "Band 2", 1.0f);
    runSine(*proc, 2, 1);
    CHECK(proc->effect().configuration().bandsOn == std::array<bool, 4>{false, true, false, true});
}

TEST_CASE("host parameters: Output at -24 dB lowers the level by 24 dB, Input untouched") {
    auto quiet = makePrepared(juce::AudioChannelSet::stereo());
    auto plain = makePrepared(juce::AudioChannelSet::stereo());
    parameterNamed(*quiet, "Output").setValueNotifyingHost(0.0f);  // the range's minimum
    const auto a = runSine(*quiet, 2, 20);                             // past the 20 ms ramp
    const auto b = runSine(*plain, 2, 20);
    const auto& c = quiet->effect().configuration();
    CHECK(c.outputGain == doctest::Approx(std::pow(10.0, -24.0 / 20.0)).epsilon(1e-6));
    CHECK(c.inputGain == 1.0);
    CHECK(20.0 * std::log10(rms(a, 0) / rms(b, 0)) == doctest::Approx(-24.0).epsilon(1e-4));
}

TEST_CASE("host parameters: Detector timing is log-skewed into the effect") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    parameterNamed(*proc, "Detector timing").setValueNotifyingHost(0.75f);  // 0.25 · 16^0.75 = 2
    runSine(*proc, 2, 1);
    CHECK(proc->effect().configuration().timing == doctest::Approx(2.0).epsilon(1e-6));
    CHECK(proc->effect().configuration().outputGain == 1.0);
}

TEST_CASE("host parameters: Bypass, 20 ms after it is switched on, passes the input exactly") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo(), 48000.0, 64);
    runSine(*proc, 2, 30, 64);
    proc->getBypassParameter()->setValueNotifyingHost(1.0f);
    juce::AudioBuffer<float> buffer(2, 64);
    juce::MidiBuffer midi;
    for (int k = 30; k < 60; ++k) {  // 30 blocks of 64: 40 ms
        fillSine(buffer, 48000.0, k * 64);
        juce::AudioBuffer<float> in(buffer);
        proc->processBlock(buffer, midi);
        if ((k - 30) * 64 >= 960) {  // 20 ms at 48 kHz
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 64; ++i) REQUIRE(buffer.getSample(ch, i) == in.getSample(ch, i));
        }
    }
    CHECK(proc->effect().configuration().bypass);
}

TEST_CASE("host parameters: only changed values are pushed, an unchanged block pushes nothing") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    runSine(*proc, 2, 1);
    CHECK(proc->lastParameterPushCount() == static_cast<int>(acfx::kATypeParamCount));  // every value, after prepare
    runSine(*proc, 2, 1);
    CHECK(proc->lastParameterPushCount() == 0);
    setPlain(*proc, "Amount", 50.0f);
    runSine(*proc, 2, 1);
    CHECK(proc->lastParameterPushCount() == 1);
    CHECK(proc->effect().configuration().amount == doctest::Approx(0.5).epsilon(1e-6));
    runSine(*proc, 2, 1);
    CHECK(proc->lastParameterPushCount() == 0);
}

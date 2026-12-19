// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-plugin-test-support.h: shared helpers of the A-Type Encoder plugin's tests
// (tests/adapters/plugin/a-type-encoder-plugin-tests.cmake). The processor is made through
// createPluginFilter(), as a host makes it, in the shared code; these translation units only call
// its members. effectReference runs the effect itself, in a library compiled with the shared
// code's flags (a-type-encoder-plugin-test-reference.cpp).

#include "plugin-processor.h"

#include <doctest/doctest.h>

#include <cmath>
#include <memory>
#include <vector>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace plugin_test {

using acfx::plugin::PluginProcessor;
using Channels = std::vector<std::vector<float>>;

// The effect's own output for `input` (one vector per channel), at the defaults, prepared at
// `rate` and run in blocks of `blockSize`.
Channels effectReference(const Channels& input, double rate, int blockSize);

inline std::unique_ptr<PluginProcessor> makeProcessor(const juce::AudioChannelSet& layout) {
    std::unique_ptr<juce::AudioProcessor> base(createPluginFilter());
    auto* raw = dynamic_cast<PluginProcessor*>(base.get());
    REQUIRE(raw != nullptr);
    base.release();
    std::unique_ptr<PluginProcessor> proc(raw);
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add(layout);
    l.outputBuses.add(layout);
    REQUIRE(proc->setBusesLayout(l));
    return proc;
}

inline std::unique_ptr<PluginProcessor> makePrepared(const juce::AudioChannelSet& layout, double rate = 48000.0,
                                                     int block = 512) {
    auto proc = makeProcessor(layout);
    proc->prepareToPlay(rate, block);
    REQUIRE(proc->prepareError().empty());
    return proc;
}

// An 850 Hz sine at −18 dBFS RMS, every channel, from sample `offset`.
inline void fillSine(juce::AudioBuffer<float>& b, double rate, int offset) {
    const double amp = std::pow(10.0, -18.0 / 20.0) * std::sqrt(2.0);
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample(ch, i, static_cast<float>(amp * std::sin(2.0 * M_PI * 850.0 * (offset + i) / rate)));
}

// Runs `blocks` blocks of the sine through the processor; returns the last block.
inline juce::AudioBuffer<float> runSine(PluginProcessor& proc, int channels, int blocks, int block = 512,
                                        double rate = 48000.0) {
    juce::AudioBuffer<float> buffer(channels, block);
    juce::MidiBuffer midi;
    for (int k = 0; k < blocks; ++k) {
        fillSine(buffer, rate, k * block);
        proc.processBlock(buffer, midi);
    }
    return buffer;
}

inline juce::AudioProcessorParameter& parameterNamed(PluginProcessor& proc, const char* name) {
    for (auto* p : proc.getParameters())
        if (p->getName(64) == juce::String(name)) return *p;
    FAIL("no parameter named " << name);
    return *proc.getParameters()[0];
}

// Sets a parameter through the host path (setValueNotifyingHost), by its plain value: a choice's
// index, or a continuous parameter's value in its units.
inline void setPlain(PluginProcessor& proc, const char* name, float plain) {
    auto& p = parameterNamed(proc, name);
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*>(&p)) {
        p.setValueNotifyingHost(c->convertTo0to1(plain));
    } else {
        p.setValueNotifyingHost(p.getValueForText(juce::String(plain)));
    }
}

}  // namespace plugin_test

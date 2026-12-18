// SPDX-License-Identifier: GPL-3.0-or-later
// plugin-test-main.cpp: the doctest entry point for the plugin tests
// (tests/adapters/plugin/a-type-encoder-plugin-tests.cmake). It initialises JUCE (the message
// manager the processor and its parameters expect) for the whole run.

#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <juce_events/juce_events.h>

int main(int argc, char** argv) {
    const juce::ScopedJuceInitialiser_GUI juce;
    doctest::Context context(argc, argv);
    return context.run();
}

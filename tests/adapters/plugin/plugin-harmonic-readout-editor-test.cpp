// SPDX-License-Identifier: GPL-3.0-or-later
// plugin-harmonic-readout-editor-test.cpp: the SVF and Modulated Delay plugins still open the
// harmonic readout editor (built once per plugin: tests/adapters/plugin/a-type-encoder-plugin-tests.cmake;
// plugin panel plan docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 4).
// They name no EDITOR_TYPE, so the build's editor selection point gives them its default.

#include <juce_audio_processors/juce_audio_processors.h>

#include <doctest/doctest.h>

#include <memory>

#include "plugin-editor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

TEST_CASE("opens the harmonic readout editor") {
    const std::unique_ptr<juce::AudioProcessor> proc(createPluginFilter());
    REQUIRE(proc->hasEditor());
    // As a host opens it (createEditor() is not public on juce::AudioProcessor).
    const std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditorIfNeeded());
    REQUIRE(editor != nullptr);
    CHECK(dynamic_cast<acfx::plugin::PluginEditor*>(editor.get()) != nullptr);
}

// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-editor-test.cpp: the "acfx A-Type Encoder" plugin opens its own editor
// (plugin panel plan docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 4):
// the build's editor selection point (acfx_add_effect_plugin EDITOR_TYPE / EDITOR_HEADER) names
// ATypeEncoderEditor for this plugin, not the harmonic readout the others open.

#include "a-type-encoder-plugin-test-support.h"

#include ACFX_EDITOR_HEADER

using namespace plugin_test;

TEST_CASE("A-type plugin opens its own editor") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    REQUIRE(proc->hasEditor());
    const std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
    REQUIRE(editor != nullptr);
    CHECK(dynamic_cast<acfx::plugin::ATypeEncoderEditor*>(editor.get()) != nullptr);
}

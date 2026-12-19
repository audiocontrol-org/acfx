#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// The "acfx A-Type Encoder" plugin's own editor (plugin panel plan
// docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md). Chosen by the build's editor
// selection point (acfx_add_effect_plugin EDITOR_TYPE / EDITOR_HEADER in
// adapters/plugin/CMakeLists.txt). For now an empty editor of a fixed placeholder size: the panel
// itself (Task 7) is designed through /frontend-design and fills it.

namespace acfx::plugin {

class PluginProcessor; // full definition only needed in a-type-encoder-editor.cpp

class ATypeEncoderEditor final : public juce::AudioProcessorEditor {
public:
    // MESSAGE THREAD.
    explicit ATypeEncoderEditor(PluginProcessor& processor);
    ~ATypeEncoderEditor() override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ATypeEncoderEditor)
};

} // namespace acfx::plugin

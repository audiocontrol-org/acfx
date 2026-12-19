#include "a-type-encoder-editor.h"

#include "../plugin-processor.h"

namespace acfx::plugin {

namespace {

// Placeholder size until the panel (Task 7) sets its own.
constexpr int kPlaceholderWidth = 600;
constexpr int kPlaceholderHeight = 300;

} // namespace

ATypeEncoderEditor::ATypeEncoderEditor(PluginProcessor& processor) : juce::AudioProcessorEditor(processor) {
    setSize(kPlaceholderWidth, kPlaceholderHeight);
}

ATypeEncoderEditor::~ATypeEncoderEditor() = default;

} // namespace acfx::plugin

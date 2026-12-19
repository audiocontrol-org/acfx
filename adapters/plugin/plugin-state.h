#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "plugin-parameters.h"

// The plugin's saved state (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 9; operator decision 2026-12-18): every parameter's plain value, by parameter name, and
// the current program, as versioned XML in JUCE's binary wrapper (AudioProcessor::copyXmlToBinary):
//
//   <ACFX_PLUGIN_STATE version="1" program="1">
//     <PARAMETER id="Input" value="0"/> ...
//     <EDITOR_STATE .../>
//   </ACFX_PLUGIN_STATE>
//
// EDITOR_STATE is the editor's own saved state (PluginProcessor::editorProperty; plugin panel plan
// docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 4), a juce::ValueTree as
// XML, always written (empty when the editor stores nothing). The version stays 1: a reader before
// it reads only PARAMETER children and ignores this one.
//
// Reading:
//   - a blob that is not this format (not JUCE's XML wrapper, another root, a version missing,
//     below 1 or above kPluginStateVersion) is refused: nothing changes;
//   - otherwise every parameter is set, as one transaction (PluginParameters), through the
//     host-parameter path: a parameter the blob names takes its value (clamped to its range); one
//     it does not name, or whose value is not a finite number, takes its default; names the plugin
//     does not have are ignored;
//   - the editor state takes the blob's EDITOR_STATE child's properties and children, or is
//     cleared when the blob has none (as a parameter it does not name takes its default).
// Any non-audio thread (a host may call getStateInformation / setStateInformation off the message
// thread): the caller serializes these with every other use of `editorState` (PluginProcessor
// holds its editor-state mutex across each call). Safe while audio runs: the audio thread never
// touches the editor state, and takes the whole restored parameter set at one block boundary.

namespace acfx::plugin {

inline constexpr int kPluginStateVersion = 1;

// The editor state's tree type, and its element's tag in the saved state.
inline constexpr const char* kEditorStateTag = "EDITOR_STATE";

void writePluginState(const PluginParameters& parameters, int program, const juce::ValueTree& editorState,
                      juce::MemoryBlock& dest);

// True when the blob was read and applied, with its program (or -1 when it names none) in
// `program`; false, with nothing changed (parameters nor editor state), when it was refused.
bool readPluginState(PluginParameters& parameters, juce::ValueTree& editorState, const void* data, int sizeInBytes,
                     int& program);

} // namespace acfx::plugin

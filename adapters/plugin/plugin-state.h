#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "plugin-parameters.h"

// The plugin's saved state (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 9; operator decision 2026-12-18): every parameter's plain value, by parameter name, and
// the current program, as versioned XML in JUCE's binary wrapper (AudioProcessor::copyXmlToBinary):
//
//   <ACFX_PLUGIN_STATE version="1" program="1">
//     <PARAMETER id="Input" value="0"/> ...
//   </ACFX_PLUGIN_STATE>
//
// Reading:
//   - a blob that is not this format (not JUCE's XML wrapper, another root, a version missing,
//     below 1 or above kPluginStateVersion) is refused: nothing changes;
//   - otherwise every parameter is set, as one transaction (PluginParameters), through the
//     host-parameter path: a parameter the blob names takes its value (clamped to its range); one
//     it does not name, or whose value is not a finite number, takes its default; names the plugin
//     does not have are ignored.
// Message thread only (getStateInformation / setStateInformation); safe while audio runs: the
// audio thread takes the whole restored set at one block boundary.

namespace acfx::plugin {

inline constexpr int kPluginStateVersion = 1;

void writePluginState(const PluginParameters& parameters, int program, juce::MemoryBlock& dest);

// True when the blob was read and applied, with its program (or -1 when it names none) in
// `program`; false, with nothing changed, when it was refused.
bool readPluginState(PluginParameters& parameters, const void* data, int sizeInBytes, int& program);

} // namespace acfx::plugin

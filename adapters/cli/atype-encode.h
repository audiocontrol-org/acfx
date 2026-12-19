// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// atype-encode.h: the atype CLI's encode command (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10, "Engine").
//
// Models: the input WAV through the same effect class as the plugin (ATypeEncoderEffect), its
//   parameters set as one transaction before prepare (so nothing ramps), in blocks of 512 frames
//   (the last one shorter), into the output WAV; then the metadata, when asked for. The effect
//   checks the rate and the channel count (its prepare refuses what it does not support; that
//   becomes kExitUnsupportedInput). The audio and the metadata are written to temporary files and
//   renamed over their targets only when everything has succeeded (atype-output-file.h, review
//   C1): on any error every existing file is left as it was and no new one is left behind.
// Omits: the metadata's layout (atype-metadata.h); the DSP (the effect).

#include "atype-command-line.h"
#include "atype-wav-file.h"

#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include <cstdint>
#include <string>

namespace acfx::atype_cli {

inline constexpr int kBlockSize = 512;

struct EncodeReport {
    EncodeOptions options{};
    SampleFormat inputFormat = SampleFormat::pcm16, outputFormat = SampleFormat::pcm16;
    int channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint64_t frames = 0;
    std::int64_t clippedSamples = 0;
    ATypeEncoderEffect::Configuration configuration{};
    ATypeEncoderEffect::Status status{};
};

// Throws CliError.
EncodeReport runEncode(const EncodeOptions& options);

}  // namespace acfx::atype_cli

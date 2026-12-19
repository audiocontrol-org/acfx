// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// atype-command-line.h: the atype CLI's command line (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10):
//
//   atype encode in.wav out.wav [--preset original|studio-trick|presence|air] [--bands 3,4|none]
//     [--input-gain dB] [--output-gain dB] [--reference dBFS] [--amount pct] [--band-gain n=dB]...
//     [--timing x] [--link] [--engine-path automatic|scalar] [--format pcm16|pcm24|pcm32|float32]
//     [--metadata out.json]
//   atype --help
//
// Models: every parameter flag names a row of the effect's parameter table (kATypeEncoderParams);
//   its value is checked against that row's range and becomes that row's plain value, and every
//   parameter no flag names takes the preset's value (presetValues, --preset) or the table's
//   default. The flags are applied after the preset, whatever their order. The band switches and
//   the Stereo link take the table's own labels ("on", "linked"). A flag given twice (a band gain:
//   the same band twice) is an error.
// Omits: running the encode (atype-encode.h).

#include "effects/a-type-encoder/a-type-encoder-effect.h"

#include "atype-wav-file.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace acfx::atype_cli {

struct EncodeOptions {
    std::string inputPath, outputPath;
    std::optional<std::string> metadataPath;
    // Every parameter's plain value, in kATypeEncoderParams order.
    a_type_encoder_effect::PlainValues values{};
    std::optional<std::size_t> preset;  // index into kPresets, when --preset was given
    ATypeEncoderEffect::EnginePath enginePath = ATypeEncoderEffect::EnginePath::automatic;
    std::optional<SampleFormat> outputFormat;  // the input's when not given
};

struct CommandLine {
    bool help = false;
    EncodeOptions encode{};
};

// The arguments after the program name. Throws CliError (kExitUsage) with a descriptive message.
CommandLine parseCommandLine(const std::vector<std::string>& args);

// The usage text, for --help and after a command-line error.
std::string usageText();

const char* enginePathName(ATypeEncoderEffect::EnginePath path) noexcept;

}  // namespace acfx::atype_cli

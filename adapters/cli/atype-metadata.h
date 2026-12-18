// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// atype-metadata.h: the atype CLI's metadata JSON (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 8; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §10, "Metadata"):
//
//   tool, testBuild ("forced-failure", in the test-only atype_forced_failure build only), command,
//   blockSize, sampleRateHz;
//   input {path, format, channels, sampleRateHz, frames}; output {path, format, clippedSamples};
//   configuration {preset, presetLabel (null without --preset), parameters [{id, name, value, unit,
//     label for the discrete rows}] in the table's order, bandsOn, bandClass
//     ("hardware-reference" or "estimated"), latched {the effect's own latched configuration:
//     bandsOn, bandGains, inputGain, inputDb, outputGain, referenceDbfs, amount, timing, linked,
//     bypass, referencePositions}};
//   reference (design §4.3);
//   enginePath {requested, used ("avx2" or "scalar")};
//   realtime {status ("within", "warning", "unmeasured"), fullScaleDbv, ceiling ("pinned",
//     "at-or-below-floor", "unmeasured"), ceilingDbv (null unless pinned), marginDb, channels,
//     linked} (design §5);
//   failures {failed, first (null, or {channel, kind, band, sampleIndex}), count, resets, rescues,
//     channelMismatches} (design §8);
//   build {identity (x86_64, x86_64_v3 or null), measuredFlags, gitCommit, gitDirty, compiler,
//     buildType, drWav}.
// Omits: nothing the effect reports is recomputed here: every value is read from the effect's
//   status and configuration, the parameter table and the build's stamps.

#include "atype-encode.h"

#include <string>

namespace acfx::atype_cli {

std::string metadataJson(const EncodeReport& report);

}  // namespace acfx::atype_cli

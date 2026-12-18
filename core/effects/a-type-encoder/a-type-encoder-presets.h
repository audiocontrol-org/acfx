// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-presets.h: the A-type encoder effect's presets (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 5; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §9, record §5a).
//
// Models: the design's §9 table:
//   | Original encoder | bands 1 2 3 4 | hardware-reference baseline | every advanced control at reference |
//   | Studio trick (estimated) | bands 3 4 | Estimated | the default; every advanced control at reference |
//   | Presence (estimated) | band 3 | Estimated, non-reference | |
//   | Air (estimated) | band 4 | Estimated, non-reference | |
//   Each preset sets every parameter (every control other than the band switches at its reference
//   position, which is its default), so a recall is one atomic configuration
//   (ATypeEncoderEffect::setPlainValues, one transaction). Each label carries its class, so the
//   hardware-reference preset and the estimated ones stay visibly apart; `id` is the CLI's name
//   (design §10).
// Omits: user presets (out of scope).

#include "effects/a-type-encoder/a-type-encoder-configuration.h"
#include "effects/a-type-encoder/a-type-encoder-parameters.h"

#include <array>
#include <cstddef>
#include <string_view>

namespace acfx::a_type_encoder_effect {

enum class PresetClass { hardwareReference, estimated };

struct Preset {
    std::string_view id;     // the CLI's --preset name
    std::string_view label;  // the name with its class
    PresetClass presetClass;
    std::array<bool, 4> bandsOn;
};

inline constexpr std::array<Preset, 4> kPresets{{
    {"original", "Original encoder (hardware reference)", PresetClass::hardwareReference, {true, true, true, true}},
    {"studio-trick", "Studio trick (estimated)", PresetClass::estimated, {false, false, true, true}},
    {"presence", "Presence (estimated)", PresetClass::estimated, {false, false, true, false}},
    {"air", "Air (estimated)", PresetClass::estimated, {false, false, false, true}},
}};

// The default preset (design §9).
inline constexpr std::size_t kDefaultPreset = 1;

// Every parameter's plain value for a preset: its band switches, everything else at its reference
// position (the parameter's default).
inline PlainValues presetValues(const Preset& p) noexcept {
    PlainValues v = defaultValues();
    for (std::size_t b = 0; b < 4; ++b) v[kATypeBand1 + b] = p.bandsOn[b] ? 1.0f : 0.0f;
    return v;
}

static_assert(
    [] {
        for (std::size_t b = 0; b < 4; ++b) {
            if ((kATypeEncoderParams[kATypeBand1 + b].defaultValue >= 0.5f) != kPresets[kDefaultPreset].bandsOn[b]) return false;
        }
        return true;
    }(),
    "the parameter table's default band set is the default preset's (design §9)");

}  // namespace acfx::a_type_encoder_effect

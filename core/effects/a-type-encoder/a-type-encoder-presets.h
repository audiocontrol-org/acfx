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
//   Each preset sets every parameter except Bypass (operator decision 2026-12-18: a preset never
//   switches the effect, or a host's bypass bound to it, on or off; presetSetsParameter is the one
//   rule every applier follows) and Level match (a listening aid, not part of the sound; level
//   match plan 2026-12-19-a-type-encoder-level-match): the band switches as listed, every other control at its
//   reference position, which is its default. A recall is one atomic configuration
//   (ATypeEncoderEffect::applyPreset, one transaction). Each label carries its class, so the
//   hardware-reference preset and the estimated ones stay visibly apart; `id` is the CLI's name
//   (design §10).
// Omits: user presets (out of scope).

#include "effects/a-type-encoder/a-type-encoder-configuration.h"
#include "effects/a-type-encoder/a-type-encoder-parameters.h"

#include <array>
#include <cmath>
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

// Whether a preset sets parameter p: every one but Bypass (operator decision 2026-12-18) and
// Level match.
constexpr bool presetSetsParameter(std::size_t p) noexcept { return p != kATypeBypass && p != kATypeLevelMatch; }

// The preset applied over `base`: every parameter it sets from the preset (its band switches,
// everything else at its reference position, the parameter's default), Bypass and Level match
// from `base`.
inline PlainValues presetValues(const Preset& p, const PlainValues& base) noexcept {
    PlainValues v = defaultValues();
    for (std::size_t b = 0; b < 4; ++b) v[kATypeBand1 + b] = p.bandsOn[b] ? 1.0f : 0.0f;
    for (std::size_t i = 0; i < v.size(); ++i)
        if (!presetSetsParameter(i)) v[i] = base[i];
    return v;
}

// The preset over the defaults (Bypass off, Level match on).
inline PlainValues presetValues(const Preset& p) noexcept { return presetValues(p, defaultValues()); }

// Whether `values` are preset `preset`: every parameter the preset sets equals the preset's value
// within the reference tolerance (kReferenceTolerance of the parameter's range); Bypass and
// Level match are ignored. False for an index out of range.
inline bool matchesPreset(const PlainValues& values, std::size_t preset) noexcept {
    if (preset >= kPresets.size()) return false;
    const PlainValues want = presetValues(kPresets[preset]);
    for (std::size_t p = 0; p < want.size(); ++p) {
        if (!presetSetsParameter(p)) continue;
        const ParameterDescriptor& d = kATypeEncoderParams[p];
        if (std::fabs(values[p] - want[p]) > kReferenceTolerance * (d.max - d.min)) return false;
    }
    return true;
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

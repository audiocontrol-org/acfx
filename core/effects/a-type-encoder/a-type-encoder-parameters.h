// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-parameters.h: the A-type encoder effect's parameter table (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.1, ranges decided R2).
//
// Models: the design's §4.1 table, row for row, as ParameterDescriptors (one table for the plugin
//   and the CLI, record §6a), with each control's reference position (§4.1's column; the bands'
//   reference is per preset, so they have none here):
//   | Input | −24 to +24 dB, default 0, reference 0 |
//   | Output | −24 to +24 dB, default 0, reference 0 |
//   | Reference | −30 to −10 dBFS RMS, default −18, reference −18 |
//   | Band 1–4 | off / on; default the studio trick: off, off, on, on |
//   | Amount | 0–100 %, default 100, reference 100 |
//   | Stereo link | independent / linked, default and reference independent |
//   | Bypass | off / on, default and reference off |
//   | Band 1–4 correction gain (advanced) | −12 to +6 dB, default 0, reference 0 |
//   | Detector timing (advanced) | 0.25× to 4×, default 1×, reference 1×, log skew |
//   | Level match | off / on, default on; no reference position (level match plan
//   |   2026-12-19-a-type-encoder-level-match: it scales the NR-out side only) |
//   Row i carries ParamId{i}, and ATypeEncoderParam is that dense index (static_asserts below).
// Omits: the presets (a-type-encoder-presets.h); the mapping of each value onto the engine
//   (a-type-encoder-configuration.h).

#include "dsp/param-id.h"
#include "dsp/parameter.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace acfx {

// The dense parameter index (row order of kATypeEncoderParams).
enum ATypeEncoderParam : std::uint8_t {
    kATypeInput,
    kATypeOutput,
    kATypeReference,
    kATypeBand1,
    kATypeBand2,
    kATypeBand3,
    kATypeBand4,
    kATypeAmount,
    kATypeStereoLink,
    kATypeBypass,
    kATypeBand1Gain,
    kATypeBand2Gain,
    kATypeBand3Gain,
    kATypeBand4Gain,
    kATypeTiming,
    kATypeLevelMatch,
    kATypeParamCount
};

inline constexpr std::array<std::string_view, 2> kATypeOffOnLabels{{"off", "on"}};
inline constexpr std::array<std::string_view, 2> kATypeLinkLabels{{"independent", "linked"}};

inline constexpr std::array<ParameterDescriptor, kATypeParamCount> kATypeEncoderParams{{
    {ParamId{kATypeInput}, "Input", ParamUnit::decibels, -24.0f, 24.0f, 0.0f, ParamSkew::linear, ParamKind::continuous, 0},
    {ParamId{kATypeOutput}, "Output", ParamUnit::decibels, -24.0f, 24.0f, 0.0f, ParamSkew::linear, ParamKind::continuous, 0},
    {ParamId{kATypeReference}, "Reference", ParamUnit::decibels, -30.0f, -10.0f, -18.0f, ParamSkew::linear,
     ParamKind::continuous, 0},
    {ParamId{kATypeBand1}, "Band 1", ParamUnit::none, 0.0f, 1.0f, 0.0f, ParamSkew::linear, ParamKind::discrete, 2,
     kATypeOffOnLabels},
    {ParamId{kATypeBand2}, "Band 2", ParamUnit::none, 0.0f, 1.0f, 0.0f, ParamSkew::linear, ParamKind::discrete, 2,
     kATypeOffOnLabels},
    {ParamId{kATypeBand3}, "Band 3", ParamUnit::none, 0.0f, 1.0f, 1.0f, ParamSkew::linear, ParamKind::discrete, 2,
     kATypeOffOnLabels},
    {ParamId{kATypeBand4}, "Band 4", ParamUnit::none, 0.0f, 1.0f, 1.0f, ParamSkew::linear, ParamKind::discrete, 2,
     kATypeOffOnLabels},
    {ParamId{kATypeAmount}, "Amount", ParamUnit::percent, 0.0f, 100.0f, 100.0f, ParamSkew::linear, ParamKind::continuous, 0},
    {ParamId{kATypeStereoLink}, "Stereo link", ParamUnit::none, 0.0f, 1.0f, 0.0f, ParamSkew::linear, ParamKind::discrete, 2,
     kATypeLinkLabels},
    {ParamId{kATypeBypass}, "Bypass", ParamUnit::none, 0.0f, 1.0f, 0.0f, ParamSkew::linear, ParamKind::discrete, 2,
     kATypeOffOnLabels},
    {ParamId{kATypeBand1Gain}, "Band 1 correction gain", ParamUnit::decibels, -12.0f, 6.0f, 0.0f, ParamSkew::linear,
     ParamKind::continuous, 0},
    {ParamId{kATypeBand2Gain}, "Band 2 correction gain", ParamUnit::decibels, -12.0f, 6.0f, 0.0f, ParamSkew::linear,
     ParamKind::continuous, 0},
    {ParamId{kATypeBand3Gain}, "Band 3 correction gain", ParamUnit::decibels, -12.0f, 6.0f, 0.0f, ParamSkew::linear,
     ParamKind::continuous, 0},
    {ParamId{kATypeBand4Gain}, "Band 4 correction gain", ParamUnit::decibels, -12.0f, 6.0f, 0.0f, ParamSkew::linear,
     ParamKind::continuous, 0},
    {ParamId{kATypeTiming}, "Detector timing", ParamUnit::ratio, 0.25f, 4.0f, 1.0f, ParamSkew::logarithmic,
     ParamKind::continuous, 0},
    {ParamId{kATypeLevelMatch}, "Level match", ParamUnit::none, 0.0f, 1.0f, 1.0f, ParamSkew::linear, ParamKind::discrete, 2,
     kATypeOffOnLabels},
}};

// Each control's reference position (§4.1), in plain units; the band switches (per preset) and
// Level match (it never touches the encoded sound) have none, marked by hasReferencePosition.
inline constexpr std::array<float, kATypeParamCount> kATypeReferencePositions{
    {0.0f, 0.0f, -18.0f, 0.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f}};
constexpr bool hasReferencePosition(std::size_t p) noexcept {
    return p != kATypeBand1 && p != kATypeBand2 && p != kATypeBand3 && p != kATypeBand4 && p != kATypeLevelMatch;
}

static_assert(
    [] {
        for (std::size_t i = 0; i < kATypeEncoderParams.size(); ++i) {
            if (kATypeEncoderParams[i].id.value != i || !isValidDescriptor(kATypeEncoderParams[i])) return false;
        }
        return true;
    }(),
    "kATypeEncoderParams: row i must carry ParamId{i} and be a valid descriptor");
static_assert(
    [] {
        for (std::size_t i = 0; i < kATypeEncoderParams.size(); ++i) {
            if (hasReferencePosition(i) && kATypeEncoderParams[i].defaultValue != kATypeReferencePositions[i]) return false;
        }
        return true;
    }(),
    "kATypeEncoderParams: every default equals its reference position (§4.1)");

}  // namespace acfx

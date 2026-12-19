#pragma once

#include <concepts>
#include <cstddef>
#include <optional>
#include <string_view>

#include "dsp/param-id.h"

// Optional capabilities an effect may declare, which the plugin adapter uses when
// present (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 9 review, 2026-12-18). An effect without them is built exactly as before:
//   - bypassParameter(): the ParamId of the effect's own click-free Bypass, which
//     the plugin hands the host as its bypass (getBypassParameter), so the DAW's
//     bypass button drives the effect's crossfade instead of a hard switch;
//   - presetCount(), presetName(i), presetPlainValues(i), defaultPreset(): the
//     effect's presets, offered as the host's programs; each value array holds a
//     plain value per parameter, in the order of parameters();
//   - presetSetsParameter(i): whether a preset sets parameter i (in the order of parameters());
//     a program leaves the others alone. Without it a preset sets every parameter;
//   - kFlushesSubnormals: the effect flushes its own subnormals, so the plugin
//     sets no FTZ/DAZ of its own. Its output is then the effect's own unless the
//     host itself runs with DAZ, which changes only subnormal inputs (below about
//     -750 dBFS); the plugin does not clear a host's bits.

namespace acfx::plugin {

template <typename E>
concept EffectWithBypassParameter = requires {
    { E::bypassParameter() } -> std::convertible_to<ParamId>;
};

template <typename E>
concept EffectWithPresets = requires(std::size_t i) {
    { E::presetCount() } -> std::convertible_to<std::size_t>;
    { E::presetName(i) } -> std::convertible_to<std::string_view>;
    E::presetPlainValues(i)[i];
    { E::defaultPreset() } -> std::convertible_to<std::size_t>;
};

template <typename E>
constexpr bool effectFlushesSubnormals() {
    if constexpr (requires { E::kFlushesSubnormals; })
        return E::kFlushesSubnormals;
    else
        return false;
}

// The capabilities above as plain values, for non-template code (a discarded `if constexpr`
// branch is only skipped inside a template).
template <typename E>
std::optional<ParamId> bypassParameterOf() {
    if constexpr (EffectWithBypassParameter<E>)
        return E::bypassParameter();
    else
        return std::nullopt;
}

// The number of programs: the presets, or one ("Default") without them.
template <typename E>
int programCountOf() {
    if constexpr (EffectWithPresets<E>)
        return static_cast<int>(E::presetCount());
    else
        return 1;
}

template <typename E>
std::string_view programNameOf(int index) {
    if (index < 0 || index >= programCountOf<E>()) return {};
    if constexpr (EffectWithPresets<E>)
        return E::presetName(static_cast<std::size_t>(index));
    else
        return "Default";
}

template <typename E>
int defaultProgramOf() {
    if constexpr (EffectWithPresets<E>)
        return static_cast<int>(E::defaultPreset());
    else
        return 0;
}

// Calls fn(parameterIndex, plainValue) for every parameter the preset `index` sets (all of them,
// or those the effect's presetSetsParameter names); false (and no call) when the effect has no
// presets or the index is out of range.
template <typename E, typename Fn>
bool forEachProgramValue(int index, std::size_t parameterCount, Fn&& fn) {
    if constexpr (EffectWithPresets<E>) {
        if (index < 0 || index >= programCountOf<E>()) return false;
        const auto values = E::presetPlainValues(static_cast<std::size_t>(index));
        for (std::size_t i = 0; i < parameterCount; ++i) {
            if constexpr (requires { { E::presetSetsParameter(i) } -> std::convertible_to<bool>; })
                if (!E::presetSetsParameter(i)) continue;
            fn(i, values[i]);
        }
        return true;
    } else {
        (void)index;
        (void)parameterCount;
        (void)fn;
        return false;
    }
}

} // namespace acfx::plugin

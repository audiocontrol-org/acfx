// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// band-lamp-look.h: what the lit square button's light looks like (design
// docs/a-type-encoder/panel-visual-design.md §7), as values, so the look is testable without
// painting. A band's lamp says two things apart: lit at all = the band is on; the inner light and
// the halo rising above the on-state baseline = how hard the band compresses (eased activity, §7.4).
// NR in-out is a plain on/off lamp with today's fixed look (§7.6). Models the radial fill's three
// stops, the ring strokes' alpha, the halo and the press veil; omits geometry and the unlit fill
// (unchanged, the painter's), hover and keyboard focus.

#include "panel-palette.h"

#include <array>

namespace acfx::plugin {

// §7.4: the ease-out curve that drives both the inner light and the halo, e = 1 - (1 - a)^2.
float easedActivity(float a) noexcept;

enum class LampKind { band, nrInOut };

struct LampPaint {
    bool lit = false;                  // false: the unlit fill (§7.1); stops unused
    std::array<juce::Colour, 3> stops; // the radial fill at 0 (centre), 0.6 and 1 (rim)
    float ringAlpha = 0.025f;          // the four ring strokes, white at this alpha
    bool haloPainted = false;          // false: no halo at all (an on band at rest, or off)
    float haloOpacity = 0.0f;          // the lens colour's alpha under the blur
    float haloRadius = 0.0f;           // the blur radius, px
    bool veil = false;                 // a pressed band: black 12 % over the fill, under the gloss
};

// The light of a lamp of lens `lens`. `activity` is the smoothed a (0..1, clamped here); NR in-out
// ignores it. A band that is off shows no activity.
LampPaint lampPaint(const panel::Lens& lens, LampKind kind, bool on, float activity, bool pressed) noexcept;

}  // namespace acfx::plugin

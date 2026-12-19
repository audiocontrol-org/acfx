// SPDX-License-Identifier: GPL-3.0-or-later
// band-lamp-look.cpp: the lit square button's light as values (band-lamp-look.h). Every value is
// from docs/a-type-encoder/panel-visual-design.md §7.

#include "band-lamp-look.h"

namespace acfx::plugin {

namespace {

constexpr float kNrActivity = 0.2f;  // §7.6: NR in-out's fixed look is today's at a = 0.2
constexpr float kPressDim = 0.1f;    // §7.7: a press lowers the halo opacity by this

juce::Colour mix(juce::Colour from, juce::Colour to, float t) { return from.interpolatedWith(to, t); }

}  // namespace

float easedActivity(float a) noexcept {
    const float c = juce::jlimit(0.0f, 1.0f, a);
    return 1.0f - (1.0f - c) * (1.0f - c);
}

LampPaint lampPaint(const panel::Lens& L, LampKind kind, bool on, float activity, bool pressed) noexcept {
    LampPaint p;
    p.veil = pressed && kind == LampKind::band;  // §7.6: NR in-out keeps today's press, no veil
    if (!on) return p;  // §7.1: unlit, no halo, whatever the activity
    p.lit = true;
    float opacity = 0.0f;
    if (kind == LampKind::nrInOut) {
        // §7.6: today's look at a = 0.2, fixed.
        p.stops = {mix(L.lens, L.core, 0.5f + 0.5f * kNrActivity), L.lens, L.edge};
        p.ringAlpha = 0.12f;
        opacity = 0.25f + 0.65f * kNrActivity;
        p.haloRadius = 4.0f + 18.0f * kNrActivity;
    } else {
        // §7.2: each stop mixes from the on-state baseline to today's full lit stop by e.
        const float e = easedActivity(activity);
        const std::array<juce::Colour, 3> baseline{mix(L.edge, L.lens, 0.7f), mix(L.edge, L.lens, 0.3f),
                                                   mix(L.edge, L.unlit, 0.4f)};
        const std::array<juce::Colour, 3> full{L.core, L.lens, L.edge};
        for (std::size_t i = 0; i < 3; ++i) p.stops[i] = mix(baseline[i], full[i], e);
        p.ringAlpha = 0.07f + 0.05f * e;
        // §7.3: the halo is activity only; at rest (e = 0) there is none.
        if (e <= 0.0f) return p;
        opacity = 0.9f * e;
        p.haloRadius = 4.0f + 18.0f * e;
    }
    if (pressed) opacity -= kPressDim;
    if (opacity <= 0.0f) return p;  // no halo stays no halo
    p.haloOpacity = juce::jmin(1.0f, opacity);
    p.haloPainted = true;
    return p;
}

}  // namespace acfx::plugin

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// panel-palette.h: the A-type panel's colours, lens colours and type roles, verbatim from the
// approved visual design (docs/a-type-encoder/panel-visual-design.md §2, §3). One place for every
// colour so the later image-based skin (§14) has one table to replace.

#include <juce_graphics/juce_graphics.h>

#include <array>

namespace acfx::plugin::panel {

// §2 Palette.
inline const juce::Colour kPanelTop{0xff374442};
inline const juce::Colour kPanelBot{0xff2f3a39};
inline const juce::Colour kDrawer{0xff2b3534};
inline const juce::Colour kRule{0xff1c2322};
inline const juce::Colour kRuleHighlight = juce::Colours::white.withAlpha(0.06f);
inline const juce::Colour kLegend{0xffe6e1d3};
inline const juce::Colour kLegend2{0xffa9b4b0};
inline const juce::Colour kBezel{0xff141817};
inline const juce::Colour kWell{0xff1a201f};
inline const juce::Colour kField{0xff262f2e};
inline const juce::Colour kFieldSelected{0xff3f4c4a};
inline const juce::Colour kCapHi{0xff2c3534};
inline const juce::Colour kCapLo{0xff171c1b};
inline const juce::Colour kTrack{0xff273130};
inline const juce::Colour kTick{0xff6f7c78};
inline const juce::Colour kMeterFill{0xffcfc8b4};
inline const juce::Colour kAmber{0xfff5a623};
inline const juce::Colour kRed{0xfff0502f};
inline const juce::Colour kRefOn{0xff7ce08a};
inline const juce::Colour kRefOff{0xff1f2a27};
inline const juce::Colour kRefOffStroke{0xff0e1312};  // §9.3
inline const juce::Colour kClipDark{0xff3a1e1a};      // §9.2
inline const juce::Colour kNoticeFill{0xff4a3a18};    // §9.5
inline const juce::Colour kChainOn{0xfffffbf0};       // §11

// §2 Lens colours: NR in-out (white), then bands 1-4 (red, amber, green, blue).
struct Lens {
    juce::Colour lens, core, edge, unlit;
};
inline const std::array<Lens, 5> kLenses{{
    {juce::Colour{0xfff4e9cc}, juce::Colour{0xfffffbf0}, juce::Colour{0xffb8aa88}, juce::Colour{0xff3e3c35}},
    {juce::Colour{0xfff0502f}, juce::Colour{0xffffc2a8}, juce::Colour{0xff8e2a18}, juce::Colour{0xff4a221c}},
    {juce::Colour{0xfff5a623}, juce::Colour{0xffffe2a6}, juce::Colour{0xff8f5a0e}, juce::Colour{0xff4a3616}},
    {juce::Colour{0xff4fcb62}, juce::Colour{0xffc8ffc8}, juce::Colour{0xff1f6b2c}, juce::Colour{0xff1f3d25}},
    {juce::Colour{0xff3e8ef0}, juce::Colour{0xffbfe0ff}, juce::Colour{0xff1a4a8a}, juce::Colour{0xff1b2e48}},
}};
inline constexpr std::size_t kNrLens = 0;

// §3 Typography: Barlow Semi Condensed, three weights, embedded (BinaryData). Sizes are CSS pixel
// sizes (the em), as in the mockups: fonts are made with withPointHeight.
enum class Weight { regular, medium, semiBold };

class Fonts {
public:
    // Loads the three embedded faces. Throws std::runtime_error naming the face when one does not
    // load (the build embeds them: a missing face is a build fault, not a state to draw around).
    Fonts();
    juce::Font font(Weight w, float sizePx) const;

private:
    juce::Typeface::Ptr regular_, medium_, semiBold_;
};

// U+2212, the true minus the design asks for in values (§3).
inline const juce::String kMinus = juce::String::charToString(static_cast<juce::juce_wchar>(0x2212));

}  // namespace acfx::plugin::panel

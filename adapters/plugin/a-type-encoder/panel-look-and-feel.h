// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// panel-look-and-feel.h: all of the A-type panel's painting, strictly from the approved visual
// design (docs/a-type-encoder/panel-visual-design.md). One painter per control kind (§14): the lit
// button, the knob, the level meter, the ref meter, the lamp, the link pill and its chain icon, the
// segmented control, the preset box and its popup, the panel rules and legends. The controls
// (lit-button.h, panel-knob.h, level-meter.h, ref-meter.h, ...) keep the behaviour and hand these
// painters a plain "look" value, so an image-based skin later replaces this class only (spec §6.5).
//
// Split across two sources: panel-look-and-feel.cpp (the JUCE LookAndFeel overrides: knobs,
// preset box and popup, labels, text entry, the clear-failure button, the corner resizer) and
// panel-painters.cpp (the painters the panel's own controls call).

#include "panel-palette.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace acfx::plugin {

// Slider properties the knob painter reads (set by PanelKnob).
inline const juce::Identifier kKnobCapRadius{"acfxCapRadius"};       // 30 main, 20 advanced
inline const juce::Identifier kKnobReference{"acfxReference"};       // the reference position, 0..1 of the sweep
inline const juce::Identifier kKnobTicks{"acfxTicks"};               // main knobs only
inline const juce::Identifier kKnobKeyboardFocus{"acfxKeyboardFocus"};
// Label property: the text baseline, in the label's own coordinates.
inline const juce::Identifier kLabelBaseline{"acfxBaseline"};
// ComboBox property: the preset box's modified mark.
inline const juce::Identifier kPresetModified{"acfxModified"};

struct LitButtonLook {
    std::size_t lens = 0;      // panel::kLenses index
    bool on = false;
    bool carriesActivity = true;  // a band (§7.2-7.5); false: NR in-out, a plain on/off lamp (§7.6)
    float activity = 0.0f;     // a band's smoothed activity a, 0..1 (the painter eases it, §7.4)
    bool pressed = false;
    bool hover = false;
    bool keyboardFocus = false;
};

struct LevelMeterLook {
    double rmsDb = 0.0;        // may be -infinity
    double peakDb = 0.0;       // the held peak, may be -infinity
    bool clipLit = false;
    bool scaleOnLeft = true;   // input: left; output: right (§9.2)
    juce::String caption;      // "in" / "out"
};

enum class LinkState { off, on, mismatch };

struct SegmentedLook {
    int selected = 0;
    bool enabled = true;
    bool keyboardFocus = false;
    juce::String left, right;
};

class PanelLookAndFeel final : public juce::LookAndFeel_V4 {
public:
    PanelLookAndFeel();

    juce::Font font(panel::Weight w, float sizePx) const { return fonts_.font(w, sizePx); }

    // ---- JUCE overrides (panel-look-and-feel.cpp) ----
    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float sliderPos, float startAngle,
                          float endAngle, juce::Slider&) override;
    void drawComboBox(juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY, int buttonW,
                      int buttonH, juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu(juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground(juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                           bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                           const juce::String& shortcutKeyText, const juce::Drawable* icon,
                           const juce::Colour* textColour) override;
    void getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                   int& idealWidth, int& idealHeight) override;
    juce::Font getPopupMenuFont() override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    juce::Font getLabelFont(juce::Label&) override;
    void fillTextEditorBackground(juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline(juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour& background, bool highlighted,
                              bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    void drawCornerResizer(juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
    void drawTooltip(juce::Graphics&, const juce::String& text, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds(const juce::String& text, juce::Point<int> screenPos,
                                          juce::Rectangle<int> parentArea) override;

    // ---- Painters (panel-painters.cpp), in the caller's coordinates ----
    // §7: the lit square button; `bezel` is the 60 x 60 bezel (the halo spills 26 px around it).
    void paintLitButton(juce::Graphics&, juce::Rectangle<float> bezel, const LitButtonLook&) const;
    // §9.2: the level meter; `bar` is the 10 x 160 bar (clip lamp, caption and scale around it).
    void paintLevelMeter(juce::Graphics&, juce::Rectangle<float> bar, const LevelMeterLook&) const;
    // §9.1: the ref-level meter; `origin` is the surround's top-left (288, 62 on the face).
    void paintRefMeter(juce::Graphics&, juce::Point<float> origin, double vuDb) const;
    // The ref meter's needle position for a VU reading, in face x (pinned to -20..+3).
    static float refMeterX(double vuDb) noexcept;
    // §9.3: the reference lamp and its "ref" label.
    void paintLamp(juce::Graphics&, juce::Point<float> centre, bool lit) const;
    // §11: the link pill; `pill` is its 64 x 22 rectangle.
    void paintLinkPill(juce::Graphics&, juce::Rectangle<float> pill, LinkState, bool keyboardFocus) const;
    // §16: the Level match pill (`pill` is its 92 x 22 rectangle) and its readout (`box`: the
    // readout's 100 x 20 component; the text is centred, baseline 12 down).
    void paintLevelMatchPill(juce::Graphics&, juce::Rectangle<float> pill, bool on, bool keyboardFocus) const;
    void paintLevelMatchReadout(juce::Graphics&, juce::Rectangle<float> box, const juce::String& text, bool bright,
                                bool keyboardFocus) const;
    // §12: the two-segment control.
    void paintSegmented(juce::Graphics&, juce::Rectangle<float> box, const SegmentedLook&) const;
    // §6/§12: an engraved rule (dark line plus its lit edge), horizontal or vertical, at a pixel.
    void paintVerticalRule(juce::Graphics&, float x, float y0, float y1) const;
    void paintHorizontalRule(juce::Graphics&, float y, float x0, float x1) const;
    // §6/§12: a group rule with a label in its gap and 3.5 px end ticks down.
    void paintGroupRule(juce::Graphics&, float y, float x0, float x1, float gap0, float gap1, const juce::String& label,
                        float labelBaseline) const;
    // §13: the keyboard focus ring, dashed 4 on / 3 off, 2 px legend.
    void paintFocusRing(juce::Graphics&, const juce::Path& outline) const;
    // §12: the disclosure chevron, ">" (closed) or "v" (open), in x 0..10 of `box`.
    void paintChevron(juce::Graphics&, juce::Rectangle<float> box, bool open) const;
    // Text at a baseline: left from x, right-aligned at x, or centred on x.
    enum class Align { left, right, centre };
    void text(juce::Graphics&, const juce::String& s, float x, float baseline, panel::Weight, float sizePx,
              juce::Colour, Align = Align::left) const;

private:
    panel::Fonts fonts_;
};

}  // namespace acfx::plugin

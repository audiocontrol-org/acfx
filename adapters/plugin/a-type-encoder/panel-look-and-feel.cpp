// SPDX-License-Identifier: GPL-3.0-or-later
// panel-look-and-feel.cpp: the A-type panel's JUCE LookAndFeel overrides (knobs, preset box and
// popup, labels and text entry, the clear-failure button, the corner resizer, tooltips) and its
// embedded fonts. Values from docs/a-type-encoder/panel-visual-design.md (section numbers below).

#include "panel-look-and-feel.h"

#include "a-type-encoder-panel-fonts.h"

#include <cmath>
#include <stdexcept>

namespace acfx::plugin {

using namespace panel;

namespace {

juce::Typeface::Ptr loadFace(const char* data, int size, const char* name) {
    juce::Typeface::Ptr face = juce::Typeface::createSystemTypefaceFor(data, static_cast<std::size_t>(size));
    if (face == nullptr)
        throw std::runtime_error(std::string("A-type panel: the embedded font ") + name + " did not load");
    return face;
}

juce::Point<float> onCircle(juce::Point<float> c, float r, float angle) {
    return {c.x + r * std::sin(angle), c.y - r * std::cos(angle)};
}

}  // namespace

Fonts::Fonts()
    : regular_(loadFace(acfx_panel_fonts::BarlowSemiCondensedRegular_ttf,
                        acfx_panel_fonts::BarlowSemiCondensedRegular_ttfSize, "Barlow Semi Condensed Regular")),
      medium_(loadFace(acfx_panel_fonts::BarlowSemiCondensedMedium_ttf, acfx_panel_fonts::BarlowSemiCondensedMedium_ttfSize,
                       "Barlow Semi Condensed Medium")),
      semiBold_(loadFace(acfx_panel_fonts::BarlowSemiCondensedSemiBold_ttf,
                         acfx_panel_fonts::BarlowSemiCondensedSemiBold_ttfSize, "Barlow Semi Condensed SemiBold")) {}

juce::Font Fonts::font(Weight w, float sizePx) const {
    const juce::Typeface::Ptr& face = w == Weight::regular ? regular_ : w == Weight::medium ? medium_ : semiBold_;
    return juce::Font(juce::FontOptions(face).withPointHeight(sizePx));
}

PanelLookAndFeel::PanelLookAndFeel() {
    setColour(juce::PopupMenu::backgroundColourId, kField);
    setColour(juce::PopupMenu::textColourId, kLegend);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, kFieldSelected);
    setColour(juce::PopupMenu::highlightedTextColourId, kLegend);
    setColour(juce::TooltipWindow::backgroundColourId, kField);
    setColour(juce::TooltipWindow::textColourId, kLegend);
    setColour(juce::TooltipWindow::outlineColourId, kRule);
    setColour(juce::TextEditor::highlightColourId, kFieldSelected);
    setColour(juce::TextEditor::highlightedTextColourId, kLegend);
    setColour(juce::CaretComponent::caretColourId, kLegend);
}

void PanelLookAndFeel::text(juce::Graphics& g, const juce::String& s, float x, float baseline, Weight w, float sizePx,
                            juce::Colour colour, Align align) const {
    g.setFont(font(w, sizePx));
    g.setColour(colour);
    const juce::Justification j = align == Align::left    ? juce::Justification::left
                                  : align == Align::right ? juce::Justification::right
                                                          : juce::Justification::horizontallyCentred;
    g.drawSingleLineText(s, juce::roundToInt(x), juce::roundToInt(baseline), j);
}

// §8 Knobs.
void PanelLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                        float startAngle, float endAngle, juce::Slider& slider) {
    const auto& props = slider.getProperties();
    const float cap = static_cast<float>(static_cast<double>(props.getWithDefault(kKnobCapRadius, 30.0)));
    const float reference = static_cast<float>(static_cast<double>(props.getWithDefault(kKnobReference, 0.5)));
    const bool ticks = static_cast<bool>(props.getWithDefault(kKnobTicks, false));
    const juce::Point<float> c = juce::Rectangle<int>(x, y, width, height).toFloat().getCentre();
    const float sweep = endAngle - startAngle;
    const float valueAngle = startAngle + sliderPos * sweep;
    const float refAngle = startAngle + reference * sweep;
    const float trackR = cap + 7.0f;

    if (ticks) {
        g.setColour(kTick);
        for (int i = 0; i <= 10; ++i) {
            const float a = startAngle + sweep * static_cast<float>(i) / 10.0f;
            g.drawLine(juce::Line<float>(onCircle(c, cap + 11.0f, a), onCircle(c, cap + 15.0f, a)), 1.0f);
        }
    }
    const juce::PathStrokeType arcStroke(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path track;
    track.addCentredArc(c.x, c.y, trackR, trackR, 0.0f, startAngle, endAngle, true);
    g.setColour(kTrack);
    g.strokePath(track, arcStroke);
    if (std::fabs(valueAngle - refAngle) > 1.0e-3f) {
        juce::Path arc;
        arc.addCentredArc(c.x, c.y, trackR, trackR, 0.0f, std::min(refAngle, valueAngle), std::max(refAngle, valueAngle),
                          true);
        g.setColour(kLegend);
        g.strokePath(arc, arcStroke);
    }
    // Shadow, cap (radial gradient centred at 38 % height), edge stroke.
    g.setColour(juce::Colours::black.withAlpha(0.35f));
    g.fillEllipse(c.x - cap - 1.0f, c.y - cap - 1.0f + 2.0f, 2.0f * (cap + 1.0f), 2.0f * (cap + 1.0f));
    const juce::Point<float> gc(c.x, c.y - cap + 0.76f * cap);
    juce::ColourGradient capFill(kCapHi, gc, kCapLo, gc.translated(1.24f * cap, 0.0f), true);
    g.setGradientFill(capFill);
    g.fillEllipse(c.x - cap, c.y - cap, 2.0f * cap, 2.0f * cap);
    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.drawEllipse(c.x - cap + 0.5f, c.y - cap + 0.5f, 2.0f * cap - 1.0f, 2.0f * cap - 1.0f, 1.0f);
    // Pointer, 40 % to 87 % of the cap radius.
    g.setColour(kLegend);
    juce::Path pointer;
    pointer.startNewSubPath(onCircle(c, 0.40f * cap, valueAngle));
    pointer.lineTo(onCircle(c, 0.87f * cap, valueAngle));
    g.strokePath(pointer, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (static_cast<bool>(props.getWithDefault(kKnobKeyboardFocus, false))) {
        juce::Path ring;
        ring.addEllipse(c.x - trackR - 6.0f, c.y - trackR - 6.0f, 2.0f * (trackR + 6.0f), 2.0f * (trackR + 6.0f));
        paintFocusRing(g, ring);
    }
}

// §10 Preset selector.
void PanelLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int,
                                    juce::ComboBox& box) {
    const juce::Rectangle<float> r(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    const juce::Rectangle<float> field = r.reduced(4.0f);  // the box sits 4 px in (room for the focus ring)
    g.setColour(kField);
    g.fillRoundedRectangle(field, 3.0f);
    g.setColour(juce::Colours::black.withAlpha(0.25f));
    g.fillRect(field.getX() + 1.0f, field.getY() + 1.0f, field.getWidth() - 2.0f, 1.0f);
    g.setColour(kRule);
    g.drawRoundedRectangle(field.reduced(0.5f), 3.0f, 1.0f);

    const bool modified = static_cast<bool>(box.getProperties().getWithDefault(kPresetModified, false));
    const float midY = field.getCentreY();
    float tx = field.getX() + 12.0f;
    if (modified) {
        g.setColour(kAmber);
        g.fillEllipse(field.getX() + 12.0f - 3.0f, midY - 3.0f, 6.0f, 6.0f);
        tx = field.getX() + 22.0f;
    }
    const juce::String all = box.getText();
    const int paren = all.indexOf(" (");
    const juce::String name = paren >= 0 ? all.substring(0, paren) : all;
    const juce::String cls = paren >= 0 ? all.substring(paren) : juce::String();
    const float baseline = field.getY() + 19.0f;
    const juce::Font nameFont = font(Weight::medium, 14.0f);
    text(g, name, tx, baseline, Weight::medium, 14.0f, kLegend);
    if (cls.isNotEmpty()) {
        const float nameW = juce::GlyphArrangement::getStringWidth(nameFont, name);
        const juce::Colour clsColour = cls.contains("hardware reference") ? kRefOn : kLegend2;
        text(g, cls, tx + nameW, baseline, Weight::medium, 14.0f, clsColour);
    }
    juce::Path chevron;
    const float cx = field.getRight() - 20.0f;
    chevron.startNewSubPath(cx, midY - 3.0f);
    chevron.lineTo(cx + 5.0f, midY + 3.0f);
    chevron.lineTo(cx + 10.0f, midY - 3.0f);
    g.setColour(kLegend2);
    g.strokePath(chevron, juce::PathStrokeType(1.5f));
    if (box.hasKeyboardFocus(false)) {
        juce::Path ring;
        ring.addRoundedRectangle(field.expanded(3.0f), 6.0f);
        paintFocusRing(g, ring);
    }
}

void PanelLookAndFeel::positionComboBoxText(juce::ComboBox&, juce::Label& label) {
    label.setBounds({});  // drawComboBox paints the name and its class in their own colours (§10)
}

juce::Font PanelLookAndFeel::getComboBoxFont(juce::ComboBox&) { return font(Weight::medium, 14.0f); }

juce::PopupMenu::Options PanelLookAndFeel::getOptionsForComboBoxPopupMenu(juce::ComboBox& box, juce::Label& label) {
    return LookAndFeel_V4::getOptionsForComboBoxPopupMenu(box, label).withStandardItemHeight(26);
}

void PanelLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height) {
    g.fillAll(kField);
    g.setColour(kRule);
    g.drawRect(0, 0, width, height, 1);
}

void PanelLookAndFeel::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool, bool,
                                         bool isHighlighted, bool isTicked, bool, const juce::String& itemText,
                                         const juce::String&, const juce::Drawable*, const juce::Colour*) {
    const juce::Rectangle<float> r = area.toFloat();
    if (isHighlighted) {
        g.setColour(kFieldSelected);
        g.fillRect(r);
    }
    if (isTicked) {
        g.setColour(kLegend);
        g.fillEllipse(r.getX() + 9.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
    }
    text(g, itemText, r.getX() + 22.0f, r.getY() + 18.0f, Weight::medium, 14.0f, kLegend);
}

void PanelLookAndFeel::getIdealPopupMenuItemSize(const juce::String& itemText, bool, int, int& idealWidth,
                                                 int& idealHeight) {
    idealHeight = 26;
    idealWidth = juce::roundToInt(juce::GlyphArrangement::getStringWidth(font(Weight::medium, 14.0f), itemText)) + 44;
}

juce::Font PanelLookAndFeel::getPopupMenuFont() { return font(Weight::medium, 14.0f); }

// §8 value text: a label drawn at its baseline, centred.
void PanelLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label) {
    const juce::var baseline = label.getProperties()[kLabelBaseline];
    if (baseline.isVoid()) {
        LookAndFeel_V4::drawLabel(g, label);
        return;
    }
    if (label.isBeingEdited()) return;
    g.setFont(label.getFont());
    g.setColour(label.findColour(juce::Label::textColourId));
    g.drawSingleLineText(label.getText(), label.getWidth() / 2, juce::roundToInt(static_cast<double>(baseline)),
                         juce::Justification::horizontallyCentred);
}

juce::Font PanelLookAndFeel::getLabelFont(juce::Label& label) { return label.getFont(); }

void PanelLookAndFeel::fillTextEditorBackground(juce::Graphics& g, int width, int height, juce::TextEditor&) {
    g.setColour(kWell);
    g.fillRoundedRectangle(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 2.0f);
}

void PanelLookAndFeel::drawTextEditorOutline(juce::Graphics& g, int width, int height, juce::TextEditor&) {
    g.setColour(kLegend);
    g.drawRoundedRectangle(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f, 2.0f, 1.0f);
}

// §9.4 the clear-failure button: 1 px red stroke, radius 11, 24 high.
void PanelLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour&, bool,
                                            bool down) {
    const juce::Rectangle<float> r = button.getLocalBounds().toFloat().reduced(4.0f);
    if (down) {
        g.setColour(kRed.withAlpha(0.15f));
        g.fillRoundedRectangle(r, 11.0f);
    }
    g.setColour(kRed);
    g.drawRoundedRectangle(r.reduced(0.5f), 11.0f, 1.0f);
    if (button.hasKeyboardFocus(false)) {
        juce::Path ring;
        ring.addRoundedRectangle(r.expanded(3.0f), 14.0f);
        paintFocusRing(g, ring);
    }
}

void PanelLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool) {
    const juce::Rectangle<float> r = button.getLocalBounds().toFloat();
    text(g, button.getButtonText(), r.getCentreX(), r.getCentreY() + 4.0f, Weight::medium, 12.0f, kLegend, Align::centre);
}

juce::Font PanelLookAndFeel::getTextButtonFont(juce::TextButton&, int) { return font(Weight::medium, 12.0f); }

// §4 the corner resizer: three diagonal 1 px legend2 lines at 40 %.
void PanelLookAndFeel::drawCornerResizer(juce::Graphics& g, int w, int h, bool, bool) {
    g.setColour(kLegend2.withAlpha(0.4f));
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    for (int i = 1; i <= 3; ++i) {
        const float d = fw * static_cast<float>(i) / 3.0f;
        g.drawLine(fw - d, fh, fw, fh - d, 1.0f);
    }
}

void PanelLookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& tip, int width, int height) {
    g.fillAll(kField);
    g.setColour(kRule);
    g.drawRect(0, 0, width, height, 1);
    g.setColour(kLegend);
    g.setFont(font(Weight::regular, 12.0f));
    g.drawFittedText(tip, juce::Rectangle<int>(width, height).reduced(8, 4), juce::Justification::centredLeft, 3);
}

juce::Rectangle<int> PanelLookAndFeel::getTooltipBounds(const juce::String& tip, juce::Point<int> screenPos,
                                                        juce::Rectangle<int> parentArea) {
    const float w = std::min(320.0f, juce::GlyphArrangement::getStringWidth(font(Weight::regular, 12.0f), tip) + 18.0f);
    const int lines = juce::jmax(1, juce::roundToInt(std::ceil(
                                        juce::GlyphArrangement::getStringWidth(font(Weight::regular, 12.0f), tip) / 300.0f)));
    const int width = juce::roundToInt(w), height = 10 + 16 * lines;
    return juce::Rectangle<int>(screenPos.x > parentArea.getCentreX() ? screenPos.x - (width + 12) : screenPos.x + 24,
                                screenPos.y > parentArea.getCentreY() ? screenPos.y - (height + 6) : screenPos.y + 6, width,
                                height)
        .constrainedWithin(parentArea);
}

}  // namespace acfx::plugin

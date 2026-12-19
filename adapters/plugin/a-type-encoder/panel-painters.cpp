// SPDX-License-Identifier: GPL-3.0-or-later
// panel-painters.cpp: the painters the A-type panel's own controls call (PanelLookAndFeel's second
// source): the lit button (§7), the level meter (§9.2), the ref meter (§9.1), the lamp (§9.3), the
// link pill and its chain (§11), the Level match pill and readout (§16), the segmented control
// (§12), rules, focus rings and the chevron.
// Every value is from docs/a-type-encoder/panel-visual-design.md.

#include "panel-look-and-feel.h"

#include "band-lamp-look.h"

#include <array>
#include <cmath>

namespace acfx::plugin {

using namespace panel;

namespace {

// A soft glow of `colour` under `path`: the path filled and blurred (JUCE's drop shadow, no offset).
void glow(juce::Graphics& g, const juce::Path& path, juce::Colour colour, float radius) {
    juce::DropShadow(colour, juce::jmax(1, juce::roundToInt(radius)), {0, 0}).drawForPath(g, path);
}

// §9.2 the level meter's scale: 0 to -24 dBFS over the top 96 px (4 px/dB), -24 to -60 over the
// bottom 64 px; clamped to the bar.
float meterY(juce::Rectangle<float> bar, double db) {
    if (!(db > -60.0)) return bar.getBottom();
    if (db >= 0.0) return bar.getY();
    if (db >= -24.0) return bar.getY() + static_cast<float>(-db) * 4.0f;
    return bar.getY() + 96.0f + static_cast<float>(-24.0 - db) * (64.0f / 36.0f);
}

juce::String dbLabel(int db) {
    if (db > 0) return "+" + juce::String(db);
    if (db < 0) return kMinus + juce::String(-db);
    return "0";
}

}  // namespace

void PanelLookAndFeel::paintFocusRing(juce::Graphics& g, const juce::Path& outline) const {
    juce::Path dashed;
    const std::array<float, 2> dashes{4.0f, 3.0f};
    juce::PathStrokeType(2.0f).createDashedStroke(dashed, outline, dashes.data(), 2);
    g.setColour(kLegend);
    g.fillPath(dashed);
}

void PanelLookAndFeel::paintVerticalRule(juce::Graphics& g, float x, float y0, float y1) const {
    g.setColour(kRule);
    g.fillRect(x, y0, 1.0f, y1 - y0);
    g.setColour(kRuleHighlight);
    g.fillRect(x + 1.0f, y0, 1.0f, y1 - y0);
}

void PanelLookAndFeel::paintHorizontalRule(juce::Graphics& g, float y, float x0, float x1) const {
    g.setColour(kRule);
    g.fillRect(x0, y, x1 - x0, 1.0f);
    g.setColour(kRuleHighlight);
    g.fillRect(x0, y + 1.0f, x1 - x0, 1.0f);
}

void PanelLookAndFeel::paintGroupRule(juce::Graphics& g, float y, float x0, float x1, float gap0, float gap1,
                                      const juce::String& label, float labelBaseline) const {
    juce::Path p;
    p.startNewSubPath(x0, y + 3.5f);
    p.lineTo(x0, y);
    p.lineTo(gap0, y);
    p.startNewSubPath(gap1, y);
    p.lineTo(x1, y);
    p.lineTo(x1, y + 3.5f);
    g.setColour(kLegend2);
    g.strokePath(p, juce::PathStrokeType(1.0f));
    text(g, label, 0.5f * (gap0 + gap1), labelBaseline, Weight::medium, 11.0f, kLegend2, Align::centre);
}

void PanelLookAndFeel::paintChevron(juce::Graphics& g, juce::Rectangle<float> box, bool open) const {
    const float x = box.getX(), cy = box.getCentreY();
    juce::Path p;
    if (open) {
        p.startNewSubPath(x, cy - 2.5f);
        p.lineTo(x + 5.0f, cy + 2.5f);
        p.lineTo(x + 10.0f, cy - 2.5f);
    } else {
        p.startNewSubPath(x + 3.0f, cy - 5.0f);
        p.lineTo(x + 8.0f, cy);
        p.lineTo(x + 3.0f, cy + 5.0f);
    }
    g.setColour(kLegend);
    g.strokePath(p, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// §7 The lit square button.
void PanelLookAndFeel::paintLitButton(juce::Graphics& g, juce::Rectangle<float> bezel, const LitButtonLook& look) const {
    const Lens& L = kLenses[look.lens];
    const LampPaint lamp =
        lampPaint(L, look.carriesActivity ? LampKind::band : LampKind::nrInOut, look.on, look.activity, look.pressed);
    if (lamp.haloPainted) {  // §7.3: painted before the bezel so it spills around it
        juce::Path halo;
        halo.addRoundedRectangle(bezel.withSizeKeepingCentre(64.0f, 64.0f), 6.0f);
        glow(g, halo, L.lens.withAlpha(lamp.haloOpacity), lamp.haloRadius);
    }
    g.setColour(kBezel);
    g.fillRoundedRectangle(bezel, 5.0f);
    g.setColour(juce::Colours::white.withAlpha(look.hover ? 0.14f : 0.07f));
    g.drawRoundedRectangle(bezel.reduced(0.5f), 4.5f, 1.0f);

    const juce::Rectangle<float> lens = bezel.reduced(6.0f).translated(0.0f, look.pressed ? 1.0f : 0.0f);
    if (lamp.lit) {
        juce::ColourGradient fill(lamp.stops[0], lens.getCentre(), lamp.stops[2],
                                  lens.getCentre().translated(0.72f * lens.getWidth(), 0.0f), true);
        fill.addColour(0.6, lamp.stops[1]);
        g.setGradientFill(fill);
    } else {
        g.setGradientFill(juce::ColourGradient(L.unlit.interpolatedWith(juce::Colours::white, 0.1f), lens.getTopLeft(), L.unlit,
                                               lens.getBottomLeft(), false));
    }
    g.fillRoundedRectangle(lens, 2.0f);
    // Concentric ring texture at insets 5, 10, 15, 20 (stroke centres half a pixel in).
    g.setColour(juce::Colours::white.withAlpha(lamp.ringAlpha));
    const std::array<float, 4> radii{1.75f, 1.5f, 1.25f, 1.0f};
    for (std::size_t i = 0; i < 4; ++i) {
        const float inset = 5.5f + 5.0f * static_cast<float>(i);
        g.drawRoundedRectangle(lens.reduced(inset), lamp.lit ? radii[i] : 1.0f, 1.0f);
    }
    if (lamp.veil) {  // §7.7: a band's press reads even at rest or off; over the fill and rings, under the gloss
        g.setColour(juce::Colours::black.withAlpha(0.12f));
        g.fillRoundedRectangle(lens, 2.0f);
    }
    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.14f), lens.getTopLeft(),
                                           juce::Colours::white.withAlpha(0.0f),
                                           lens.getTopLeft().translated(0.0f, 0.45f * lens.getHeight()), false));
    g.fillRoundedRectangle(lens, 2.0f);
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawRoundedRectangle(lens.reduced(0.5f), 2.0f, 1.0f);
    if (look.keyboardFocus) {
        juce::Path ring;
        ring.addRoundedRectangle(bezel.expanded(4.0f), 8.0f);
        paintFocusRing(g, ring);
    }
}

// §9.2 Input and output level meters.
void PanelLookAndFeel::paintLevelMeter(juce::Graphics& g, juce::Rectangle<float> bar, const LevelMeterLook& look) const {
    text(g, look.caption, bar.getCentreX(), bar.getY() - 12.0f, Weight::medium, 12.0f, kLegend2, Align::centre);
    const juce::Rectangle<float> lamp(bar.getX(), bar.getY() - 8.0f, bar.getWidth(), 5.0f);
    if (look.clipLit) {
        juce::Path p;
        p.addRoundedRectangle(lamp, 1.0f);
        glow(g, p, kRed, 3.0f);
    }
    g.setColour(look.clipLit ? kRed : kClipDark);
    g.fillRoundedRectangle(lamp, 1.0f);

    g.setColour(kWell);
    g.fillRoundedRectangle(bar, 1.0f);
    const float top = meterY(bar, look.rmsDb);
    const float amberEdge = meterY(bar, -6.0);
    if (top < bar.getBottom()) {
        g.setColour(kMeterFill);
        g.fillRect(bar.getX(), std::max(top, amberEdge), bar.getWidth(), bar.getBottom() - std::max(top, amberEdge));
        if (top < amberEdge) {
            g.setColour(kAmber);
            g.fillRect(bar.getX(), top, bar.getWidth(), amberEdge - top);
        }
    }
    if (look.peakDb > -60.0) {
        g.setColour(juce::Colours::white);
        g.fillRect(bar.getX(), meterY(bar, look.peakDb), bar.getWidth(), 2.0f);
    }
    g.setColour(kAmber.withAlpha(0.10f));
    g.fillRect(bar.getX(), bar.getY(), bar.getWidth(), amberEdge - bar.getY());

    const std::array<int, 8> marks{0, -6, -12, -18, -24, -36, -48, -60};
    for (int db : marks) {
        const float y = meterY(bar, static_cast<double>(db));
        const float tx = look.scaleOnLeft ? bar.getX() - 5.0f : bar.getRight() + 2.0f;
        g.setColour(kTick);
        g.fillRect(tx, y, 3.0f, 1.0f);
        if (look.scaleOnLeft)
            text(g, dbLabel(db), bar.getX() - 8.0f, y + 3.5f, Weight::regular, 10.0f, kLegend2, Align::right);
        else
            text(g, dbLabel(db), bar.getRight() + 8.0f, y + 3.5f, Weight::regular, 10.0f, kLegend2, Align::left);
    }
}

float PanelLookAndFeel::refMeterX(double vuDb) noexcept {
    const double db = !(vuDb > -20.0) ? -20.0 : vuDb > 3.0 ? 3.0 : vuDb;
    const double top = std::pow(10.0, 3.0 / 20.0);
    return static_cast<float>(300.0 + (std::pow(10.0, db / 20.0) - 0.1) / (top - 0.1) * 200.0);
}

// §9.1 The ref-level meter (edgewise: a straight scale, a vertical needle).
void PanelLookAndFeel::paintRefMeter(juce::Graphics& g, juce::Point<float> origin, double vuDb) const {
    const float ox = origin.x - 288.0f, oy = origin.y - 62.0f;
    g.setColour(kBezel);
    g.fillRoundedRectangle(288.0f + ox, 62.0f + oy, 224.0f, 56.0f, 4.0f);
    g.setColour(kWell);
    g.fillRoundedRectangle(290.0f + ox, 64.0f + oy, 220.0f, 52.0f, 3.0f);

    struct Mark {
        int db;
        bool major, labelled;
    };
    const std::array<Mark, 11> marks{{{-20, true, true},
                                      {-10, true, true},
                                      {-7, false, true},
                                      {-5, true, true},
                                      {-3, false, true},
                                      {-2, false, false},
                                      {-1, false, false},
                                      {0, true, true},
                                      {1, false, false},
                                      {2, false, false},
                                      {3, true, true}}};
    const float x0 = refMeterX(0.0) + ox;
    for (const Mark& m : marks) {
        const float x = refMeterX(static_cast<double>(m.db)) + ox;
        const juce::Colour ink = m.db > 0 ? kRed : kLegend;
        g.setColour(ink);
        const float w = m.db == 0 ? 1.5f : 1.0f;
        g.fillRect(x - 0.5f * w, 70.0f + oy, w, m.major ? 10.0f : 6.0f);
        if (m.labelled)
            text(g, dbLabel(m.db), x, 94.0f + oy, m.db == 0 ? Weight::semiBold : Weight::regular, 10.0f, ink, Align::centre);
    }
    g.setColour(kLegend);
    g.fillRect(300.0f + ox, 70.0f + oy, x0 - (300.0f + ox), 1.0f);
    g.setColour(kRed);
    g.fillRect(x0, 69.0f + oy, 500.0f + ox - x0, 2.0f);
    // Needle, then the calibration pointer under the 0 mark.
    g.setColour(kLegend);
    g.fillRect(refMeterX(vuDb) + ox - 0.75f, 67.0f + oy, 1.5f, 46.0f);
    juce::Path pointer;
    pointer.addTriangle(x0, 121.0f + oy, x0 - 4.5f, 128.0f + oy, x0 + 4.5f, 128.0f + oy);
    g.fillPath(pointer);
}

// §9.3 The reference lamp.
void PanelLookAndFeel::paintLamp(juce::Graphics& g, juce::Point<float> c, bool lit) const {
    const juce::Rectangle<float> disc(c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
    if (lit) {
        juce::Path p;
        p.addEllipse(disc);
        glow(g, p, kRefOn.withAlpha(0.6f), 6.0f);
        g.setColour(kRefOn);
        g.fillEllipse(disc);
    } else {
        g.setColour(kRefOff);
        g.fillEllipse(disc);
        g.setColour(kRefOffStroke);
        g.drawEllipse(disc.reduced(0.5f), 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawEllipse(disc.reduced(1.0f), 1.0f);
    }
    text(g, "ref", c.x + 12.0f, c.y + 5.0f, Weight::medium, 13.0f, lit ? kLegend : kLegend2);
}

// §11 The link pill and its chain icon.
void PanelLookAndFeel::paintLinkPill(juce::Graphics& g, juce::Rectangle<float> pill, LinkState state,
                                     bool keyboardFocus) const {
    g.setColour(kField);
    g.fillRoundedRectangle(pill, 11.0f);
    g.setColour(kRule);
    g.drawRoundedRectangle(pill.reduced(0.5f), 10.5f, 1.0f);

    const bool whole = state != LinkState::off;
    const float ax = whole ? 8.75f : 5.75f, bx = whole ? 13.75f : 18.25f;
    juce::Path chain;
    chain.addRoundedRectangle(pill.getX() + ax, pill.getY() + 7.75f, 9.5f, 6.5f, 3.25f);
    chain.addRoundedRectangle(pill.getX() + bx, pill.getY() + 7.75f, 9.5f, 6.5f, 3.25f);
    const juce::PathStrokeType stroke(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const juce::Colour ink = state == LinkState::off ? kLegend2 : state == LinkState::on ? kChainOn : kAmber;
    if (whole) {
        juce::Path outline;
        stroke.createStrokedPath(outline, chain);
        glow(g, outline, ink.withAlpha(0.7f), 6.0f);
    }
    g.setColour(ink);
    g.strokePath(chain, stroke);
    text(g, "link", pill.getX() + 31.0f, pill.getY() + 15.5f, Weight::medium, 13.0f, whole ? kLegend : kLegend2);
    if (keyboardFocus) {
        juce::Path ring;
        ring.addRoundedRectangle(pill.expanded(3.0f), 14.0f);
        paintFocusRing(g, ring);
    }
}

// §16 The Level match pill: the link pill's body, a lamp in NR's white, the legend.
void PanelLookAndFeel::paintLevelMatchPill(juce::Graphics& g, juce::Rectangle<float> pill, bool on,
                                           bool keyboardFocus) const {
    g.setColour(kField);
    g.fillRoundedRectangle(pill, 11.0f);
    g.setColour(kRule);
    g.drawRoundedRectangle(pill.reduced(0.5f), 10.5f, 1.0f);
    const juce::Point<float> c{pill.getX() + 12.0f, pill.getCentreY()};
    juce::Path lamp;
    lamp.addEllipse(c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
    if (on) {
        glow(g, lamp, kChainOn.withAlpha(0.7f), 6.0f);
        g.setColour(kChainOn);
        g.fillPath(lamp);
    } else {
        g.setColour(kLenses[kNrLens].unlit);
        g.fillPath(lamp);
        g.setColour(kRefOffStroke);
        g.strokePath(lamp, juce::PathStrokeType(1.0f));
    }
    text(g, "level match", pill.getX() + 22.0f, pill.getY() + 15.5f, Weight::medium, 12.0f, on ? kLegend : kLegend2);
    if (keyboardFocus) {
        juce::Path ring;
        ring.addRoundedRectangle(pill.expanded(3.0f), 14.0f);
        paintFocusRing(g, ring);
    }
}

// §16 The Level match readout: dim (legend2) while NR is in, bright (legend) while NR is out.
void PanelLookAndFeel::paintLevelMatchReadout(juce::Graphics& g, juce::Rectangle<float> box, const juce::String& s,
                                              bool bright, bool keyboardFocus) const {
    text(g, s, box.getCentreX(), box.getY() + 12.0f, Weight::regular, 12.0f, bright ? kLegend : kLegend2, Align::centre);
    if (keyboardFocus) {
        juce::Path ring;
        ring.addRoundedRectangle(box.reduced(2.0f), 3.0f);
        paintFocusRing(g, ring);
    }
}

// §12 The stereo-link two-segment control.
void PanelLookAndFeel::paintSegmented(juce::Graphics& g, juce::Rectangle<float> box, const SegmentedLook& look) const {
    if (!look.enabled) g.beginTransparencyLayer(0.4f);
    g.setColour(kField);
    g.fillRoundedRectangle(box, 3.0f);
    const float half = 0.5f * box.getWidth();
    const juce::Rectangle<float> sel = look.selected == 0 ? box.withWidth(half) : box.withTrimmedLeft(half);
    g.setColour(kFieldSelected);
    g.fillRoundedRectangle(sel.reduced(1.0f), 2.0f);
    g.setColour(kRule);
    g.drawRoundedRectangle(box.reduced(0.5f), 3.0f, 1.0f);
    g.fillRect(box.getX() + half - 0.5f, box.getY(), 1.0f, box.getHeight());
    const float baseline = box.getY() + 16.0f;
    text(g, look.left, box.getX() + 0.5f * half, baseline, Weight::medium, 12.0f, look.selected == 0 ? kLegend : kLegend2,
         Align::centre);
    text(g, look.right, box.getX() + 1.5f * half, baseline, Weight::medium, 12.0f, look.selected == 1 ? kLegend : kLegend2,
         Align::centre);
    if (!look.enabled) g.endTransparencyLayer();
    if (look.keyboardFocus) {
        juce::Path ring;
        ring.addRoundedRectangle(box.expanded(3.0f), 6.0f);
        paintFocusRing(g, ring);
    }
}

}  // namespace acfx::plugin

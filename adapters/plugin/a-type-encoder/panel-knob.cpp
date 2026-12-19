// SPDX-License-Identifier: GPL-3.0-or-later
// panel-knob.cpp: an A-type panel knob (panel-knob.h).

#include "panel-knob.h"

#include <cmath>

namespace acfx::plugin {

using namespace panel;

namespace {

constexpr float kStartAngle = juce::MathConstants<float>::pi * 1.25f;  // -135 deg from 12 o'clock
constexpr float kEndAngle = juce::MathConstants<float>::pi * 2.75f;    // +135 deg
constexpr double kDragPixels = 250.0;                                  // §8: full travel
constexpr int kWidth = 120;

juce::String signedFixed(float v, int decimals) {
    const float rounded = static_cast<float>(std::round(static_cast<double>(v) * std::pow(10.0, decimals)) /
                                             std::pow(10.0, decimals));
    if (rounded > 0.0f) return "+" + juce::String(rounded, decimals);
    if (rounded < 0.0f) return kMinus + juce::String(-rounded, decimals);
    return juce::String(0.0f, decimals);
}

}  // namespace

juce::String formatDecibels(float plain) { return signedFixed(plain, 1) + " dB"; }

juce::String formatDbfs(float plain) {
    const juce::String s = signedFixed(plain, 1);
    return (s.startsWith("+") ? s.substring(1) : s) + " dBFS";
}

juce::String formatPercent(float plain) { return juce::String(juce::roundToInt(plain)) + " %"; }

juce::String formatRatio(float plain) {
    return juce::String(plain, 2) + juce::String::charToString(static_cast<juce::juce_wchar>(0x00d7));
}

PanelSlider::PanelSlider() : juce::Slider(juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox) {
    setRotaryParameters(kStartAngle, kEndAngle, true);
    setScrollWheelEnabled(true);
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
}

void PanelSlider::mouseDown(const juce::MouseEvent& e) {
    juce::Slider::mouseDown(e);
    anchorProportion_ = valueToProportionOfLength(getValue());
    anchorY_ = e.position.y;
    anchorFine_ = e.mods.isShiftDown();
}

// §8: vertical drag, 250 px for the full travel; Shift for fine (x0.1), re-anchored when Shift
// changes mid-drag so the knob never jumps.
void PanelSlider::mouseDrag(const juce::MouseEvent& e) {
    if (!isEnabled() || e.mods.isPopupMenu()) return;
    const bool fine = e.mods.isShiftDown();
    if (fine != anchorFine_) {
        anchorProportion_ = valueToProportionOfLength(getValue());
        anchorY_ = e.position.y;
        anchorFine_ = fine;
    }
    const double delta = static_cast<double>(anchorY_ - e.position.y) / kDragPixels * (fine ? 0.1 : 1.0);
    const double proportion = juce::jlimit(0.0, 1.0, anchorProportion_ + delta);
    setValue(proportionOfLengthToValue(proportion), juce::sendNotificationSync);
}

// §8: arrow keys step 1 % of the range, Shift 0.1 %, as one gesture each.
bool PanelSlider::keyPressed(const juce::KeyPress& key) {
    const int code = key.getKeyCode();
    const bool up = code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey;
    const bool down = code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey;
    if (code == juce::KeyPress::returnKey && onEntryKey) {
        onEntryKey();
        return true;
    }
    if (!up && !down) return juce::Slider::keyPressed(key);
    const double step = key.getModifiers().isShiftDown() ? 0.001 : 0.01;
    const double proportion = juce::jlimit(0.0, 1.0, valueToProportionOfLength(getValue()) + (up ? step : -step));
    const ScopedDragNotification gesture(*this);
    setValue(proportionOfLengthToValue(proportion), juce::sendNotificationSync);
    return true;
}

void PanelSlider::focusGained(FocusChangeType) {
    getProperties().set(kKnobKeyboardFocus, true);
    repaint();
}

void PanelSlider::focusLost(FocusChangeType) {
    getProperties().set(kKnobKeyboardFocus, false);
    repaint();
}

PanelKnob::PanelKnob(PanelLookAndFeel& lookAndFeel, juce::RangedAudioParameter& parameter,
                     const ParameterDescriptor& descriptor, float referencePlain, Style style,
                     std::function<juce::String(float)> format, const juce::String& accessibleTitle)
    : lookAndFeel_(lookAndFeel),
      parameter_(parameter),
      descriptor_(descriptor),
      style_(std::move(style)),
      format_(std::move(format)) {
    auto& props = slider_.getProperties();
    props.set(kKnobCapRadius, static_cast<double>(style_.capRadius));
    props.set(kKnobReference, static_cast<double>(normalize(descriptor_, referencePlain)));
    props.set(kKnobTicks, style_.ticks);
    slider_.setTitle(accessibleTitle);
    slider_.setDescription(accessibleTitle + ": drag, scroll, or use the arrow keys; double-click for the reference");
    slider_.onDragStart = [this] { inUserGesture_ = true; };
    slider_.onDragEnd = [this] {
        inUserGesture_ = false;
        if (onUserGestureEnd) onUserGestureEnd();
    };
    slider_.onValueChange = [this] { valueChanged(); };
    addAndMakeVisible(slider_);

    value_.getProperties().set(kLabelBaseline, 13.0);
    value_.setFont(lookAndFeel_.font(Weight::regular, 13.0f));
    value_.setJustificationType(juce::Justification::centred);
    value_.setEditable(true, true, false);
    // §13: the knob takes the Tab focus, not its value; Return on the focused knob opens the entry
    // (keyboard route), and closing it (Return commits, Escape discards) gives the focus back.
    value_.setWantsKeyboardFocus(false);
    slider_.onEntryKey = [this] {
        if (!isEnabled()) return;
        keyboardEntry_ = true;
        value_.showEditor();
    };
    // Only a close from within the entry (Return or Escape: the focus is still in this knob) gives
    // the focus back; a close because the user moved the focus elsewhere leaves it there.
    value_.onEditorHide = [this] {
        if (!keyboardEntry_) return;
        keyboardEntry_ = false;
        juce::Component* focused = juce::Component::getCurrentlyFocusedComponent();
        if (focused == nullptr || isParentOf(focused)) slider_.grabKeyboardFocus();
    };
    value_.setColour(juce::Label::textWhenEditingColourId, kLegend);
    value_.setColour(juce::Label::backgroundWhenEditingColourId, kWell);
    value_.setColour(juce::Label::outlineWhenEditingColourId, kLegend);
    value_.setTitle(accessibleTitle + " value");
    value_.onTextChange = [this] {
        enterText(value_.getText());
        refreshValueText();
    };
    value_.onEditorShow = [this] {
        if (auto* editor = value_.getCurrentTextEditor()) {
            editor->setJustification(juce::Justification::centred);
            editor->selectAll();
        }
    };
    addAndMakeVisible(value_);
    addMouseListener(this, true);

    attachment_ = std::make_unique<juce::SliderParameterAttachment>(parameter_, slider_);
    // The value text shown and reported to accessibility is the panel's (§3, §13); typed text is
    // still read by the attachment's valueFromTextFunction, the parameter's own conversion.
    slider_.textFromValueFunction = [this](double norm) {
        return format_(denormalize(descriptor_, static_cast<float>(norm)));
    };
    currentPlain_ = previousPlain_ = denormalize(descriptor_, static_cast<float>(slider_.getValue()));
    const int half = sliderSide() / 2;
    setSize(kWidth, half + style_.valueOffset + 6);
    refreshValueText();
}

PanelKnob::~PanelKnob() { removeMouseListener(this); }

int PanelKnob::sliderSide() const { return 2 * juce::roundToInt(style_.capRadius + 18.0f); }

void PanelKnob::placeAt(juce::Point<int> centre) { setTopLeftPosition(centre.x - kWidth / 2, centre.y - sliderSide() / 2); }

void PanelKnob::resized() {
    const int side = sliderSide();
    slider_.setBounds((kWidth - side) / 2, 0, side, side);
    value_.setBounds(20, side / 2 + style_.valueOffset - 13, kWidth - 40, 18);
}

void PanelKnob::enterText(const juce::String& typed) {
    juce::String t = typed.trim().replace(kMinus, "-");
    if (t.endsWithIgnoreCase("dBFS")) t = t.dropLastCharacters(2);
    if (!slider_.valueFromTextFunction) return;
    const double norm = slider_.valueFromTextFunction(t);
    const juce::Slider::ScopedDragNotification gesture(slider_);
    slider_.setValue(norm, juce::sendNotificationSync);
}

void PanelKnob::valueChanged() {
    previousPlain_ = currentPlain_;
    currentPlain_ = denormalize(descriptor_, static_cast<float>(slider_.getValue()));
    refreshValueText();
    if (inUserGesture_ && onUserChange) onUserChange();
}

// §8: idle legend2, legend while hovered, dragged or focused.
void PanelKnob::refreshValueText() {
    const bool active = isMouseOver(true) || slider_.isMouseButtonDown() || slider_.hasKeyboardFocus(false) ||
                        value_.isBeingEdited();
    value_.setColour(juce::Label::textColourId, active ? kLegend : kLegend2);
    value_.setText(format_(currentPlain_), juce::dontSendNotification);
    repaint();
}

void PanelKnob::paint(juce::Graphics& g) {
    const float cx = static_cast<float>(kWidth) * 0.5f;
    const float baseline = static_cast<float>(sliderSide() / 2 + style_.nameOffset);
    if (!style_.swatch) {
        lookAndFeel_.text(g, style_.name, cx, baseline, Weight::medium, 14.0f, kLegend, PanelLookAndFeel::Align::centre);
        return;
    }
    // §12: a 7 x 7 lens-colour swatch (radius 1) plus the band number.
    const float textW = juce::GlyphArrangement::getStringWidth(lookAndFeel_.font(Weight::medium, 14.0f), style_.name);
    const float total = 7.0f + 4.0f + textW;
    const float x0 = cx - 0.5f * total;
    g.setColour(*style_.swatch);
    g.fillRoundedRectangle(x0, baseline - 8.5f, 7.0f, 7.0f, 1.0f);
    lookAndFeel_.text(g, style_.name, x0 + 11.0f, baseline, Weight::medium, 14.0f, kLegend);
}

}  // namespace acfx::plugin

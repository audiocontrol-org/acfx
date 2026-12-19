// SPDX-License-Identifier: GPL-3.0-or-later
// lit-button.cpp: the A-type panel's lit square button (lit-button.h).

#include "lit-button.h"

#include <cmath>

namespace acfx::plugin {

LitButton::LitButton(PanelLookAndFeel& lookAndFeel, juce::RangedAudioParameter& parameter, std::size_t lens,
                     bool litWhenParameterOff, bool carriesActivity, const juce::String& title,
                     const juce::String& litMeaning)
    : juce::Button(title),
      lookAndFeel_(lookAndFeel),
      parameter_(parameter),
      lens_(lens),
      litWhenParameterOff_(litWhenParameterOff),
      carriesActivity_(carriesActivity),
      attachment_(parameter, [this](float value) {
          const bool paramOn = value >= 0.5f;
          setToggleState(paramOn != litWhenParameterOff_, juce::dontSendNotification);
          if (!getToggleState()) activity_ = 0.0f;  // §7.1: a band that is off shows no activity
          repaint();
      }) {
    setTitle(title);
    setDescription(litMeaning);
    setTooltip(title + ": " + litMeaning);
    // Toggleable (so accessibility reports it checkable and its state), but the click does not
    // flip the state itself: the parameter does, through the attachment.
    setToggleable(true);
    setClickingTogglesState(false);
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
    setSize(kBezel + 2 * kMargin, kBezel + 2 * kMargin);
    attachment_.sendInitialUpdate();
}

LitButton::~LitButton() = default;

void LitButton::placeBezelAt(juce::Point<int> bezelTopLeft) {
    setTopLeftPosition(bezelTopLeft.x - kMargin, bezelTopLeft.y - kMargin);
}

juce::Rectangle<float> LitButton::bezelBounds() const {
    return juce::Rectangle<float>(static_cast<float>(kMargin), static_cast<float>(kMargin), static_cast<float>(kBezel),
                                  static_cast<float>(kBezel));
}

bool LitButton::hitTest(int x, int y) { return bezelBounds().contains(static_cast<float>(x), static_cast<float>(y)); }

void LitButton::stepActivity(float target, double dtSeconds, bool nrOut) {
    if (!getToggleState()) {
        if (activity_ > 0.0f) repaint();
        activity_ = 0.0f;
        return;
    }
    const float wanted = nrOut ? 0.0f : juce::jlimit(0.0f, 1.0f, target);
    const double tau = wanted > activity_ ? 0.030 : 0.300;
    const float k = static_cast<float>(1.0 - std::exp(-std::max(0.0, dtSeconds) / tau));
    float next = activity_ + (wanted - activity_) * k;
    if (next < 1.0e-4f) next = 0.0f;  // settles at exactly none
    if (std::fabs(next - activity_) > 1.0e-4f || (next <= 0.0f && activity_ > 0.0f)) repaint();
    activity_ = next;
}

// The new value comes from the parameter, not the button's state: a screen reader's toggle action
// (JUCE's ButtonAccessibilityHandler) flips the state before the click arrives. Flipping the
// parameter flips the lit state for NR in-out too (lit is Bypass off).
void LitButton::clicked() { attachment_.setValueAsCompleteGesture(parameter_.getValue() >= 0.5f ? 0.0f : 1.0f); }

bool LitButton::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey) {
        clicked();
        return true;
    }
    return false;
}

void LitButton::paintButton(juce::Graphics& g, bool highlighted, bool down) {
    LitButtonLook look;
    look.lens = lens_;
    look.on = getToggleState();
    look.carriesActivity = carriesActivity_;
    look.activity = carriesActivity_ ? activity_ : 0.0f;
    look.pressed = down;
    look.hover = highlighted;
    look.keyboardFocus = hasKeyboardFocus(false);
    lookAndFeel_.paintLitButton(g, bezelBounds(), look);
}

}  // namespace acfx::plugin

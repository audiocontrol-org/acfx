// SPDX-License-Identifier: GPL-3.0-or-later
// panel-footer.cpp: the A-type panel's footer (panel-footer.h).

#include "panel-footer.h"

namespace acfx::plugin {

using namespace panel;
using Align = PanelLookAndFeel::Align;

namespace {

constexpr float kBaseline = 447.0f - 424.0f;  // §6: status baseline 447 on the face

// §9.4. The failure's wording follows what the effect does (core/effects/a-type-encoder/README.md,
// "Failure handling"): the failed channel's wet output is silenced for the rest of that block, the
// engine is restored at the next block, and only the flag stays until cleared. The channel is the
// meter frame's failedChannel, shown 1-based ("channel 1" is the left of a stereo pair).
juce::String textFor(PanelFooter::Status s, int failedChannel) {
    switch (s) {
    case PanelFooter::Status::none: return {};
    case PanelFooter::Status::within: return "real-time: within this machine's measured limit";
    case PanelFooter::Status::unmeasured: return "real-time: unmeasured on this machine";
    case PanelFooter::Status::warning: return "real-time: close to this machine's measured limit";
    case PanelFooter::Status::failure:
        return "Solve failed on channel " + juce::String(failedChannel + 1) +
               ": the encoder silenced the rest of that block, then restored itself.";
    case PanelFooter::Status::channelMismatch:
        return "Channel layout does not match the encoder (mono or stereo only).";
    }
    return {};
}

bool hasDot(PanelFooter::Status s) {
    return s == PanelFooter::Status::warning || s == PanelFooter::Status::failure ||
           s == PanelFooter::Status::channelMismatch;
}

}  // namespace

AdvancedDisclosure::AdvancedDisclosure(PanelLookAndFeel& lookAndFeel) : juce::Button("advanced"), lookAndFeel_(lookAndFeel) {
    setTitle("advanced");
    setDescription("Show or hide the advanced controls");
    setTooltip("Advanced: reference, detector timing, correction gains, stereo link");
    setToggleable(true);  // accessibility reports open / closed (setOpen keeps the state)
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
}

void AdvancedDisclosure::setOpen(bool open) {
    open_ = open;
    setToggleState(open, juce::dontSendNotification);
    repaint();
}

bool AdvancedDisclosure::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey) {
        if (onClick) onClick();
        return true;
    }
    return false;
}

// §12: "advanced" right-aligned at x 764, the chevron at x 770-780; hit area 100 x 28.
void AdvancedDisclosure::paintButton(juce::Graphics& g, bool, bool) {
    const float baseline = kBaseline - static_cast<float>(getY());
    lookAndFeel_.text(g, "advanced", 80.0f, baseline, Weight::medium, 13.0f, kLegend, Align::right);
    lookAndFeel_.paintChevron(g, {86.0f, baseline - 9.5f, 10.0f, 10.0f}, open_);
    if (hasKeyboardFocus(false)) {
        juce::Path ring;
        ring.addRoundedRectangle(getLocalBounds().toFloat().reduced(2.0f), 4.0f);
        lookAndFeel_.paintFocusRing(g, ring);
    }
}

PanelFooter::PanelFooter(PanelLookAndFeel& lookAndFeel)
    : lookAndFeel_(lookAndFeel), clear_("Clear failure"), disclosure_(lookAndFeel) {
    setTitle("status");
    clear_.setTitle("Clear failure");
    clear_.setDescription("Clear the solve-failure message after reading it");
    clear_.setTooltip("Clear the failure flag (the encoder already restored itself)");
    clear_.setMouseClickGrabsKeyboardFocus(false);
    clear_.onClick = [this] {
        if (onClearFailure) onClearFailure();
    };
    addChildComponent(clear_);
    addAndMakeVisible(disclosure_);
    setSize(800, kHeight);
}

void PanelFooter::update(const MeterReading& r) {
    if (r.frames == 0) return;
    Status s = Status::within;
    if (r.failed) s = Status::failure;
    else if (r.channelMismatch) s = Status::channelMismatch;
    else if (r.warning == a_type_encoder_effect::RealtimeWarning::warning) s = Status::warning;
    else if (r.warning == a_type_encoder_effect::RealtimeWarning::unmeasured) s = Status::unmeasured;
    const int channel = s == Status::failure ? r.failedChannel : -1;
    if (s == status_ && channel == failedChannel_) return;
    status_ = s;
    failedChannel_ = channel;
    setDescription(statusText());
    clear_.setVisible(s == Status::failure);
    resized();
    repaint();
}

juce::String PanelFooter::statusText() const { return textFor(status_, failedChannel_); }

void PanelFooter::resized() {
    disclosure_.setBounds(684, 4, 100, 28);
    const float textX = hasDot(status_) ? 28.0f : 16.0f;
    const float textW = juce::GlyphArrangement::getStringWidth(lookAndFeel_.font(Weight::regular, 12.0f), statusText());
    const float buttonW = juce::GlyphArrangement::getStringWidth(lookAndFeel_.font(Weight::medium, 12.0f), clear_.getButtonText()) +
                          24.0f;
    // The button (24 high, 12 px after the text), 4 px of room round it for the focus ring.
    clear_.setBounds(juce::roundToInt(textX + textW + 12.0f) - 4, 6 - 4, juce::roundToInt(buttonW) + 8, 24 + 8);
}

void PanelFooter::paint(juce::Graphics& g) {
    lookAndFeel_.paintHorizontalRule(g, 0.0f, 0.0f, 800.0f);
    if (status_ == Status::none) return;
    float x = 16.0f;
    if (hasDot(status_)) {
        g.setColour(status_ == Status::failure ? kRed : kAmber);
        g.fillEllipse(16.0f, kBaseline - 7.0f, 6.0f, 6.0f);
        x = 28.0f;
    }
    const juce::Colour ink = status_ == Status::warning ? kAmber
                             : (status_ == Status::failure || status_ == Status::channelMismatch) ? kLegend
                                                                                                  : kLegend2;
    lookAndFeel_.text(g, statusText(), x, kBaseline, Weight::regular, 12.0f, ink);
}

}  // namespace acfx::plugin

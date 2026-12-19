// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// advanced-section.h: the A-type panel's advanced drawer (design §12): reference, detector timing,
// band 1-4 correction gain, stereo link; each under the main control it qualifies. 800 x 180,
// inserted at face y 424 when open. The stereo-link two-segment control is disabled (shown, not
// operable, still in the accessibility tree) in mono, following the host's layout while the panel is open.

#include "bound-control.h"
#include "build-label.h"
#include "panel-knob.h"
#include "panel-look-and-feel.h"
#include "panel-parameters.h"

#include <array>
#include <memory>

namespace acfx::plugin {

class StereoLinkControl final : public juce::Component, public juce::SettableTooltipClient, public BoundControl {
public:
    // §12: the box, x 628-780 (centred on the output column, 704), y 480-504: two 76 px segments,
    // so "independent" in 12 Medium has at least 8 px each side.
    static constexpr int kBoxX = 628, kBoxWidth = 152, kBoxHeight = 24;
    StereoLinkControl(PanelLookAndFeel& lookAndFeel, juce::RangedAudioParameter& parameter);
    juce::String parameterId() const override { return parameter_.getParameterID(); }
    int selected() const noexcept { return selected_; }
    void select(int index);  // as a user's click: one complete gesture

    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    void enablementChanged() override { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    juce::Rectangle<float> box() const { return getLocalBounds().toFloat().reduced(4.0f); }

    PanelLookAndFeel& lookAndFeel_;
    juce::RangedAudioParameter& parameter_;
    int selected_ = 0;
    juce::ParameterAttachment attachment_;
};

class AdvancedSection final : public juce::Component {
public:
    static constexpr int kHeight = 180;

    AdvancedSection(PanelLookAndFeel& lookAndFeel, const PanelParameters& parameters, bool mono);
    ~AdvancedSection() override;

    void paint(juce::Graphics&) override;

    // The host's layout (the editor's timer, when the channel count changes): in mono the
    // stereo-link control is disabled and the "not used in mono" caption shows.
    void setMono(bool mono);
    bool monoCaptionShown() const noexcept { return mono_; }

    // Focus order (§13): after the main face's controls, from `first`.
    void setFocusOrderFrom(int first);

    // The build identifier in the drawer's bottom-right corner (§17).
    BuildLabel& buildLabel() noexcept { return buildLabel_; }

private:
    PanelLookAndFeel& lookAndFeel_;
    bool mono_;
    std::unique_ptr<PanelKnob> reference_, timing_;
    std::array<std::unique_ptr<PanelKnob>, 4> correction_;
    StereoLinkControl stereoLink_;
    BuildLabel buildLabel_;
};

}  // namespace acfx::plugin

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// panel-knob.h: an A-type panel knob (input, amount, output; the advanced knobs), its behaviour
// only (design §8): a rotary slider bound to its host parameter (SliderParameterAttachment: begin
// and end gestures), vertical drag (250 px for full travel, Shift for x0.1), scroll wheel,
// double-click to the default (the reference position), arrow keys (1 % of the range, Shift
// 0.1 %), the name and the value text under it, and an inline text entry read through the
// parameter's own text conversion. Painting: PanelLookAndFeel::drawRotarySlider and drawLabel.
//
// User changes (a change the slider itself made from its own interaction, inside its drag
// notifications: a drag, a typed value, a key, the wheel, a double-click or Alt-click reset, an
// accessibility value) are reported through onUserChange; changes from the host or a restore are
// not, even one that arrives while the user holds the knob. The gain link (panel-face.cpp) follows
// only the former. A drag moves the knob only inside an open drag gesture (after JUCE's Alt-click
// reset, which closes its own gesture in mouseDown, the drag that follows is ignored).

#include "bound-control.h"
#include "panel-look-and-feel.h"

#include "dsp/parameter.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <optional>

namespace acfx::plugin {

class PanelSlider final : public juce::Slider {
public:
    PanelSlider();
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void startedDragging() override { dragOpen_ = true; }
    void stoppedDragging() override { dragOpen_ = false; }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    // A value from the user (a typed entry, an accessibility value): one complete gesture.
    void setValueFromUser(double value);
    // True while the slider is making a change from its own interaction.
    bool ownChange() const noexcept { return ownDepth_ > 0; }
    void focusGained(FocusChangeType) override;
    void focusLost(FocusChangeType) override;
    // §13: Return or Enter on the focused knob asks for typed entry.
    std::function<void()> onEntryKey;
    // §13: the hover tooltip names the control and its current value.
    juce::String getTooltip() override { return getTitle() + ": " + getTextFromValue(getValue()); }

private:
    // Marks the slider's own interaction for the scope's lifetime.
    class OwnChange {
    public:
        explicit OwnChange(PanelSlider& s) : s_(s) { ++s_.ownDepth_; }
        ~OwnChange() { --s_.ownDepth_; }
        OwnChange(const OwnChange&) = delete;
        OwnChange& operator=(const OwnChange&) = delete;

    private:
        PanelSlider& s_;
    };

    bool dragOpen_ = false;  // a drag gesture is open (startedDragging .. stoppedDragging)
    int ownDepth_ = 0;
    double anchorProportion_ = 0.0;
    float anchorY_ = 0.0f;
    bool anchorFine_ = false;
};

class PanelKnob final : public juce::Component, public BoundControl {
public:
    struct Style {
        float capRadius;                    // 30 main, 20 advanced
        bool ticks;                         // main knobs only
        int nameOffset;                     // name baseline below the knob centre (52 main, 48 advanced)
        int valueOffset;                    // value baseline below the centre (68 main, 64 advanced)
        juce::String name;                  // the visible name
        std::optional<juce::Colour> swatch; // correction gains: the band's lens colour before the name
    };

    // `format` turns the plain value into the displayed value text (§3: "+4.0 dB", "100 %").
    PanelKnob(PanelLookAndFeel& lookAndFeel, juce::RangedAudioParameter& parameter, const ParameterDescriptor& descriptor,
              float referencePlain, Style style, std::function<juce::String(float)> format,
              const juce::String& accessibleTitle);
    ~PanelKnob() override;

    juce::String parameterId() const override { return parameter_.getParameterID(); }

    // Centres the knob at `centre` (in the parent).
    void placeAt(juce::Point<int> centre);

    // A typed value, as from the inline entry: read through the parameter's text conversion
    // (units optional; a true minus and "dBFS" accepted), set as one user gesture. Text that is not
    // a value leaves the parameter where it is.
    void enterText(const juce::String& typed);

    float plainValue() const noexcept { return currentPlain_; }
    float previousPlainValue() const noexcept { return previousPlain_; }
    juce::RangedAudioParameter& parameter() noexcept { return parameter_; }
    const ParameterDescriptor& descriptor() const noexcept { return descriptor_; }
    juce::Slider& slider() noexcept { return slider_; }      // takes the keyboard focus
    juce::Label& valueLabel() noexcept { return value_; }    // the inline value entry

    std::function<void()> onUserChange;      // each user change, inside its gesture
    std::function<void()> onUserGestureEnd;  // a user gesture ended

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent&) override { refreshValueText(); }
    void mouseExit(const juce::MouseEvent&) override { refreshValueText(); }

private:
    void valueChanged();
    void refreshValueText();
    int sliderSide() const;

    PanelLookAndFeel& lookAndFeel_;
    juce::RangedAudioParameter& parameter_;
    ParameterDescriptor descriptor_;
    Style style_;
    std::function<juce::String(float)> format_;
    PanelSlider slider_;
    juce::Label value_;
    std::unique_ptr<juce::SliderParameterAttachment> attachment_;
    bool inUserGesture_ = false;
    bool keyboardEntry_ = false;  // the open entry came from Return on the knob
    float currentPlain_ = 0.0f;
    float previousPlain_ = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PanelKnob)
};

// §3 value texts, from the plain value: decibels "+4.0 dB" (true minus, "0.0 dB" at zero),
// reference "-18.0 dBFS", percent "100 %", ratio "1.00×".
juce::String formatDecibels(float plain);
juce::String formatDbfs(float plain);
juce::String formatPercent(float plain);
juce::String formatRatio(float plain);

}  // namespace acfx::plugin

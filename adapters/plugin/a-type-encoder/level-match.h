// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// level-match.h: the A-type panel's Level match controls, their behaviour only (visual design
// docs/a-type-encoder/panel-visual-design.md §16; level match design
// docs/superpowers/specs/2026-12-19-a-type-encoder-level-match-design.md §4 Panel):
//   - LevelMatchToggle: the pill under NR in-out, bound to the "Level match" host parameter (a
//     click, Space or Return is one complete gesture; the drawn state follows the parameter);
//   - LevelMatchReadout: the gain Level match applies while NR is out, "match +3.1 dB" or
//     "match off", or "limit +12.0 dB" when the gain is held at the ±12 dB limit with the measured
//     gap beyond it (the match is incomplete); dim while NR is in and bright while NR is out.
// Painting is the look-and-feel's (paintLevelMatchPill, paintLevelMatchReadout).
// Omits: the gain itself (the effect measures and applies it; the readout shows the meter feed's
// value) and any announcement while playing (the readout's value is read on request).

#include "bound-control.h"
#include "meter-display.h"
#include "panel-look-and-feel.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace acfx::plugin {

class LevelMatchToggle final : public juce::Button, public BoundControl {
public:
    LevelMatchToggle(PanelLookAndFeel& lookAndFeel, juce::RangedAudioParameter& parameter);
    ~LevelMatchToggle() override;

    juce::String parameterId() const override { return parameter_.getParameterID(); }
    bool keyPressed(const juce::KeyPress&) override;

private:
    void clicked() override;
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }

    PanelLookAndFeel& lookAndFeel_;
    juce::RangedAudioParameter& parameter_;
    juce::ParameterAttachment attachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LevelMatchToggle)
};

class LevelMatchReadout final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit LevelMatchReadout(PanelLookAndFeel& lookAndFeel);

    // One timer tick: the reading's Level match gain and state (kept when no frame arrived), and
    // whether NR is out (bright). The text is rebuilt only when what it shows changes.
    void update(const MeterReading& reading, bool nrOut);

    const juce::String& text() const noexcept { return text_; }
    // The accessible value: the shown text, spelled out when the gain is held at its limit.
    const juce::String& accessibleText() const noexcept { return accessibleText_; }
    bool bright() const noexcept { return bright_; }

    void paint(juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }

    enum class Shown { unknown, off, gain, limit };

    PanelLookAndFeel& lookAndFeel_;
    Shown shown_ = Shown::unknown;
    long tenths_ = 0;       // the shown gain, tenths of a dB
    bool bright_ = false;
    juce::String text_;
    juce::String accessibleText_;
};

// The readout's text for a gain in dB: "match +3.1 dB", "match −1.3 dB", "match 0.0 dB".
juce::String levelMatchGainText(float db);

}  // namespace acfx::plugin

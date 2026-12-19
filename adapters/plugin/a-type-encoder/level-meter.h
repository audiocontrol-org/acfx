// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// level-meter.h: the A-type panel's input or output level meter, its behaviour only (design
// §9.2): the RMS display (attack follows the feed, release a 300 ms time constant, in power), the
// peak hold (1.0 s, then falling at 20 dB/s), the clip lamp (any peak at or above 0 dBFS, held
// 2 s), and a click that resets the clip lamps and peak holds (both meters: onClicked). Painting:
// PanelLookAndFeel::paintLevelMeter. The component spans the bar, its lamp, caption and scale; the
// bar is 10 x 160 at kBarX (input: scale on the left) or 3 (output: scale on the right).

#include "panel-look-and-feel.h"

#include <functional>

namespace acfx::plugin {

class LevelMeter final : public juce::Component, public juce::SettableTooltipClient {
public:
    static constexpr int kWidth = 40;
    static constexpr int kHeight = 186;   // y 70 to 256 on the face
    static constexpr int kTopOnFace = 70;

    LevelMeter(PanelLookAndFeel& lookAndFeel, bool scaleOnLeft, const juce::String& caption, const juce::String& title);

    // Places the meter so its bar's left edge is at face x `barX` (91 input, 699 output).
    void placeBarAt(int barX);

    // One timer tick: the combined reading's RMS and peak (dBFS, -infinity for silence or nothing).
    void step(double rmsDb, double peakDb, double dtSeconds);
    void resetHolds();

    double displayDb() const noexcept;  // the RMS shown; -infinity before any signal
    double peakHoldDb() const noexcept { return peakDb_; }
    bool clipLit() const noexcept { return clipSeconds_ > 0.0; }

    std::function<void()> onClicked;

    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    // §13: reports "input level -20 dBFS" style values on request (no announcements).
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    juce::String accessibleValue() const;

private:
    juce::Rectangle<float> bar() const;

    PanelLookAndFeel& lookAndFeel_;
    bool scaleOnLeft_;
    juce::String caption_;
    double power_ = 0.0;     // the RMS display, linear power
    double peakDb_;          // the held peak
    double holdSeconds_ = 0.0;
    double clipSeconds_ = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LevelMeter)
};

}  // namespace acfx::plugin

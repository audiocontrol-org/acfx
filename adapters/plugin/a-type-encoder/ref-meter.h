// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// ref-meter.h: the A-type panel's reference-level meter, its behaviour only (design §9.1; spec
// §5.2): the card level against the Reference setting (refMeterReading), through the tested VU
// ballistics (VuBallistics, 300 ms to 99 %). Painting: PanelLookAndFeel::paintRefMeter. The
// component is the surround plus the calibration pointer: face x 288-512, y 62-128.

#include "meter-display.h"
#include "panel-look-and-feel.h"

namespace acfx::plugin {

class RefMeter final : public juce::Component, public juce::SettableTooltipClient {
public:
    RefMeter(PanelLookAndFeel& lookAndFeel);

    // One timer tick: the card level (AES17 dBFS RMS, -infinity for nothing) and the Reference.
    void step(double cardDbfs, double referenceDbfs, double dtSeconds);
    // The needle's reading, VU dB (clamped to the ballistics' floor).
    double reading() const noexcept;

    void paint(juce::Graphics&) override;
    // §13: reports "ref level -3 VU" style values on request (no announcements), within the
    // scale's -20..+3 ("below -20 VU", "above +3 VU" outside it). The meter takes the mouse so its
    // tooltip shows; a click does nothing.
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    juce::String accessibleValue() const;

private:
    PanelLookAndFeel& lookAndFeel_;
    VuBallistics vu_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RefMeter)
};

}  // namespace acfx::plugin

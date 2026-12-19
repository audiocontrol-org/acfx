// SPDX-License-Identifier: GPL-3.0-or-later
// ref-meter.cpp: the A-type panel's reference-level meter (ref-meter.h).

#include "ref-meter.h"

#include <cmath>

namespace acfx::plugin {

RefMeter::RefMeter(PanelLookAndFeel& lookAndFeel) : lookAndFeel_(lookAndFeel) {
    setTitle("ref level");
    setTooltip("Ref level: the level into the encoder against the Reference setting (0 = the Reference level)");
    setBounds(288, 62, 224, 66);
    setInterceptsMouseClicks(false, false);
}

void RefMeter::step(double cardDbfs, double referenceDbfs, double dtSeconds) {
    const double before = reading();
    // A -infinity card level (nothing measured) stays -infinity: the ballistics fall to the floor.
    vu_.step(refMeterReading(cardDbfs, referenceDbfs), dtSeconds);
    if (std::fabs(PanelLookAndFeel::refMeterX(before) - PanelLookAndFeel::refMeterX(reading())) > 0.05f) repaint();
}

double RefMeter::reading() const noexcept {
    // The ballistics may undershoot the floor briefly (Task 5's note): clamp for drawing.
    const double v = vu_.value();
    return v < VuBallistics::kFloorDb ? VuBallistics::kFloorDb : v;
}

void RefMeter::paint(juce::Graphics& g) { lookAndFeel_.paintRefMeter(g, {0.0f, 0.0f}, reading()); }

}  // namespace acfx::plugin

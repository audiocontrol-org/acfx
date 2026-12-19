// SPDX-License-Identifier: GPL-3.0-or-later
// ref-meter.cpp: the A-type panel's reference-level meter (ref-meter.h).

#include "ref-meter.h"

#include <cmath>

namespace acfx::plugin {

RefMeter::RefMeter(PanelLookAndFeel& lookAndFeel) : lookAndFeel_(lookAndFeel) {
    setTitle("ref level");
    setTooltip("Ref level: the level into the encoder against the Reference setting (0 = the Reference level)");
    setBounds(288, 62, 224, 66);
    setInterceptsMouseClicks(true, false);  // the tooltip window finds the meter under the mouse
}

void RefMeter::step(double cardDbfs, double referenceDbfs, double dtSeconds) {
    const double before = reading();
    // A -infinity card level (nothing measured) stays -infinity: the ballistics fall to the floor.
    vu_.step(refMeterReading(cardDbfs, referenceDbfs), dtSeconds);
    if (std::fabs(PanelLookAndFeel::refMeterX(before) - PanelLookAndFeel::refMeterX(reading())) > 0.05f) repaint();
}

double RefMeter::reading() const noexcept {
    return vu_.value();  // the ballistics clamp it to their floor
}

juce::String RefMeter::accessibleValue() const {
    const int rounded = juce::roundToInt(reading());
    if (rounded < -20) return getTitle() + " below " + panel::kMinus + "20 VU";
    if (rounded > 3) return getTitle() + " above +3 VU";
    const juce::String number = rounded < 0 ? panel::kMinus + juce::String(-rounded)
                                : rounded > 0 ? "+" + juce::String(rounded) : juce::String("0");
    return getTitle() + " " + number + " VU";
}

std::unique_ptr<juce::AccessibilityHandler> RefMeter::createAccessibilityHandler() {
    class Value final : public juce::AccessibilityTextValueInterface {
    public:
        explicit Value(const RefMeter& m) : meter_(m) {}
        bool isReadOnly() const override { return true; }
        juce::String getCurrentValueAsString() const override { return meter_.accessibleValue(); }
        void setValueAsString(const juce::String&) override {}

    private:
        const RefMeter& meter_;
    };
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::progressBar,
                                                        juce::AccessibilityActions(),
                                                        juce::AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
}

void RefMeter::paint(juce::Graphics& g) { lookAndFeel_.paintRefMeter(g, {0.0f, 0.0f}, reading()); }

}  // namespace acfx::plugin

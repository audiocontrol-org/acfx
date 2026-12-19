// SPDX-License-Identifier: GPL-3.0-or-later
// level-meter.cpp: the A-type panel's level meter (level-meter.h).

#include "level-meter.h"

#include <cmath>
#include <limits>

namespace acfx::plugin {

namespace {

constexpr double kNegInf = -std::numeric_limits<double>::infinity();
constexpr double kReleaseSeconds = 0.300;   // §9.2 RMS release time constant
constexpr double kPeakHoldSeconds = 1.0;    // §9.2
constexpr double kPeakFallDbPerSecond = 20.0;
constexpr double kClipHoldSeconds = 2.0;
constexpr double kPowerFloor = 1.0e-12;     // -120 dB: below it the display is silence
constexpr int kInputBarX = 27;              // the bar's x in the component, scale on the left
constexpr int kOutputBarX = 3;
constexpr float kBarTop = 22.0f;            // face y 92

}  // namespace

LevelMeter::LevelMeter(PanelLookAndFeel& lookAndFeel, bool scaleOnLeft, const juce::String& caption,
                       const juce::String& title)
    : lookAndFeel_(lookAndFeel), scaleOnLeft_(scaleOnLeft), caption_(caption), peakDb_(kNegInf) {
    setTitle(title);
    setTooltip(title + ": click to reset the clip lamps and peak holds");
    setSize(kWidth, kHeight);
}

void LevelMeter::placeBarAt(int barX) {
    setTopLeftPosition(barX - (scaleOnLeft_ ? kInputBarX : kOutputBarX), kTopOnFace);
}

juce::Rectangle<float> LevelMeter::bar() const {
    return {static_cast<float>(scaleOnLeft_ ? kInputBarX : kOutputBarX), kBarTop, 10.0f, 160.0f};
}

double LevelMeter::displayDb() const noexcept { return power_ > 0.0 ? 10.0 * std::log10(power_) : kNegInf; }

void LevelMeter::step(double rmsDb, double peakDb, double dtSeconds) {
    const double dt = dtSeconds > 0.0 ? dtSeconds : 0.0;
    const double level = rmsDb > -200.0 ? std::pow(10.0, rmsDb / 10.0) : 0.0;
    const double released = power_ * std::exp(-dt / kReleaseSeconds);
    power_ = level > released ? level : released;
    if (power_ < kPowerFloor) power_ = 0.0;

    if (peakDb > -200.0 && peakDb >= peakDb_) {
        peakDb_ = peakDb;
        holdSeconds_ = kPeakHoldSeconds;
    } else if (holdSeconds_ > 0.0) {
        holdSeconds_ -= dt;
    } else if (peakDb_ > -200.0) {
        peakDb_ -= kPeakFallDbPerSecond * dt;
        if (peakDb > peakDb_) peakDb_ = peakDb;
        if (peakDb_ < -120.0) peakDb_ = kNegInf;
    }
    if (peakDb >= 0.0) clipSeconds_ = kClipHoldSeconds;
    else if (clipSeconds_ > 0.0) clipSeconds_ -= dt;
    repaint();
}

void LevelMeter::resetHolds() {
    peakDb_ = kNegInf;
    holdSeconds_ = 0.0;
    clipSeconds_ = 0.0;
    repaint();
}

void LevelMeter::mouseUp(const juce::MouseEvent& e) {
    if (e.mouseWasClicked() && onClicked) onClicked();
}

juce::String LevelMeter::accessibleValue() const {
    const double db = displayDb();
    if (!(db > -60.0)) return getTitle() + " below " + panel::kMinus + "60 dBFS";
    const int rounded = juce::roundToInt(db);
    return getTitle() + " " + (rounded < 0 ? panel::kMinus + juce::String(-rounded) : juce::String(rounded)) + " dBFS";
}

std::unique_ptr<juce::AccessibilityHandler> LevelMeter::createAccessibilityHandler() {
    class Value final : public juce::AccessibilityTextValueInterface {
    public:
        explicit Value(const LevelMeter& m) : meter_(m) {}
        bool isReadOnly() const override { return true; }
        juce::String getCurrentValueAsString() const override { return meter_.accessibleValue(); }
        void setValueAsString(const juce::String&) override {}

    private:
        const LevelMeter& meter_;
    };
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::progressBar,
                                                        juce::AccessibilityActions(),
                                                        juce::AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
}

void LevelMeter::paint(juce::Graphics& g) {
    LevelMeterLook look;
    look.rmsDb = displayDb();
    look.peakDb = peakDb_;
    look.clipLit = clipLit();
    look.scaleOnLeft = scaleOnLeft_;
    look.caption = caption_;
    lookAndFeel_.paintLevelMeter(g, bar(), look);
}

}  // namespace acfx::plugin

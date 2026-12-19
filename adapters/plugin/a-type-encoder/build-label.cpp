// SPDX-License-Identifier: GPL-3.0-or-later
// build-label.cpp: the build label (build-label.h). §17: 10 Regular `legend2`, right-aligned to the
// panel's 16 px outer margin (face x 784), baseline face y 598, the drawer's bottom-right corner, where
// test gear carries its serial number.

#include "build-label.h"

namespace acfx::plugin {

using namespace panel;

namespace {

// The component, in the drawer's coordinates (its top is face y 424): x 600-784, y 586-604 on the face.
constexpr int kX = 600, kY = 586 - 424, kWidth = 184, kHeight = 18;
constexpr float kBaseline = 598.0f - 586.0f;

}  // namespace

BuildLabel::BuildLabel(PanelLookAndFeel& lookAndFeel) : lookAndFeel_(lookAndFeel), text_(buildIdentifier()) {
    setTitle("build");
    setDescription("The plugin build: its commit and when it was built");
    setTooltip("The plugin build: its commit and when it was built");
    setWantsKeyboardFocus(false);
    setInterceptsMouseClicks(true, false);  // for the tooltip
    setBounds(kX, kY, kWidth, kHeight);
}

void BuildLabel::paint(juce::Graphics& g) {
    lookAndFeel_.text(g, text_, static_cast<float>(kWidth), kBaseline, Weight::regular, 10.0f, kLegend2,
                      PanelLookAndFeel::Align::right);
}

std::unique_ptr<juce::AccessibilityHandler> BuildLabel::createAccessibilityHandler() {
    class Value final : public juce::AccessibilityTextValueInterface {
    public:
        explicit Value(const BuildLabel& l) : label_(l) {}
        bool isReadOnly() const override { return true; }
        juce::String getCurrentValueAsString() const override { return label_.text(); }
        void setValueAsString(const juce::String&) override {}

    private:
        const BuildLabel& label_;
    };
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::staticText,
                                                        juce::AccessibilityActions(),
                                                        juce::AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
}

}  // namespace acfx::plugin

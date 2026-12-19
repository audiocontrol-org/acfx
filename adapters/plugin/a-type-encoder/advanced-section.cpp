// SPDX-License-Identifier: GPL-3.0-or-later
// advanced-section.cpp: the A-type panel's advanced drawer (advanced-section.h). Coordinates are the
// design's (§12) less the drawer's top (face y 424).

#include "advanced-section.h"

namespace acfx::plugin {

using namespace panel;

namespace {

constexpr int kTop = 424;  // the drawer's face y
constexpr int kKnobY = 492 - kTop;
constexpr std::array<int, 4> kBandX{334, 410, 486, 562};

PanelKnob::Style advancedStyle(const juce::String& name, std::optional<juce::Colour> swatch = std::nullopt) {
    return PanelKnob::Style{20.0f, false, 48, 64, name, swatch};
}

}  // namespace

StereoLinkControl::StereoLinkControl(PanelLookAndFeel& lookAndFeel, juce::RangedAudioParameter& parameter)
    : lookAndFeel_(lookAndFeel),
      parameter_(parameter),
      attachment_(parameter, [this](float value) {
          selected_ = value >= 0.5f ? 1 : 0;
          repaint();
      }) {
    setTitle("stereo link");
    setDescription("Stereo link: independent or linked channels");
    setTooltip("Stereo link: independent or linked");
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
    setBounds(kBoxX - 4, 480 - kTop - 4, kBoxWidth + 8, kBoxHeight + 8);
    attachment_.sendInitialUpdate();
}

void StereoLinkControl::select(int index) {
    if (!isEnabled()) return;
    attachment_.setValueAsCompleteGesture(index == 0 ? 0.0f : 1.0f);
}

void StereoLinkControl::mouseUp(const juce::MouseEvent& e) {
    if (!e.mouseWasClicked() || !box().contains(e.position)) return;
    select(e.position.x < box().getCentreX() ? 0 : 1);
}

bool StereoLinkControl::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::leftKey) select(0);
    else if (key == juce::KeyPress::rightKey) select(1);
    else if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey) select(1 - selected_);
    else return false;
    return true;
}

void StereoLinkControl::paint(juce::Graphics& g) {
    SegmentedLook look;
    look.selected = selected_;
    look.enabled = isEnabled();
    look.keyboardFocus = hasKeyboardFocus(false);
    look.left = "independent";
    look.right = "linked";
    lookAndFeel_.paintSegmented(g, box(), look);
}

std::unique_ptr<juce::AccessibilityHandler> StereoLinkControl::createAccessibilityHandler() {
    class Value final : public juce::AccessibilityTextValueInterface {
    public:
        explicit Value(StereoLinkControl& c) : control_(c) {}
        bool isReadOnly() const override { return !control_.isEnabled(); }
        juce::String getCurrentValueAsString() const override { return control_.selected() == 0 ? "independent" : "linked"; }
        void setValueAsString(const juce::String& v) override { control_.select(v.trim().equalsIgnoreCase("linked") ? 1 : 0); }

    private:
        StereoLinkControl& control_;
    };
    return std::make_unique<juce::AccessibilityHandler>(
        *this, juce::AccessibilityRole::comboBox,
        juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press, [this] { select(1 - selected_); }),
        juce::AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
}

AdvancedSection::AdvancedSection(PanelLookAndFeel& lookAndFeel, const PanelParameters& parameters, bool mono)
    : lookAndFeel_(lookAndFeel), mono_(mono), stereoLink_(lookAndFeel, parameters[kATypeStereoLink]),
      buildLabel_(lookAndFeel) {
    reference_ = std::make_unique<PanelKnob>(lookAndFeel, parameters[kATypeReference], PanelParameters::descriptor(kATypeReference),
                                             kATypeReferencePositions[kATypeReference], advancedStyle("reference"),
                                             formatDbfs, "reference");
    reference_->placeAt({96, kKnobY});
    addAndMakeVisible(*reference_);
    timing_ = std::make_unique<PanelKnob>(lookAndFeel, parameters[kATypeTiming], PanelParameters::descriptor(kATypeTiming),
                                          kATypeReferencePositions[kATypeTiming], advancedStyle("detector timing"),
                                          formatRatio, "detector timing");
    timing_->placeAt({238, kKnobY});
    addAndMakeVisible(*timing_);
    for (std::size_t b = 0; b < 4; ++b) {
        const std::size_t p = kATypeBand1Gain + b;
        const juce::String number(static_cast<int>(b + 1));
        correction_[b] = std::make_unique<PanelKnob>(lookAndFeel, parameters[p], PanelParameters::descriptor(p),
                                                     kATypeReferencePositions[p], advancedStyle(number, kLenses[b + 1].lens),
                                                     formatDecibels, "band " + number + " correction gain");
        correction_[b]->placeAt({kBandX[b], kKnobY});
        addAndMakeVisible(*correction_[b]);
    }
    stereoLink_.setEnabled(!mono_);
    addAndMakeVisible(stereoLink_);
    addAndMakeVisible(buildLabel_);
    setSize(800, kHeight);
}

AdvancedSection::~AdvancedSection() = default;

void AdvancedSection::setMono(bool mono) {
    if (mono == mono_) return;
    mono_ = mono;
    stereoLink_.setEnabled(!mono_);
    repaint();
}

void AdvancedSection::setFocusOrderFrom(int first) {
    int order = first;
    reference_->setExplicitFocusOrder(order++);
    timing_->setExplicitFocusOrder(order++);
    for (auto& k : correction_) k->setExplicitFocusOrder(order++);
    stereoLink_.setExplicitFocusOrder(order);
}

void AdvancedSection::paint(juce::Graphics& g) {
    g.fillAll(kDrawer);
    // The recess: an engraved rule at the top, a 6 px black 18 % shadow under it.
    lookAndFeel_.paintHorizontalRule(g, 0.0f, 0.0f, 800.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.18f), 0.0f, 2.0f,
                                           juce::Colours::black.withAlpha(0.0f), 0.0f, 8.0f, false));
    g.fillRect(0.0f, 2.0f, 800.0f, 6.0f);
    lookAndFeel_.paintVerticalRule(g, 176.0f, 438.0f - kTop, 590.0f - kTop);
    lookAndFeel_.paintVerticalRule(g, 624.0f, 438.0f - kTop, 590.0f - kTop);
    lookAndFeel_.paintVerticalRule(g, 286.0f, 454.0f - kTop, 574.0f - kTop);
    lookAndFeel_.paintGroupRule(g, 446.5f - kTop, 304.0f, 592.0f, 400.0f, 496.0f, "correction gain", 450.0f - kTop);
    lookAndFeel_.text(g, "stereo link", 704.0f, 540.0f - kTop, Weight::medium, 14.0f, kLegend,
                      PanelLookAndFeel::Align::centre);
    if (mono_)
        lookAndFeel_.text(g, "not used in mono", 704.0f, 556.0f - kTop, Weight::regular, 11.0f, kLegend2,
                          PanelLookAndFeel::Align::centre);
}

}  // namespace acfx::plugin

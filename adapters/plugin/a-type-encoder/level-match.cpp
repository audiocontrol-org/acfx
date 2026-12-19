// SPDX-License-Identifier: GPL-3.0-or-later
// level-match.cpp: the A-type panel's Level match toggle and readout (level-match.h). Coordinates
// are the visual design's (§16).

#include "level-match.h"

#include "panel-knob.h"

#include <cmath>

namespace acfx::plugin {

namespace {

constexpr int kPillX = 192, kPillY = 264, kPillW = 92, kPillH = 22;
constexpr int kPillMargin = 4;  // the component's margin round the pill: hit area and focus ring (3 px out, 2 px wide)
const juce::String kEmDash = juce::String::charToString(static_cast<juce::juce_wchar>(0x2014));

long tenthsOf(float db) { return std::lround(static_cast<double>(db) * 10.0); }

}  // namespace

juce::String levelMatchGainText(float db) {
    return "match " + formatDecibels(static_cast<float>(static_cast<double>(tenthsOf(db)) / 10.0));
}

LevelMatchToggle::LevelMatchToggle(PanelLookAndFeel& lookAndFeel, juce::RangedAudioParameter& parameter)
    : juce::Button("level match"),
      lookAndFeel_(lookAndFeel),
      parameter_(parameter),
      attachment_(parameter, [this](float value) {
          setToggleState(value >= 0.5f, juce::dontSendNotification);
          repaint();
      }) {
    setTitle("level match");
    setDescription("lit: NR out plays at the encoded loudness");
    setTooltip("level match: " + getDescription());
    // Toggleable (accessibility reports on / off); the parameter, through the attachment, sets the
    // state, not the click.
    setToggleable(true);
    setClickingTogglesState(false);
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
    setBounds(kPillX - kPillMargin, kPillY - kPillMargin, kPillW + 2 * kPillMargin, kPillH + 2 * kPillMargin);
    attachment_.sendInitialUpdate();
}

LevelMatchToggle::~LevelMatchToggle() = default;

// The new value comes from the parameter, not the button's state: a screen reader's toggle action
// (JUCE's ButtonAccessibilityHandler) flips the state before the click arrives.
void LevelMatchToggle::clicked() { attachment_.setValueAsCompleteGesture(parameter_.getValue() >= 0.5f ? 0.0f : 1.0f); }

bool LevelMatchToggle::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey) {
        clicked();
        return true;
    }
    return false;
}

void LevelMatchToggle::paintButton(juce::Graphics& g, bool, bool) {
    lookAndFeel_.paintLevelMatchPill(g, getLocalBounds().toFloat().reduced(static_cast<float>(kPillMargin)),
                                     getToggleState(), hasKeyboardFocus(false));
}

LevelMatchReadout::LevelMatchReadout(PanelLookAndFeel& lookAndFeel)
    : lookAndFeel_(lookAndFeel), text_("match " + kEmDash), accessibleText_(text_) {
    setTitle("level match gain");
    setTooltip("Gain on the dry signal while NR is out, so it plays at the encoded loudness.");
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
    setBounds(188, 290, 100, 20);  // below the toggle's hit area (y 260-290)
}

void LevelMatchReadout::update(const MeterReading& r, bool nrOut) {
    bool changed = false;
    if (r.frames > 0) {
        const Shown shown = !r.levelMatchOn ? Shown::off : r.levelMatchClamped ? Shown::limit : Shown::gain;
        const long tenths = r.levelMatchOn ? tenthsOf(r.levelMatchDb) : 0;
        if (shown != shown_ || tenths != tenths_) {
            shown_ = shown;
            tenths_ = tenths;
            if (shown == Shown::off) {
                text_ = "match off";
                accessibleText_ = text_;
            } else if (shown == Shown::limit) {
                const juce::String value = formatDecibels(static_cast<float>(static_cast<double>(tenths) / 10.0));
                text_ = "limit " + value;
                accessibleText_ = "match held at its limit, " + value + "; the gap is larger";
            } else {
                text_ = levelMatchGainText(r.levelMatchDb);
                accessibleText_ = text_;
            }
            changed = true;
        }
    }
    if (nrOut != bright_) {
        bright_ = nrOut;
        changed = true;
    }
    if (changed) repaint();
}

void LevelMatchReadout::paint(juce::Graphics& g) {
    lookAndFeel_.paintLevelMatchReadout(g, getLocalBounds().toFloat(), text_, bright_, hasKeyboardFocus(false));
}

std::unique_ptr<juce::AccessibilityHandler> LevelMatchReadout::createAccessibilityHandler() {
    class Value final : public juce::AccessibilityTextValueInterface {
    public:
        explicit Value(const LevelMatchReadout& r) : readout_(r) {}
        bool isReadOnly() const override { return true; }
        juce::String getCurrentValueAsString() const override { return readout_.accessibleText(); }
        void setValueAsString(const juce::String&) override {}

    private:
        const LevelMatchReadout& readout_;
    };
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::staticText,
                                                        juce::AccessibilityActions(),
                                                        juce::AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
}

}  // namespace acfx::plugin

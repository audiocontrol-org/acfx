// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// panel-face.h: the A-type panel's main face, y 0-424 of the design (docs/a-type-encoder/
// panel-visual-design.md §5.1, §6): the header (product name, preset selector and its "modified"
// mark, the reference lamp), the input and output level meters, the ref-level meter, NR in-out and
// the four band buttons, the Level match toggle and readout under NR in-out (§16), the input,
// amount and output knobs, and the gain link (§11; spec §5.5).
//
// The gain link lives here, panel only: with it on, a user change of Input or Output (a drag, a
// typed value, a key, the wheel; never the host's automation or a restore) moves the other the
// opposite way through applyGainLink, inside the follower's own begin/end gesture. The link flag
// is a member: the editor sets it from its timer (a restored session) and the toggle's click
// handler reports it (onLinkToggled); nothing here reads the processor's editor state (controller
// ruling R6: a parameter callback during a restore must not take the editor-state mutex).

#include "gain-link.h"
#include "level-match.h"
#include "level-meter.h"
#include "lit-button.h"
#include "meter-display.h"
#include "panel-knob.h"
#include "panel-look-and-feel.h"
#include "panel-parameters.h"
#include "ref-meter.h"

#include <array>
#include <functional>
#include <memory>
#include <string>

namespace acfx::plugin {

// §11 the link toggle (a pill); its state is the face's.
class LinkToggle final : public juce::Button {
public:
    explicit LinkToggle(PanelLookAndFeel& lookAndFeel);
    void setLinkState(LinkState s);
    bool keyPressed(const juce::KeyPress&) override;

private:
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    PanelLookAndFeel& lookAndFeel_;
    LinkState state_ = LinkState::off;
};

// The reference lamp's hover area (the lamp itself is painted by the face): its tooltip, its
// accessible name and its state, "lit" or "unlit", reported to accessibility (§13), following
// the effect's reference status.
class ReferenceLamp final : public juce::Component, public juce::SettableTooltipClient {
public:
    ReferenceLamp();
    void setLit(bool lit);
    bool lit() const noexcept { return lit_; }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    bool lit_ = false;
};

// §9.5 the unsupported-rate notice for a refusal and the rate prepareToPlay was given (empty when
// there is no refusal).
juce::String noticeFor(const std::string& prepareError, double sampleRate);

class PanelFace final : public juce::Component {
public:
    static constexpr int kHeight = 424;

    PanelFace(PanelLookAndFeel& lookAndFeel, juce::AudioProcessor& processor, const PanelParameters& parameters);
    ~PanelFace() override;

    // One timer tick (the message thread): meters, band glows, the lamp, the selector, the notice.
    // `prepareError`: the processor's refusal of the last prepareToPlay, empty when it accepted;
    // `sampleRate`: the rate that prepareToPlay was given.
    void update(const MeterReading& reading, double dtSeconds, const std::string& prepareError, double sampleRate);

    bool gainLinkOn() const noexcept { return linkOn_; }
    void setGainLinkOn(bool on);                // from the editor's timer (a restored session)
    std::function<void(bool)> onLinkToggled;   // the toggle's click handler (the user)
    bool gainLinkMismatch() const noexcept { return pinned_ != Pinned::none; }
    juce::Button& linkToggle() noexcept { return link_; }
    RefMeter& refMeter() noexcept { return refMeter_; }
    ReferenceLamp& referenceLamp() noexcept { return lamp_; }
    LevelMatchToggle& levelMatchToggle() noexcept { return *levelMatch_; }
    LevelMatchReadout& levelMatchReadout() noexcept { return levelMatchReadout_; }
    const juce::String& levelMatchText() const noexcept { return levelMatchReadout_.text(); }
    bool levelMatchBright() const noexcept { return levelMatchReadout_.bright(); }

    juce::String noticeText() const;
    juce::String presetText() const { return preset_.getText(); }
    bool presetModified() const noexcept { return modified_; }
    void choosePreset(int index);               // as from the panel's selector
    double inputMeterDb() const noexcept { return inputMeter_.displayDb(); }
    double outputMeterDb() const noexcept { return outputMeter_.displayDb(); }

    // Focus order (§13) from `first`; returns the next free number.
    int setFocusOrderFrom(int first);

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;

private:
    enum class Pinned { none, input, output };

    void linkFollow(GainLinkLeader leader);
    void endFollowerGesture();
    void checkMismatch();
    void refreshLink();

    PanelLookAndFeel& lookAndFeel_;
    juce::AudioProcessor& processor_;
    const PanelParameters& parameters_;

    juce::ComboBox preset_;
    ReferenceLamp lamp_;
    LevelMeter inputMeter_, outputMeter_;
    RefMeter refMeter_;
    std::array<std::unique_ptr<LitButton>, 5> buttons_;  // NR in-out, then bands 1-4
    std::unique_ptr<LevelMatchToggle> levelMatch_;
    LevelMatchReadout levelMatchReadout_;
    std::unique_ptr<PanelKnob> input_, amount_, output_;
    LinkToggle link_;

    bool linkOn_ = false;
    Pinned pinned_ = Pinned::none;
    juce::RangedAudioParameter* followerInGesture_ = nullptr;
    bool modified_ = false;
    bool refLit_ = false;
    juce::String notice_;
    std::string noticeError_;
    double noticeRate_ = 0.0;
    float referenceDb_ = -18.0f;
    bool syncingPreset_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PanelFace)
};

}  // namespace acfx::plugin

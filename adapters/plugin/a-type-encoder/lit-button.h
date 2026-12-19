// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// lit-button.h: the A-type panel's lit square button (NR in-out, Band 1-4), its behaviour only:
// bound to its host parameter (a click is one complete gesture), keyboard toggling, a band's
// activity smoothing (design §7.4: attack 30 ms, release 300 ms; held at rest while NR is out,
// §7.5; none at once for a band that is off). Painting is the look-and-feel's
// (PanelLookAndFeel::paintLitButton). The component is the 60 x 60 bezel plus a 26 px margin all
// round for the halo and the focus ring; only the bezel takes clicks.

#include "bound-control.h"
#include "panel-look-and-feel.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace acfx::plugin {

class LitButton final : public juce::Button, public BoundControl {
public:
    static constexpr int kMargin = 26;
    static constexpr int kBezel = 60;

    // `litWhenParameterOff`: NR in-out, lit when Bypass is off (the encoder in). `carriesActivity`:
    // the bands (their light follows the meter feed); NR in-out is a plain on/off lamp (§7.6).
    LitButton(PanelLookAndFeel& lookAndFeel, juce::RangedAudioParameter& parameter, std::size_t lens,
              bool litWhenParameterOff, bool carriesActivity, const juce::String& title, const juce::String& litMeaning);
    ~LitButton() override;

    juce::String parameterId() const override { return parameter_.getParameterID(); }

    // Places the component so its bezel's top-left is at `bezelTopLeft` (in the parent).
    void placeBezelAt(juce::Point<int> bezelTopLeft);

    // Steps the activity towards `target` (0..1, the band's compression from the meter feed) over
    // dtSeconds. With `nrOut` (the encoder bypassed) the target is 0: the band settles to rest
    // through the normal release. A band that is off shows none, at once.
    void stepActivity(float target, double dtSeconds, bool nrOut);
    float activity() const noexcept { return activity_; }

    bool hitTest(int x, int y) override;

private:
    void clicked() override;
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    juce::Rectangle<float> bezelBounds() const;

    PanelLookAndFeel& lookAndFeel_;
    juce::RangedAudioParameter& parameter_;
    std::size_t lens_;
    bool litWhenParameterOff_;
    bool carriesActivity_;
    float activity_ = 0.0f;
    juce::ParameterAttachment attachment_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LitButton)
};

}  // namespace acfx::plugin

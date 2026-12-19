// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// panel-footer.h: the A-type panel's footer (design §6, §9.4, §12), 800 x 36 at face y 424 (604
// with the drawer open): the status line (failure, then channel mismatch, then the real-time
// state, all from the meter feed's newest frame; nothing before the first frame arrives), the
// Clear failure button (a request the audio thread honours at its next block), and the
// "advanced" disclosure.

#include "meter-display.h"
#include "panel-look-and-feel.h"

#include <functional>

namespace acfx::plugin {

class AdvancedDisclosure final : public juce::Button {
public:
    explicit AdvancedDisclosure(PanelLookAndFeel& lookAndFeel);
    void setOpen(bool open);
    bool keyPressed(const juce::KeyPress&) override;

private:
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    PanelLookAndFeel& lookAndFeel_;
    bool open_ = false;
};

class PanelFooter final : public juce::Component {
public:
    static constexpr int kHeight = 36;

    enum class Status { none, within, unmeasured, warning, failure, channelMismatch };

    explicit PanelFooter(PanelLookAndFeel& lookAndFeel);

    // One timer tick: the status from the reading's newest frame (kept when no frame arrived).
    void update(const MeterReading& reading);

    Status status() const noexcept { return status_; }
    juce::String statusText() const;
    juce::Button& clearFailureButton() noexcept { return clear_; }
    AdvancedDisclosure& disclosure() noexcept { return disclosure_; }

    std::function<void()> onClearFailure;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    PanelLookAndFeel& lookAndFeel_;
    Status status_ = Status::none;
    int failedChannel_ = -1;  // 0-based, while status_ is failure
    juce::TextButton clear_;
    AdvancedDisclosure disclosure_;
};

}  // namespace acfx::plugin

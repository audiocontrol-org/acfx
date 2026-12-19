#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "advanced-section.h"
#include "meter-display.h"
#include "panel-face.h"
#include "panel-footer.h"
#include "panel-look-and-feel.h"
#include "panel-parameters.h"

#include "effects/a-type-encoder/a-type-encoder-meters.h"

#include <array>
#include <functional>
#include <optional>

// The "acfx A-Type Encoder" plugin's own editor (plugin panel plan
// docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Task 7; visual design
// docs/a-type-encoder/panel-visual-design.md). Chosen by the build's editor selection point
// (acfx_add_effect_plugin EDITOR_TYPE / EDITOR_HEADER in adapters/plugin/CMakeLists.txt).
//
// Holds the face (panel-face.h), the advanced drawer (advanced-section.h) and the footer
// (panel-footer.h) in one content component laid out at 1x (800 x 460, 640 with the drawer open)
// and scaled uniformly (75-200 %, design §4) by a transform. A ~30 Hz timer drains the effect's
// meter ring into a fixed member array (no allocation per tick), combines the frames and updates
// the panel. The editor state (the gain link, the drawer, the scale) is read and written through
// the processor's editorProperty / setEditorProperty ONLY from that timer and the link toggle's
// click handler, never from a parameter callback (controller ruling R6: a restore holds the
// editor-state mutex while it sets parameters).

namespace acfx::plugin {

class PluginProcessor; // full definition only needed in a-type-encoder-editor.cpp

// The scaled content: paints the panel fill under everything. It is the keyboard-focus container,
// and its traverser follows the controls' explicit focus orders across the face, the drawer and
// the footer (design §13). JUCE's default compares explicit orders only among siblings, so the
// disclosure, in the footer, would come after the drawer.
class PanelContent final : public juce::Component {
public:
    void paint(juce::Graphics&) override;
    std::unique_ptr<juce::ComponentTraverser> createKeyboardFocusTraverser() override;
};

class ATypeEncoderEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    static constexpr int kWidth = 800;
    static constexpr int kClosedHeight = 460;
    static constexpr int kOpenHeight = 640;
    static constexpr double kMinScale = 0.75;
    static constexpr double kMaxScale = 2.0;

    // MESSAGE THREAD.
    explicit ATypeEncoderEditor(PluginProcessor& processor);
    ~ATypeEncoderEditor() override;

    // The timer's work, with the time since the last tick (the timer passes the measured time).
    void tick(double dtSeconds);
    const MeterReading& lastReading() const noexcept { return reading_; }

    PanelFace& face() noexcept { return face_; }
    PanelContent& content() noexcept { return content_; }
    PanelFooter& footer() noexcept { return footer_; }
    AdvancedSection& advanced() noexcept { return advanced_; }
    bool advancedOpen() const noexcept { return advancedOpen_; }
    void setAdvancedOpen(bool open);

    void resized() override;

private:
    void timerCallback() override;
    void syncEditorState();
    void applyScaleAndSize(double scale);
    int contentHeight() const noexcept { return advancedOpen_ ? kOpenHeight : kClosedHeight; }

    PluginProcessor& processor_;
    PanelLookAndFeel lookAndFeel_;  // before every component that paints with it
    PanelParameters parameters_;
    PanelContent content_;
    PanelFace face_;
    AdvancedSection advanced_;
    PanelFooter footer_;
    juce::TooltipWindow tooltips_;

    std::array<a_type_encoder_effect::MeterFrame, a_type_encoder_effect::kMeterRingCapacity> frames_{};
    MeterReading reading_{};
    bool advancedOpen_ = false;
    double scale_ = 1.0;
    // The editor-state values last read from or written to the processor (the timer's sync).
    std::optional<bool> seenLink_, seenAdvanced_;
    std::optional<double> seenScale_;
    double lastTickMs_ = 0.0;
    bool applyingSize_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ATypeEncoderEditor)
};

} // namespace acfx::plugin

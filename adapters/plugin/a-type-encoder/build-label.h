// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// build-label.h: the build identifier in the A-type panel's advanced drawer (visual design
// docs/a-type-encoder/panel-visual-design.md §17), so the operator can tell in a host which build
// is loaded: "build 9439e05, 2026-12-19 11:42" ("build 9439e05+dirty, …" from an uncommitted tree).
// The identifier is generated at build time (adapters/plugin/plugin-build-stamp.cmake); the label
// paints it through the look-and-feel once and never changes. It is read-only static text to
// accessibility and takes no keyboard focus (not a control).

#include "panel-look-and-feel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace acfx::plugin {

// "build <short commit>[+dirty], <YYYY-MM-DD HH:MM>" (build-identifier.cpp, the one file that
// includes the generated header, so a new stamp recompiles only it).
juce::String buildIdentifier();

class BuildLabel final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit BuildLabel(PanelLookAndFeel& lookAndFeel);

    const juce::String& text() const noexcept { return text_; }

    void paint(juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    PanelLookAndFeel& lookAndFeel_;
    const juce::String text_;
};

}  // namespace acfx::plugin

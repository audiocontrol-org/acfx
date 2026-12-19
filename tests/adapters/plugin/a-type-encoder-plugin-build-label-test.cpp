// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-build-label-test.cpp: the build label in the A-type panel's advanced drawer
// (visual design docs/a-type-encoder/panel-visual-design.md §17): it shows the identifier the build
// generated (adapters/plugin/plugin-build-stamp.cmake), "build <short SHA>[+dirty], YYYY-MM-DD HH:MM",
// reports it to accessibility as read-only static text, and takes no keyboard focus.

#include "a-type-encoder-plugin-editor-test-support.h"

#include "a-type-encoder/advanced-section.h"
#include "a-type-encoder/build-label.h"

#include <regex>
#include <string>

using namespace plugin_test;

TEST_CASE("the advanced drawer shows the build's generated identifier") {
    const std::string id = acfx::plugin::buildIdentifier().toStdString();
    INFO("identifier: " << id);
    CHECK_FALSE(id.empty());
    CHECK(std::regex_match(id, std::regex(R"(build [0-9a-f]{7,40}(\+dirty)?, \d{4}-\d{2}-\d{2} \d{2}:\d{2})")));

    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    editor->setAdvancedOpen(true);
    acfx::plugin::BuildLabel& label = editor->advanced().buildLabel();
    CHECK(label.text().toStdString() == id);
    CHECK(label.isVisible());
    CHECK(label.getParentComponent() == &editor->advanced());
    CHECK(editor->advanced().isVisible());
    CHECK_FALSE(label.getWantsKeyboardFocus());

    // The handler JUCE would make for it (getAccessibilityHandler() needs a native window, which a
    // headless test has not).
    const std::unique_ptr<juce::AccessibilityHandler> handler = label.createAccessibilityHandler();
    REQUIRE(handler != nullptr);
    CHECK(handler->getRole() == juce::AccessibilityRole::staticText);
    CHECK(handler->getTitle() == "build");
    REQUIRE(handler->getValueInterface() != nullptr);
    CHECK(handler->getValueInterface()->isReadOnly());
    CHECK(handler->getValueInterface()->getCurrentValueAsString().toStdString() == id);
}

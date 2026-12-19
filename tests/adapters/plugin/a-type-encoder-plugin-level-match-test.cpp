// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-level-match-test.cpp: Level match in the "acfx A-Type Encoder" plugin (level
// match plan, Task 4; design docs/superpowers/specs/2026-12-19-a-type-encoder-level-match-design.md
// §4, visual design docs/a-type-encoder/panel-visual-design.md §16):
//   - the plugin: a host parameter, default on; a session saved before it existed restores it on;
//     a program change leaves it alone;
//   - the panel: the toggle follows the parameter and reports it to accessibility; the readout
//     shows the meter feed's gain ("match +3.1 dB", "match off", "limit +48.0 dB" when the gain is
//     held at the limit), dim while NR is in and bright while NR out; on the live feed it equals
//     the effect's levelMatchDb to one decimal; the toggle and the readout come right after NR in-out in the Tab order.

#include "a-type-encoder-plugin-editor-test-support.h"

#include "a-type-encoder/level-match.h"
#include "a-type-encoder/lit-button.h"
#include "a-type-encoder/panel-footer.h"
#include "a-type-encoder/meter-display.h"
#include "a-type-encoder/panel-face.h"

#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

using namespace plugin_test;
namespace effect = acfx::a_type_encoder_effect;

namespace {

bool levelMatchParameterOn(PluginProcessor& proc) { return parameterNamed(proc, "Level match").getValue() >= 0.5f; }

// A reading as the timer would make it from one frame carrying `db`, `on` and `clamped`.
acfx::plugin::MeterReading readingWith(float db, bool on, bool clamped = false) {
    std::array<effect::MeterFrame, 1> frames{};
    frames[0].samples = 64;
    frames[0].failedChannel = -1;
    frames[0].levelMatchDb = db;
    frames[0].levelMatchOn = on;
    frames[0].levelMatchClamped = clamped;
    return acfx::plugin::combineFrames(acfx::span<const effect::MeterFrame>(frames.data(), frames.size()));
}

void show(ATypeEncoderEditor& editor, const acfx::plugin::MeterReading& r) { editor.face().update(r, kTick, "", 48000.0); }

juce::String accessibleValue(juce::Component& c) {
    const std::unique_ptr<juce::AccessibilityHandler> h = c.createAccessibilityHandler();
    REQUIRE(h != nullptr);
    auto* value = h->getValueInterface();
    REQUIRE(value != nullptr);
    return value->getCurrentValueAsString();
}

// The screen reader's toggle action (VoiceOver's press on a checkable element), as JUCE's button
// accessibility handler runs it: the button's state flips first, then its click message.
void accessibilityToggle(juce::Component& c) {
    const std::unique_ptr<juce::AccessibilityHandler> h = c.createAccessibilityHandler();
    REQUIRE(h != nullptr);
    REQUIRE(h->getActions().invoke(juce::AccessibilityActionType::toggle));
}

const juce::String kMinus = juce::String::charToString(static_cast<juce::juce_wchar>(0x2212));

// The readout's expected text for a gain, built independently of the panel: one decimal, "+" for
// a positive value, a true minus for a negative one, none for a value that rounds to zero.
juce::String expectedGainText(double db) {
    const long tenths = std::lround(db * 10.0);
    const juce::String sign = tenths > 0 ? "+" : tenths < 0 ? kMinus : "";
    return "match " + sign + juce::String(static_cast<double>(std::labs(tenths)) / 10.0, 1) + " dB";
}

}  // namespace

TEST_CASE("plugin: Level match is a host parameter, default on") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto& p = parameterNamed(*proc, "Level match");
    CHECK(p.isAutomatable());
    CHECK(p.getDefaultValue() == 1.0f);
    CHECK(levelMatchParameterOn(*proc));
    runSine(*proc, 2, 1);
    CHECK(proc->effect().configuration().levelMatch);
    setPlain(*proc, "Level match", 0.0f);
    runSine(*proc, 2, 1);
    CHECK_FALSE(proc->effect().configuration().levelMatch);
}

TEST_CASE("plugin: an old session without Level match restores it on") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    setPlain(*proc, "Level match", 0.0f);
    REQUIRE_FALSE(levelMatchParameterOn(*proc));
    // A session from before the parameter: every other parameter named, Level match absent.
    juce::XmlElement xml("ACFX_PLUGIN_STATE");
    xml.setAttribute("version", 1);
    for (const auto& d : acfx::kATypeEncoderParams) {
        if (std::string(d.name) == "Level match") continue;
        auto* row = xml.createNewChildElement("PARAMETER");
        row->setAttribute("id", juce::String(std::string(d.name)));
        row->setAttribute("value", static_cast<double>(d.defaultValue));
    }
    juce::MemoryBlock blob;
    juce::AudioProcessor::copyXmlToBinary(xml, blob);
    proc->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(levelMatchParameterOn(*proc));
}

TEST_CASE("plugin: a program change leaves Level match alone") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    for (const float value : {0.0f, 1.0f}) {
        setPlain(*proc, "Level match", value);
        for (int i = 0; i < proc->getNumPrograms(); ++i) {
            INFO("program " << i << ", Level match " << value);
            proc->setCurrentProgram(i);
            CHECK(levelMatchParameterOn(*proc) == (value >= 0.5f));
        }
    }
}

TEST_CASE("panel: the Level match toggle follows the parameter and reports it to accessibility") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    auto& toggle = boundNamed<acfx::plugin::LevelMatchToggle>(*editor, "Level match");
    CHECK(&toggle == &editor->face().levelMatchToggle());
    CHECK(toggle.getTitle() == "level match");
    juce::Component& asComponent = toggle;  // the handler JUCE would make (needs no native window)
    const auto checked = [&asComponent] {
        const std::unique_ptr<juce::AccessibilityHandler> h = asComponent.createAccessibilityHandler();
        REQUIRE(h != nullptr);
        CHECK(h->getCurrentState().isCheckable());
        return h->getCurrentState().isChecked();
    };
    CHECK(checked());  // default on
    setPlain(*proc, "Level match", 0.0f);  // the host
    CHECK_FALSE(checked());
    HostListener host(*proc);
    click(toggle);  // the user: one complete gesture
    CHECK(levelMatchParameterOn(*proc));
    CHECK(checked());
    auto& p = parameterNamed(*proc, "Level match");
    CHECK(host.beginsOf(p) == 1);
    CHECK(host.endsOf(p) == 1);
    CHECK(toggle.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)));
    CHECK_FALSE(levelMatchParameterOn(*proc));
}

TEST_CASE("panel: the readout shows the feed's gain") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    acfx::plugin::PanelFace& face = editor->face();
    CHECK(face.levelMatchText() == juce::String("match ") + juce::String::charToString(static_cast<juce::juce_wchar>(0x2014)));
    show(*editor, readingWith(3.14f, true));
    CHECK(face.levelMatchText() == "match +3.1 dB");
    CHECK(accessibleValue(face.levelMatchReadout()) == "match +3.1 dB");
    CHECK(face.levelMatchReadout().getTitle() == "level match gain");
    show(*editor, readingWith(-1.25f, true));
    CHECK(face.levelMatchText() == "match " + kMinus + "1.3 dB");
    show(*editor, readingWith(-0.04f, true));
    CHECK(face.levelMatchText() == "match 0.0 dB");
    show(*editor, readingWith(3.14f, false));
    CHECK(face.levelMatchText() == "match off");
    CHECK(accessibleValue(face.levelMatchReadout()) == "match off");
    // Held at the limit: the word says so, the value is the gain; the accessible value spells it out.
    show(*editor, readingWith(48.0f, true, true));
    CHECK(face.levelMatchText() == "limit +48.0 dB");
    CHECK(accessibleValue(face.levelMatchReadout()) == "match held at its limit, +48.0 dB; the gap is larger");
    show(*editor, readingWith(-48.0f, true, true));
    CHECK(face.levelMatchText() == "limit " + kMinus + "48.0 dB");
    show(*editor, readingWith(48.0f, true, false));  // at 48 dB but not clamped: a plain match
    CHECK(face.levelMatchText() == "match +48.0 dB");
    CHECK(accessibleValue(face.levelMatchReadout()) == "match +48.0 dB");
    show(*editor, readingWith(3.14f, false));
    // A tick with no frame keeps what is shown.
    const std::array<effect::MeterFrame, 1> unused{};
    show(*editor, acfx::plugin::combineFrames(acfx::span<const effect::MeterFrame>(unused.data(), 0)));
    CHECK(face.levelMatchText() == "match off");

    // Dim while NR is in, bright while NR is out (Bypass on).
    show(*editor, readingWith(2.0f, true));
    CHECK_FALSE(face.levelMatchBright());
    setPlain(*proc, "Bypass", 1.0f);
    show(*editor, readingWith(2.0f, true));
    CHECK(face.levelMatchBright());
    setPlain(*proc, "Bypass", 0.0f);
    editor->tick(kTick);
    CHECK_FALSE(face.levelMatchBright());
}

TEST_CASE("panel: the readout follows the effect's own feed") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    (void)runSine(*proc, 2, 120, 512);  // 1.28 s: past the first 100 ms hop, so the gain is measured
    editor->tick(kTick);
    REQUIRE(editor->lastReading().frames > 0);
    CHECK(editor->lastReading().levelMatchOn);
    CHECK(editor->face().levelMatchText() != juce::String("match ") + juce::String::charToString(static_cast<juce::juce_wchar>(0x2014)));
    CHECK(std::abs(proc->effect().levelMatchDb()) > 0.05);  // a real gain, not the 0.0 a stale reading shows
    CHECK(editor->face().levelMatchText() == expectedGainText(proc->effect().levelMatchDb()));
    setPlain(*proc, "Level match", 0.0f);
    (void)runSine(*proc, 2, 4, 512);
    editor->tick(kTick);
    CHECK(editor->face().levelMatchText() == "match off");
}

TEST_CASE("panel: the toggle and readout are in the Tab order right after NR in-out") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    juce::Component& content = editor->content();
    const std::unique_ptr<juce::ComponentTraverser> traverser = content.createKeyboardFocusTraverser();
    REQUIRE(traverser != nullptr);
    std::vector<std::string> titles;
    for (auto* c : traverser->getAllComponents(&content)) titles.push_back(c->getTitle().toStdString());
    REQUIRE(titles.size() >= 5);
    CHECK(titles[1] == "NR in-out");
    CHECK(titles[2] == "level match");
    CHECK(titles[3] == "level match gain");
    CHECK(titles[4] == "band 1");
    CHECK(traverser->getNextComponent(&editor->face().levelMatchToggle()) == &editor->face().levelMatchReadout());
}

TEST_CASE("panel: the toggle's and the readout's hit areas do not overlap") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    CHECK_FALSE(editor->face().levelMatchToggle().getBounds().intersects(editor->face().levelMatchReadout().getBounds()));
}

TEST_CASE("panel: the screen reader's toggle action flips each switch, both ways") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    SUBCASE("Level match") {
        auto& toggle = boundNamed<acfx::plugin::LevelMatchToggle>(*editor, "Level match");
        REQUIRE(levelMatchParameterOn(*proc));
        accessibilityToggle(toggle);
        CHECK_FALSE(levelMatchParameterOn(*proc));
        CHECK_FALSE(toggle.getToggleState());
        accessibilityToggle(toggle);
        CHECK(levelMatchParameterOn(*proc));
        CHECK(toggle.getToggleState());
    }
    SUBCASE("NR in-out (lit when Bypass is off)") {
        auto& nr = boundNamed<acfx::plugin::LitButton>(*editor, "Bypass");
        REQUIRE(parameterNamed(*proc, "Bypass").getValue() < 0.5f);
        accessibilityToggle(nr);
        CHECK(parameterNamed(*proc, "Bypass").getValue() > 0.5f);
        CHECK_FALSE(nr.getToggleState());
        accessibilityToggle(nr);
        CHECK(parameterNamed(*proc, "Bypass").getValue() < 0.5f);
        CHECK(nr.getToggleState());
    }
    SUBCASE("the bands") {
        for (const char* name : {"Band 1", "Band 2", "Band 3", "Band 4"}) {
            INFO(name);
            auto& band = boundNamed<acfx::plugin::LitButton>(*editor, name);
            const bool before = parameterNamed(*proc, name).getValue() > 0.5f;
            accessibilityToggle(band);
            CHECK((parameterNamed(*proc, name).getValue() > 0.5f) == !before);
            CHECK(band.getToggleState() == !before);
            accessibilityToggle(band);
            CHECK((parameterNamed(*proc, name).getValue() > 0.5f) == before);
            CHECK(band.getToggleState() == before);
        }
    }
    SUBCASE("the gain link") {
        REQUIRE_FALSE(editor->face().gainLinkOn());
        accessibilityToggle(editor->face().linkToggle());
        CHECK(editor->face().gainLinkOn());
        CHECK(editor->face().linkToggle().getToggleState());
        CHECK(static_cast<bool>(proc->editorProperty("gainLink")));
        accessibilityToggle(editor->face().linkToggle());
        CHECK_FALSE(editor->face().gainLinkOn());
        CHECK_FALSE(editor->face().linkToggle().getToggleState());
        CHECK_FALSE(static_cast<bool>(proc->editorProperty("gainLink")));
    }
    SUBCASE("the advanced disclosure") {
        REQUIRE_FALSE(editor->advancedOpen());
        accessibilityToggle(editor->footer().disclosure());
        CHECK(editor->advancedOpen());
        CHECK(editor->footer().disclosure().getToggleState());
        accessibilityToggle(editor->footer().disclosure());
        CHECK_FALSE(editor->advancedOpen());
        CHECK_FALSE(editor->footer().disclosure().getToggleState());
    }
}

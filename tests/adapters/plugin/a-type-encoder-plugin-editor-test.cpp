// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-editor-test.cpp: the "acfx A-Type Encoder" plugin's own panel (plugin panel
// plan docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md, Tasks 4 and 7):
//   - the build's editor selection point names ATypeEncoderEditor for this plugin;
//   - every parameter has a bound control; a band button's click switches its band; a typed value
//     in a linked Input moves Output the opposite way; the panel shows the refusal at an
//     unsupported rate; it opens before prepareToPlay; a reopened panel starts from fresh frames;
//     mono disables the stereo-link control; a program chosen by the host updates the selector and
//     its "modified" mark; the clear-failure action reaches the effect; a state restore with the
//     panel open and the link on returns (no deadlock) and the timer picks up the restored link;
//   - snapshots of the panel at 1x and 2x, written to the build's tests directory for review.

#include "a-type-encoder-plugin-test-support.h"

#include ACFX_EDITOR_HEADER
#include "a-type-encoder/advanced-section.h"
#include "a-type-encoder/bound-control.h"
#include "a-type-encoder/lit-button.h"
#include "a-type-encoder/panel-face.h"
#include "a-type-encoder/panel-knob.h"

#include <set>
#include <string>

using namespace plugin_test;
using acfx::plugin::ATypeEncoderEditor;

namespace {

constexpr double kTick = 1.0 / 30.0;

std::unique_ptr<ATypeEncoderEditor> openEditor(PluginProcessor& proc) {
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* raw = dynamic_cast<ATypeEncoderEditor*>(base.get());
    REQUIRE(raw != nullptr);
    base.release();
    return std::unique_ptr<ATypeEncoderEditor>(raw);
}

void collectBound(juce::Component& c, std::vector<acfx::plugin::BoundControl*>& out) {
    if (auto* b = dynamic_cast<acfx::plugin::BoundControl*>(&c)) out.push_back(b);
    for (auto* child : c.getChildren()) collectBound(*child, out);
}

template <typename T>
T& boundNamed(juce::Component& root, const char* parameterId) {
    std::vector<acfx::plugin::BoundControl*> all;
    collectBound(root, all);
    for (auto* b : all) {
        if (b->parameterId() != juce::String(parameterId)) continue;
        if (auto* t = dynamic_cast<T*>(b)) return *t;
    }
    FAIL("no control bound to " << parameterId);
    throw std::logic_error("unreachable");
}

// A mouse click on a component, as a host's window would deliver it (down, then up, inside it).
void click(juce::Component& c) {
    const juce::Point<float> at = c.getLocalBounds().getCentre().toFloat();
    const juce::Time now = juce::Time::getCurrentTime();
    const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier,
                             juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                             juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                             juce::MouseInputSource::defaultTiltY, &c, &c, now, at, now, 1, false);
    c.mouseDown(e);
    c.mouseUp(e.withNewPosition(at));
}

float plainOf(PluginProcessor& proc, const char* name) {
    auto& p = parameterNamed(proc, name);
    if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(&p)) return r->getText(p.getValue(), 0).getFloatValue();
    FAIL("not a ranged parameter: " << name);
    return 0.0f;
}

juce::File snapshotDirectory() {
#ifdef ACFX_PANEL_SNAPSHOT_DIR
    return juce::File(juce::String(ACFX_PANEL_SNAPSHOT_DIR));
#else
    return juce::File::getCurrentWorkingDirectory();
#endif
}

void writeSnapshot(juce::Component& c, float scale, const char* name) {
    const juce::Image image = c.createComponentSnapshot(c.getLocalBounds(), true, scale);
    const juce::File file = snapshotDirectory().getChildFile(name);
    file.deleteFile();
    juce::FileOutputStream out(file);
    REQUIRE(out.openedOk());
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(image, out));
    MESSAGE("panel snapshot: " << file.getFullPathName());
}

}  // namespace

TEST_CASE("A-type plugin opens its own editor") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    REQUIRE(proc->hasEditor());
    const std::unique_ptr<juce::AudioProcessorEditor> editor(proc->createEditor());
    REQUIRE(editor != nullptr);
    CHECK(dynamic_cast<ATypeEncoderEditor*>(editor.get()) != nullptr);
}

TEST_CASE("every parameter has a bound control") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    std::vector<acfx::plugin::BoundControl*> bound;
    collectBound(*editor, bound);
    std::set<std::string> ids;
    for (auto* b : bound) ids.insert(b->parameterId().toStdString());
    std::set<std::string> names;
    for (const auto& d : acfx::kATypeEncoderParams) names.insert(std::string(d.name));
    CHECK(bound.size() == names.size());
    CHECK(ids == names);
}

TEST_CASE("band button toggles its band") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    REQUIRE(parameterNamed(*proc, "Band 2").getValue() < 0.5f);
    auto& band2 = boundNamed<acfx::plugin::LitButton>(*editor, "Band 2");
    click(band2);
    CHECK(parameterNamed(*proc, "Band 2").getValue() > 0.5f);
    CHECK(band2.getToggleState());
    click(band2);
    CHECK(parameterNamed(*proc, "Band 2").getValue() < 0.5f);

    // NR in-out is lit when the encoder is in: a click bypasses it.
    auto& nr = boundNamed<acfx::plugin::LitButton>(*editor, "Bypass");
    CHECK(nr.getToggleState());
    click(nr);
    CHECK(parameterNamed(*proc, "Bypass").getValue() > 0.5f);
    CHECK_FALSE(nr.getToggleState());
}

TEST_CASE("linked input drag moves output") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    click(editor->face().linkToggle());
    REQUIRE(editor->face().gainLinkOn());
    auto& input = boundNamed<acfx::plugin::PanelKnob>(*editor, "Input");
    input.enterText("+6");
    CHECK(plainOf(*proc, "Input") == doctest::Approx(6.0f).epsilon(1e-4));
    CHECK(plainOf(*proc, "Output") == doctest::Approx(-6.0f).epsilon(1e-4));

    // Reaching the rail exactly is no mismatch.
    input.enterText("24");
    CHECK(plainOf(*proc, "Output") == doctest::Approx(-24.0f).epsilon(1e-4));
    CHECK_FALSE(editor->face().gainLinkMismatch());

    // With the link off the two knobs move alone; back on, the offset is kept.
    click(editor->face().linkToggle());
    REQUIRE_FALSE(editor->face().gainLinkOn());
    input.enterText("0");
    CHECK(plainOf(*proc, "Output") == doctest::Approx(-24.0f).epsilon(1e-4));
    auto& output = boundNamed<acfx::plugin::PanelKnob>(*editor, "Output");
    output.enterText("-10");
    CHECK(plainOf(*proc, "Input") == doctest::Approx(0.0f).epsilon(1e-4));
    click(editor->face().linkToggle());
    REQUIRE(editor->face().gainLinkOn());

    // Past the rail the follower stops and the mismatch shows (Output wants -34, pinned at -24) ...
    input.enterText("24");
    CHECK(plainOf(*proc, "Output") == doctest::Approx(-24.0f).epsilon(1e-4));
    CHECK(editor->face().gainLinkMismatch());
    // ... and it clears when the follower leaves the rail (Output wants -24 - (10 - 24) = -10).
    input.enterText("10");
    CHECK(plainOf(*proc, "Output") == doctest::Approx(-10.0f).epsilon(1e-4));
    CHECK_FALSE(editor->face().gainLinkMismatch());

    // The output leads too.
    output.enterText("-4");
    CHECK(plainOf(*proc, "Input") == doctest::Approx(4.0f).epsilon(1e-4));
}

TEST_CASE("host automation of one gain does not move the other, even linked") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    click(editor->face().linkToggle());
    setPlain(*proc, "Input", 5.0f);
    CHECK(plainOf(*proc, "Output") == doctest::Approx(0.0f));
}

TEST_CASE("the panel shows the refusal at an unsupported rate") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    proc->prepareToPlay(32000.0, 64);
    const std::string message = proc->prepareError();
    REQUIRE_FALSE(message.empty());
    auto editor = openEditor(*proc);
    editor->tick(kTick);
    // Design §9.5 (ruling R8): the sentence is built from the host's rate and the effect's
    // supported rates, not from the message.
    CHECK(editor->face().noticeText() ==
          "Silent at 32 kHz. The encoder runs at 44.1, 48, 64, 88.2, 96, 176.4 and 192 kHz.");
    // Another refused rate is named; an accepted one clears the notice.
    proc->prepareToPlay(22050.0, 64);
    editor->tick(kTick);
    CHECK(editor->face().noticeText() ==
          "Silent at 22.05 kHz. The encoder runs at 44.1, 48, 64, 88.2, 96, 176.4 and 192 kHz.");
    proc->prepareToPlay(48000.0, 64);
    REQUIRE(proc->prepareError().empty());
    editor->tick(kTick);
    CHECK(editor->face().noticeText().isEmpty());
}

TEST_CASE("lit buttons, the link and the disclosure report their state to accessibility") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    // The handler JUCE would make for the component (getAccessibilityHandler() needs a native
    // window, which a headless test has not).
    const auto checked = [](juce::Component& c) {
        const std::unique_ptr<juce::AccessibilityHandler> h = c.createAccessibilityHandler();
        REQUIRE(h != nullptr);
        CHECK(h->getCurrentState().isCheckable());
        return h->getCurrentState().isChecked();
    };
    auto& band2 = boundNamed<acfx::plugin::LitButton>(*editor, "Band 2");
    CHECK_FALSE(checked(band2));
    setPlain(*proc, "Band 2", 1.0f);
    CHECK(checked(band2));
    auto& nr = boundNamed<acfx::plugin::LitButton>(*editor, "Bypass");
    CHECK(checked(nr));  // lit: the encoder in
    setPlain(*proc, "Bypass", 1.0f);
    CHECK_FALSE(checked(nr));
    CHECK_FALSE(checked(editor->face().linkToggle()));
    click(editor->face().linkToggle());
    CHECK(checked(editor->face().linkToggle()));
    CHECK_FALSE(checked(editor->footer().disclosure()));
    editor->setAdvancedOpen(true);
    CHECK(checked(editor->footer().disclosure()));
}

// JUCE's TextEditor turns Return and Escape into posted command messages, and this test has no
// message loop (modal loops are off): deliver the message the key posted, as the loop would. The
// ids are juce_TextEditor.cpp's TextEditorDefs at the pinned JUCE commit.
void deliverPostedKey(juce::TextEditor& entry, int commandId) {
    static_cast<juce::Component&>(entry).handleCommandMessage(commandId);
}
constexpr int kTextEditorReturnMessage = 0x10003002;
constexpr int kTextEditorEscapeMessage = 0x10003003;
constexpr int kTextEditorFocusLossMessage = 0x10003004;

TEST_CASE("Return on a focused knob opens its value entry; committing returns focus to the knob") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    // Keyboard focus needs a window: put the editor on the desktop for this case.
    editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
    editor->setVisible(true);
    auto& knob = boundNamed<acfx::plugin::PanelKnob>(*editor, "Input");
    juce::Slider& slider = knob.slider();
    juce::Label& value = knob.valueLabel();
    slider.grabKeyboardFocus();
    REQUIRE(slider.hasKeyboardFocus(false));

    CHECK(slider.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    REQUIRE(value.isBeingEdited());
    juce::TextEditor* entry = value.getCurrentTextEditor();
    REQUIRE(entry != nullptr);
    CHECK(entry->hasKeyboardFocus(false));
    entry->setText("+6", juce::dontSendNotification);
    CHECK(entry->keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    deliverPostedKey(*entry, kTextEditorReturnMessage);
    CHECK_FALSE(value.isBeingEdited());
    CHECK(plainOf(*proc, "Input") == doctest::Approx(6.0f).epsilon(1.0e-4));
    CHECK(slider.hasKeyboardFocus(false));

    // Escape leaves the value and also returns focus.
    CHECK(slider.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    REQUIRE(value.isBeingEdited());
    entry = value.getCurrentTextEditor();
    REQUIRE(entry != nullptr);
    entry->setText("-3", juce::dontSendNotification);
    CHECK(entry->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));
    deliverPostedKey(*entry, kTextEditorEscapeMessage);
    CHECK_FALSE(value.isBeingEdited());
    CHECK(plainOf(*proc, "Input") == doctest::Approx(6.0f).epsilon(1.0e-4));
    CHECK(slider.hasKeyboardFocus(false));

    // Moving the focus elsewhere while the entry is open closes it and leaves the focus there.
    CHECK(slider.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    REQUIRE(value.isBeingEdited());
    entry = value.getCurrentTextEditor();
    REQUIRE(entry != nullptr);
    juce::Slider& other = boundNamed<acfx::plugin::PanelKnob>(*editor, "Output").slider();
    other.grabKeyboardFocus();
    deliverPostedKey(*entry, kTextEditorFocusLossMessage);
    CHECK_FALSE(value.isBeingEdited());
    CHECK(other.hasKeyboardFocus(false));
    CHECK_FALSE(slider.hasKeyboardFocus(false));
    // And a band button.
    slider.grabKeyboardFocus();
    CHECK(slider.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)));
    REQUIRE(value.isBeingEdited());
    entry = value.getCurrentTextEditor();
    REQUIRE(entry != nullptr);
    auto& band = boundNamed<acfx::plugin::LitButton>(*editor, "Band 3");
    band.grabKeyboardFocus();
    deliverPostedKey(*entry, kTextEditorFocusLossMessage);
    CHECK_FALSE(value.isBeingEdited());
    CHECK(band.hasKeyboardFocus(false));
    CHECK_FALSE(slider.hasKeyboardFocus(false));
    editor->removeFromDesktop();
}

TEST_CASE("keyboard focus follows the design's order with the drawer open") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    editor->setAdvancedOpen(true);
    juce::Component& content = editor->content();
    const std::unique_ptr<juce::ComponentTraverser> traverser = content.createKeyboardFocusTraverser();
    REQUIRE(traverser != nullptr);
    std::vector<std::string> titles;
    for (auto* c : traverser->getAllComponents(&content)) titles.push_back(c->getTitle().toStdString());
    std::string joined;
    for (const auto& t : titles) joined += "[" + t + "] ";
    INFO("traversal: " << joined);
    const std::vector<std::string> expected{"preset", "NR in-out", "band 1", "band 2", "band 3", "band 4",
                                            "input", "amount", "output", "gain link", "advanced", "reference",
                                            "detector timing", "band 1 correction gain", "band 2 correction gain",
                                            "band 3 correction gain", "band 4 correction gain", "stereo link"};
    CHECK(titles == expected);
    juce::Component* afterDisclosure = traverser->getNextComponent(&editor->footer().disclosure());
    REQUIRE(afterDisclosure != nullptr);
    CHECK(afterDisclosure->getTitle() == "reference");
    // Closed, the drawer's controls are not in the order.
    editor->setAdvancedOpen(false);
    titles.clear();
    for (auto* c : traverser->getAllComponents(&content)) titles.push_back(c->getTitle().toStdString());
    CHECK(titles.back() == "advanced");
}

TEST_CASE("the editor opens before prepareToPlay") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    editor->tick(kTick);
    CHECK(editor->face().inputMeterDb() == -std::numeric_limits<double>::infinity());
    CHECK(editor->face().outputMeterDb() == -std::numeric_limits<double>::infinity());
    CHECK(editor->lastReading().frames == 0);
}

TEST_CASE("reopening the editor starts from fresh frames") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo(), 48000.0, 64);
    (void)runSine(*proc, 2, 2000, 64);
    auto editor = openEditor(*proc);
    editor->tick(kTick);
    CHECK(editor->lastReading().frames <= static_cast<int>(acfx::a_type_encoder_effect::kMeterRingCapacity));
    std::size_t left = proc->effectForEditor().meterRing().drain([](const auto&) {});
    CHECK(left == 0);

    // And frames that arrive with the panel open reach the meters.
    (void)runSine(*proc, 2, 20, 64);
    editor->tick(kTick);
    CHECK(editor->lastReading().frames == 20);
    CHECK(editor->face().inputMeterDb() > -40.0);
}

TEST_CASE("mono disables the stereo-link control") {
    auto mono = makePrepared(juce::AudioChannelSet::mono());
    auto editorMono = openEditor(*mono);
    CHECK_FALSE(boundNamed<juce::Component>(*editorMono, "Stereo link").isEnabled());
    auto stereo = makePrepared(juce::AudioChannelSet::stereo());
    auto editorStereo = openEditor(*stereo);
    CHECK(boundNamed<juce::Component>(*editorStereo, "Stereo link").isEnabled());
}

TEST_CASE("a program chosen by the host updates the selector") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    proc->setCurrentProgram(0);
    editor->tick(kTick);
    CHECK(editor->face().presetText() == proc->getProgramName(0));
    CHECK_FALSE(editor->face().presetModified());
    setPlain(*proc, "Band 1 correction gain", -3.0f);
    editor->tick(kTick);
    CHECK(editor->face().presetModified());
    // Bypass is not part of a preset: it never marks it modified.
    setPlain(*proc, "Band 1 correction gain", 0.0f);
    setPlain(*proc, "Bypass", 1.0f);
    editor->tick(kTick);
    CHECK_FALSE(editor->face().presetModified());
}

TEST_CASE("choosing a preset on the panel sets the program and leaves Bypass alone") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    setPlain(*proc, "Bypass", 1.0f);
    editor->face().choosePreset(3);
    CHECK(proc->getCurrentProgram() == 3);
    CHECK(parameterNamed(*proc, "Bypass").getValue() > 0.5f);
    CHECK(parameterNamed(*proc, "Band 4").getValue() > 0.5f);
    CHECK(parameterNamed(*proc, "Band 3").getValue() < 0.5f);
}

TEST_CASE("clear failure from the panel") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    acfx::a_type_encoder::RealtimeNewtonOptions cap;
    cap.maxIterations = 1;
    cap.rescueMaxIterations = 1;
    proc->effectForEditor().setEngineOptions(cap);
    proc->effectForEditor().setEnginePath(acfx::ATypeEncoderEffect::EnginePath::scalar);
    proc->prepareToPlay(48000.0, 256);
    REQUIRE(proc->prepareError().empty());
    auto editor = openEditor(*proc);
    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;
    for (int k = 0; k < 8; ++k) {
        for (int i = 0; i < 256; ++i) {
            const float s = static_cast<float>(0.9 * std::sin(2.0 * M_PI * 5000.0 * (k * 256 + i) / 48000.0));
            buffer.setSample(0, i, s);
            buffer.setSample(1, i, s);
        }
        proc->processBlock(buffer, midi);
    }
    editor->tick(kTick);
    REQUIRE(editor->lastReading().failed);
    const int ch = editor->lastReading().failedChannel;
    REQUIRE((ch == 0 || ch == 1));
    CHECK(editor->footer().statusText().startsWith("Solve failed on channel " + juce::String(ch + 1) + ":"));
    REQUIRE(editor->footer().clearFailureButton().isVisible());
    CHECK_FALSE(proc->effectForEditor().clearFailureRequested());
    click(editor->footer().clearFailureButton());
    CHECK(proc->effectForEditor().clearFailureRequested());
}

TEST_CASE("a state restore with the panel open and the link on does not deadlock") {
    auto source = makePrepared(juce::AudioChannelSet::stereo());
    source->setEditorProperty("gainLink", false);
    setPlain(*source, "Input", 7.0f);
    juce::MemoryBlock blob;
    source->getStateInformation(blob);

    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    click(editor->face().linkToggle());
    editor->tick(kTick);
    REQUIRE(editor->face().gainLinkOn());
    proc->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    editor->tick(kTick);
    CHECK_FALSE(editor->face().gainLinkOn());
    CHECK(plainOf(*proc, "Input") == doctest::Approx(7.0f));
    CHECK(plainOf(*proc, "Output") == doctest::Approx(0.0f));

    // And the other way: a restored "1" turns it on.
    source->setEditorProperty("gainLink", true);
    source->getStateInformation(blob);
    proc->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    editor->tick(kTick);
    CHECK(editor->face().gainLinkOn());
}

TEST_CASE("the advanced drawer and the scale are saved with the editor state") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    CHECK(editor->getWidth() == 800);
    CHECK(editor->getHeight() == 460);
    editor->setAdvancedOpen(true);
    CHECK(editor->getHeight() == 640);
    editor->tick(kTick);
    CHECK(static_cast<bool>(proc->editorProperty("advancedOpen")));
    editor.reset();
    auto reopened = openEditor(*proc);
    CHECK(reopened->getHeight() == 640);
    CHECK(reopened->advancedOpen());
}

TEST_CASE("snapshot") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    setPlain(*proc, "Input", 4.0f);
    setPlain(*proc, "Output", -4.0f);
    click(editor->face().linkToggle());  // the mockups show the link on
    (void)runSine(*proc, 2, 40, 512);
    for (int k = 0; k < 12; ++k) {
        (void)runSine(*proc, 2, 3, 512);
        editor->tick(kTick);
    }
    writeSnapshot(*editor, 1.0f, "a-type-encoder-panel-1x.png");
    writeSnapshot(*editor, 2.0f, "a-type-encoder-panel-2x.png");
    editor->setAdvancedOpen(true);
    setPlain(*proc, "Band 4 correction gain", -2.0f);
    editor->tick(kTick);
    writeSnapshot(*editor, 1.0f, "a-type-encoder-panel-advanced-1x.png");
    writeSnapshot(*editor, 2.0f, "a-type-encoder-panel-advanced-2x.png");

    // The gain-link mismatch with the drawer open (Output pinned at -24 dB): its caption must stay
    // clear of the drawer's top.
    click(editor->face().linkToggle());  // off: move Output alone, then link again
    boundNamed<acfx::plugin::PanelKnob>(*editor, "Output").enterText("-10");
    click(editor->face().linkToggle());
    boundNamed<acfx::plugin::PanelKnob>(*editor, "Input").enterText("24");  // Output wants -30
    REQUIRE(editor->face().gainLinkMismatch());
    editor->tick(kTick);
    writeSnapshot(*editor, 1.0f, "a-type-encoder-panel-mismatch-advanced-1x.png");
    writeSnapshot(*editor, 2.0f, "a-type-encoder-panel-mismatch-advanced-2x.png");
}

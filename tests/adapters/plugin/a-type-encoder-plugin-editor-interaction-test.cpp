// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-editor-interaction-test.cpp: the A-type panel's behaviour under real input
// and live host changes (final whole-branch review fixes, 2026-12-18):
//   - a host layout change between mono and stereo with the panel open: the stereo-link control's
//     enabled state and its "not used in mono" caption follow, both ways;
//   - the ref-level meter's tooltip is reachable and it reports its value to accessibility;
//   - the reference lamp reports lit / unlit to accessibility;
//   - a real mouse drag and a wheel move on the linked Input move Output, with every gesture
//     closed; an Alt-click reset followed by a drag moves nothing without a gesture;
//   - a host change to the very knob being held does not move the follower;
//   - a preset chosen on the panel tells the host the program changed.

#include "a-type-encoder-plugin-editor-test-support.h"

#include "a-type-encoder/advanced-section.h"
#include "a-type-encoder/panel-face.h"
#include "a-type-encoder/panel-knob.h"
#include "a-type-encoder/ref-meter.h"

using namespace plugin_test;

namespace {

juce::AudioProcessor::BusesLayout layoutOf(const juce::AudioChannelSet& set) {
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add(set);
    l.outputBuses.add(set);
    return l;
}

juce::String accessibleValue(juce::Component& c) {
    const std::unique_ptr<juce::AccessibilityHandler> h = c.createAccessibilityHandler();
    REQUIRE(h != nullptr);
    auto* value = h->getValueInterface();
    REQUIRE(value != nullptr);
    return value->getCurrentValueAsString();
}

// Runs the sine through the processor and ticks the panel, ~1 s of audio at 48 kHz.
void play(PluginProcessor& proc, ATypeEncoderEditor& editor, int ticks = 30) {
    for (int k = 0; k < ticks; ++k) {
        (void)runSine(proc, proc.getMainBusNumInputChannels(), 3, 512);
        editor.tick(kTick);
    }
}

}  // namespace

TEST_CASE("a host layout change with the panel open updates the stereo-link control") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    auto& link = boundNamed<juce::Component>(*editor, "Stereo link");
    editor->tick(kTick);
    REQUIRE(link.isEnabled());
    REQUIRE_FALSE(editor->advanced().monoCaptionShown());

    REQUIRE(proc->setBusesLayout(layoutOf(juce::AudioChannelSet::mono())));
    editor->tick(kTick);
    CHECK_FALSE(link.isEnabled());
    CHECK(editor->advanced().monoCaptionShown());

    REQUIRE(proc->setBusesLayout(layoutOf(juce::AudioChannelSet::stereo())));
    editor->tick(kTick);
    CHECK(link.isEnabled());
    CHECK_FALSE(editor->advanced().monoCaptionShown());
}

TEST_CASE("the ref-level meter's tooltip is reachable and it reports its value") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    acfx::plugin::RefMeter& meter = editor->face().refMeter();
    // The tooltip window finds the component under the mouse: the meter itself, not the face.
    CHECK(editor->face().getComponentAt(meter.getBounds().getCentre()) == &meter);
    CHECK(meter.getTooltip().isNotEmpty());

    editor->tick(kTick);
    CHECK(accessibleValue(meter) == "ref level below " + acfx::plugin::panel::kMinus + "20 VU");
    // The test sine reads -15 dBFS on the AES17 scale (-18 dB true RMS); with Input at 0 dB and the
    // Reference at -15 dBFS the needle settles at 0.
    setPlain(*proc, "Reference", -15.0f);
    play(*proc, *editor);
    CHECK(meter.reading() == doctest::Approx(0.0).epsilon(0.02));
    CHECK(accessibleValue(meter) == "ref level 0 VU");
    // Input +2 dB: +2.
    setPlain(*proc, "Input", 2.0f);
    play(*proc, *editor);
    CHECK(accessibleValue(meter) == "ref level +2 VU");
    // Far over the scale's end.
    setPlain(*proc, "Input", 12.0f);
    play(*proc, *editor);
    CHECK(accessibleValue(meter) == "ref level above +3 VU");
}

TEST_CASE("the reference lamp reports lit or unlit to accessibility") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    juce::Component& lamp = editor->face().referenceLamp();
    CHECK(accessibleValue(lamp) == "unlit");
    editor->face().choosePreset(0);  // "Original encoder (hardware reference)"
    play(*proc, *editor, 8);
    REQUIRE(editor->lastReading().reference);
    CHECK(accessibleValue(lamp) == "lit");
    setPlain(*proc, "Band 1 correction gain", -3.0f);
    play(*proc, *editor, 8);
    REQUIRE_FALSE(editor->lastReading().reference);
    CHECK(accessibleValue(lamp) == "unlit");
}

TEST_CASE("a real drag and a wheel move on the linked Input move Output, gestures balanced") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    click(editor->face().linkToggle());
    REQUIRE(editor->face().gainLinkOn());
    auto& inputParam = parameterNamed(*proc, "Input");
    auto& outputParam = parameterNamed(*proc, "Output");
    juce::Slider& slider = boundNamed<acfx::plugin::PanelKnob>(*editor, "Input").slider();
    const juce::Point<float> centre = slider.getLocalBounds().getCentre().toFloat();
    HostListener host(*proc);

    // Up 25 px: a tenth of the 250 px travel, +4.8 dB over the 48 dB range.
    const juce::MouseEvent down = mouseEventAt(slider, centre, juce::ModifierKeys::leftButtonModifier);
    slider.mouseDown(down);
    slider.mouseDrag(down.withNewPosition(centre.translated(0.0f, -10.0f)));
    slider.mouseDrag(down.withNewPosition(centre.translated(0.0f, -25.0f)));
    CHECK(host.beginsOf(outputParam) == 1);
    CHECK(host.endsOf(outputParam) == 0);  // held open while the drag lasts
    slider.mouseUp(down.withNewPosition(centre.translated(0.0f, -25.0f)));
    CHECK(plainOf(*proc, "Input") == doctest::Approx(4.8f).epsilon(1.0e-3));
    CHECK(plainOf(*proc, "Output") == doctest::Approx(-4.8f).epsilon(1.0e-3));
    CHECK(host.beginsOf(inputParam) == 1);
    CHECK(host.endsOf(inputParam) == 1);
    CHECK(host.beginsOf(outputParam) == 1);
    CHECK(host.endsOf(outputParam) == 1);

    // A wheel move: one gesture each.
    juce::MouseWheelDetails wheel{};
    wheel.deltaY = 0.1f;
    const float inBefore = plainOf(*proc, "Input");
    slider.mouseWheelMove(mouseEventAt(slider, centre, juce::ModifierKeys()), wheel);
    const float moved = plainOf(*proc, "Input") - inBefore;
    CHECK(moved > 0.1f);
    CHECK(plainOf(*proc, "Output") == doctest::Approx(-4.8f - moved).epsilon(1.0e-3));
    CHECK(host.beginsOf(inputParam) == 2);
    CHECK(host.endsOf(inputParam) == 2);
    CHECK(host.beginsOf(outputParam) == 2);
    CHECK(host.endsOf(outputParam) == 2);
}

TEST_CASE("a drag after an Alt-click reset moves nothing without a gesture") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    click(editor->face().linkToggle());
    setPlain(*proc, "Input", 6.0f);
    auto& inputParam = parameterNamed(*proc, "Input");
    auto& outputParam = parameterNamed(*proc, "Output");
    juce::Slider& slider = boundNamed<acfx::plugin::PanelKnob>(*editor, "Input").slider();
    const juce::Point<float> centre = slider.getLocalBounds().getCentre().toFloat();
    HostListener host(*proc);

    const juce::ModifierKeys altClick(juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
    const juce::MouseEvent down = mouseEventAt(slider, centre, altClick);
    slider.mouseDown(down);  // JUCE's single-click reset: Input to its default, as one gesture
    CHECK(plainOf(*proc, "Input") == doctest::Approx(0.0f));
    CHECK(plainOf(*proc, "Output") == doctest::Approx(6.0f).epsilon(1.0e-3));  // the link followed
    slider.mouseDrag(down.withNewPosition(centre.translated(0.0f, -50.0f)));
    slider.mouseUp(down.withNewPosition(centre.translated(0.0f, -50.0f)));
    CHECK(plainOf(*proc, "Input") == doctest::Approx(0.0f));
    CHECK(plainOf(*proc, "Output") == doctest::Approx(6.0f).epsilon(1.0e-3));
    CHECK(host.beginsOf(inputParam) == host.endsOf(inputParam));
    CHECK(host.beginsOf(outputParam) == host.endsOf(outputParam));
}

TEST_CASE("a host change to the knob being held does not move the follower") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    click(editor->face().linkToggle());
    juce::Slider& slider = boundNamed<acfx::plugin::PanelKnob>(*editor, "Input").slider();
    const juce::Point<float> centre = slider.getLocalBounds().getCentre().toFloat();
    const juce::MouseEvent down = mouseEventAt(slider, centre, juce::ModifierKeys::leftButtonModifier);
    slider.mouseDown(down);  // the user holds Input, not yet moved
    setPlain(*proc, "Input", 5.0f);  // the host's automation of the same knob
    CHECK(plainOf(*proc, "Input") == doctest::Approx(5.0f));
    CHECK(plainOf(*proc, "Output") == doctest::Approx(0.0f));
    slider.mouseUp(down);
    CHECK(plainOf(*proc, "Output") == doctest::Approx(0.0f));
}

TEST_CASE("a value set through accessibility on the linked Input moves Output, gestures balanced") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    click(editor->face().linkToggle());
    juce::Slider& slider = boundNamed<acfx::plugin::PanelKnob>(*editor, "Input").slider();
    HostListener host(*proc);
    const std::unique_ptr<juce::AccessibilityHandler> h = slider.createAccessibilityHandler();
    REQUIRE(h != nullptr);
    CHECK(h->getRole() == juce::AccessibilityRole::slider);
    auto* value = h->getValueInterface();
    REQUIRE(value != nullptr);
    value->setValueAsString("+3");
    CHECK(value->getCurrentValueAsString() == "+3.0 dB");
    CHECK(plainOf(*proc, "Input") == doctest::Approx(3.0f).epsilon(1.0e-4));
    CHECK(plainOf(*proc, "Output") == doctest::Approx(-3.0f).epsilon(1.0e-4));
    auto& outputParam = parameterNamed(*proc, "Output");
    CHECK(host.beginsOf(outputParam) == 1);
    CHECK(host.endsOf(outputParam) == 1);
}

TEST_CASE("a preset chosen on the panel tells the host the program changed") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    HostListener host(*proc);
    editor->face().choosePreset(2);
    CHECK(proc->getCurrentProgram() == 2);
    CHECK(host.programChanges == 1);
}

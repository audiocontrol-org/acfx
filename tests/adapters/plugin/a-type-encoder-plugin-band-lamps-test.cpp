// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-band-lamps-test.cpp: the A-type panel's band lamps paint state and activity
// apart (band lamps plan docs/superpowers/plans/2026-12-19-a-type-encoder-band-lamps.md, Task 2;
// design docs/a-type-encoder/panel-visual-design.md §7):
//   - the ease-out curve e = 1 - (1 - a)^2;
//   - the lamp look: at rest an on band shows the baseline stops and no halo; clamped hard it shows
//     today's full lit look; NR in-out keeps today's fixed look; a press veils and dims the halo;
//   - a band's smoothing: NR out holds it at rest (300 ms release); a band switched off drops at once;
//   - snapshots of the panel with band compression at 0, 0.5 and 1, and with NR out.

#include "a-type-encoder-plugin-editor-test-support.h"

#include "a-type-encoder/band-lamp-look.h"
#include "a-type-encoder/lit-button.h"
#include "a-type-encoder/meter-display.h"
#include "a-type-encoder/panel-face.h"

#include <array>
#include <cmath>

using namespace plugin_test;
using acfx::plugin::easedActivity;
using acfx::plugin::LampKind;
using acfx::plugin::lampPaint;
using acfx::plugin::LitButton;
namespace panel = acfx::plugin::panel;

namespace {

void checkColour(juce::Colour got, juce::Colour want) {
    INFO("got " << got.toDisplayString(false) << ", want " << want.toDisplayString(false));
    CHECK(std::abs(static_cast<int>(got.getRed()) - static_cast<int>(want.getRed())) <= 1);
    CHECK(std::abs(static_cast<int>(got.getGreen()) - static_cast<int>(want.getGreen())) <= 1);
    CHECK(std::abs(static_cast<int>(got.getBlue()) - static_cast<int>(want.getBlue())) <= 1);
}

juce::File snapshotDirectory() {
#ifdef ACFX_PANEL_SNAPSHOT_DIR
    return juce::File(juce::String(ACFX_PANEL_SNAPSHOT_DIR));
#else
    return juce::File::getCurrentWorkingDirectory();
#endif
}

void writeSnapshot(juce::Component& c, const char* name) {
    const juce::Image image = c.createComponentSnapshot(c.getLocalBounds(), true, 2.0f);
    const juce::File file = snapshotDirectory().getChildFile(name);
    file.deleteFile();
    juce::FileOutputStream out(file);
    REQUIRE(out.openedOk());
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(image, out));
    MESSAGE("panel snapshot: " << file.getFullPathName());
}

// Feeds the panel `ticks` timer readings with every band compressing by `compression`.
void feedCompression(ATypeEncoderEditor& editor, float compression, int ticks) {
    std::array<acfx::a_type_encoder_effect::MeterFrame, 1> frames{};
    frames[0].samples = 64;
    frames[0].failedChannel = -1;
    frames[0].bandCompression = {compression, compression, compression, compression};
    for (int k = 0; k < ticks; ++k)
        editor.face().update(
            acfx::plugin::combineFrames(acfx::span<const acfx::a_type_encoder_effect::MeterFrame>(frames.data(), 1)), kTick, "",
            48000.0);
}

}  // namespace

TEST_CASE("band lamps: the ease-out curve") {
    CHECK(easedActivity(0.0f) == doctest::Approx(0.0f));
    CHECK(easedActivity(0.1f) == doctest::Approx(0.19f));
    CHECK(easedActivity(0.25f) == doctest::Approx(0.4375f));
    CHECK(easedActivity(0.5f) == doctest::Approx(0.75f));
    CHECK(easedActivity(1.0f) == doctest::Approx(1.0f));
}

TEST_CASE("band lamps: an on band at rest shows the baseline and no halo") {
    const auto look = lampPaint(panel::kLenses[1], LampKind::band, true, 0.0f, false);
    CHECK(look.lit);
    CHECK_FALSE(look.haloPainted);
    CHECK(look.haloOpacity == doctest::Approx(0.0f));
    checkColour(look.stops[0], juce::Colour{0xffd34528});
    checkColour(look.stops[1], juce::Colour{0xffab351f});
    checkColour(look.stops[2], juce::Colour{0xff73271a});
    CHECK(look.ringAlpha == doctest::Approx(0.07f));
    // The other bands' baselines (§7.2 table).
    const std::array<std::array<juce::uint32, 3>, 3> others{{{0xffd68f1d, 0xffae7114, 0xff734c11},
                                                             {0xff41ae52, 0xff2d883c, 0xff1f5929},
                                                             {0xff337ad1, 0xff255ea9, 0xff1a3f70}}};
    for (std::size_t b = 0; b < 3; ++b) {
        const auto o = lampPaint(panel::kLenses[b + 2], LampKind::band, true, 0.0f, false);
        for (std::size_t s = 0; s < 3; ++s) checkColour(o.stops[s], juce::Colour{others[b][s]});
    }
}

TEST_CASE("band lamps: a band clamped hard shows today's full lit look") {
    const auto& L = panel::kLenses[1];
    const auto look = lampPaint(L, LampKind::band, true, 1.0f, false);
    checkColour(look.stops[0], L.core);
    checkColour(look.stops[1], L.lens);
    checkColour(look.stops[2], L.edge);
    CHECK(look.haloPainted);
    CHECK(look.haloOpacity == doctest::Approx(0.9f));
    CHECK(look.haloRadius == doctest::Approx(22.0f));
    CHECK(look.ringAlpha == doctest::Approx(0.12f));
    // Mid travel, from the §7.4 table: a = 0.25 gives e = 0.4375.
    const auto mid = lampPaint(L, LampKind::band, true, 0.25f, false);
    CHECK(mid.haloOpacity == doctest::Approx(0.9f * 0.4375f));
    CHECK(mid.haloRadius == doctest::Approx(4.0f + 18.0f * 0.4375f));
}

TEST_CASE("band lamps: an off band shows no light whatever its activity") {
    const auto look = lampPaint(panel::kLenses[2], LampKind::band, false, 1.0f, false);
    CHECK_FALSE(look.lit);
    CHECK_FALSE(look.haloPainted);
    CHECK(look.ringAlpha == doctest::Approx(0.025f));
}

TEST_CASE("band lamps: NR in-out keeps today's fixed look") {
    const auto& L = panel::kLenses[panel::kNrLens];
    for (const float activity : {0.0f, 0.7f}) {
        const auto look = lampPaint(L, LampKind::nrInOut, true, activity, false);
        CHECK(look.lit);
        checkColour(look.stops[0], L.lens.interpolatedWith(L.core, 0.6f));
        checkColour(look.stops[1], L.lens);
        checkColour(look.stops[2], L.edge);
        CHECK(look.ringAlpha == doctest::Approx(0.12f));
        CHECK(look.haloPainted);
        CHECK(look.haloOpacity == doctest::Approx(0.38f));
        CHECK(look.haloRadius == doctest::Approx(7.6f));
    }
    CHECK_FALSE(lampPaint(L, LampKind::nrInOut, false, 0.0f, false).lit);
}

TEST_CASE("band lamps: a press veils the lens and dims the halo") {
    const auto& L = panel::kLenses[3];
    const auto look = lampPaint(L, LampKind::band, true, 1.0f, true);
    CHECK(look.veil);
    CHECK(look.haloOpacity == doctest::Approx(0.8f));
    const auto rest = lampPaint(L, LampKind::band, true, 0.0f, true);
    CHECK(rest.veil);
    CHECK_FALSE(rest.haloPainted);
    const auto faint = lampPaint(L, LampKind::band, true, 0.02f, true);  // e about 0.04: 0.036 - 0.1
    CHECK(faint.haloOpacity == doctest::Approx(0.0f));
    CHECK_FALSE(faint.haloPainted);
    CHECK(lampPaint(L, LampKind::band, false, 0.0f, true).veil);
    CHECK_FALSE(lampPaint(L, LampKind::band, true, 1.0f, false).veil);
    // NR in-out keeps today's press (operator ruling): halo down by 0.1, no veil, the look otherwise
    // its fixed one (the 1 px drop is the painter's, for every button).
    const auto& N = panel::kLenses[panel::kNrLens];
    const auto nr = lampPaint(N, LampKind::nrInOut, true, 0.0f, true);
    CHECK_FALSE(nr.veil);
    CHECK(nr.haloPainted);
    CHECK(nr.haloOpacity == doctest::Approx(0.28f));
    CHECK(nr.haloRadius == doctest::Approx(7.6f));
    CHECK(nr.ringAlpha == doctest::Approx(0.12f));
    checkColour(nr.stops[0], N.lens.interpolatedWith(N.core, 0.6f));
    CHECK_FALSE(lampPaint(N, LampKind::nrInOut, false, 0.0f, true).veil);
}

TEST_CASE("band lamps: NR out holds a band at rest and releases it over 300 ms") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    auto& band = boundNamed<LitButton>(*editor, "Band 1");
    setPlain(*proc, "Band 1", 1.0f);  // bands 1 and 2 default off
    REQUIRE(band.getToggleState());
    band.stepActivity(1.0f, 1.0, true);
    CHECK(band.activity() == doctest::Approx(0.0f));
    for (int k = 0; k < 100; ++k) band.stepActivity(1.0f, 0.01, false);
    const float start = band.activity();
    REQUIRE(start > 0.99f);
    for (int k = 0; k < 30; ++k) band.stepActivity(1.0f, 0.01, true);
    CHECK(band.activity() == doctest::Approx(start * std::exp(-1.0f)).epsilon(0.05));
}

TEST_CASE("band lamps: a band switched off shows no activity at once") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    auto& band = boundNamed<LitButton>(*editor, "Band 2");
    setPlain(*proc, "Band 2", 1.0f);
    REQUIRE(band.getToggleState());
    for (int k = 0; k < 100; ++k) band.stepActivity(1.0f, 0.01, false);
    REQUIRE(band.activity() > 0.99f);
    setPlain(*proc, "Band 2", 0.0f);
    REQUIRE_FALSE(band.getToggleState());
    CHECK(band.activity() == doctest::Approx(0.0f));
    band.stepActivity(1.0f, 0.01, false);
    CHECK(band.activity() == doctest::Approx(0.0f));
}

TEST_CASE("band lamps: the panel passes NR out to the bands") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    auto& band = boundNamed<LitButton>(*editor, "Band 3");
    feedCompression(*editor, 1.0f, 10);
    REQUIRE(band.activity() > 0.99f);
    setPlain(*proc, "Bypass", 1.0f);
    feedCompression(*editor, 1.0f, 30);  // a second of release
    CHECK(band.activity() < 0.05f);
}

TEST_CASE("band lamps snapshot") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    auto editor = openEditor(*proc);
    setPlain(*proc, "Input", 4.0f);
    setPlain(*proc, "Output", -4.0f);
    click(editor->face().linkToggle());  // the mockups show the link on
    // At rest: bands 1, 3 and 4 on, band 2 off (its default), so on-at-rest and off sit side by side.
    setPlain(*proc, "Band 1", 1.0f);
    feedCompression(*editor, 0.0f, 10);
    writeSnapshot(*editor, "a-type-encoder-panel-bands-rest-2x.png");
    setPlain(*proc, "Band 2", 1.0f);  // all four on from here, as in the mockup's rows
    feedCompression(*editor, 0.5f, 15);
    writeSnapshot(*editor, "a-type-encoder-panel-bands-mid-2x.png");
    feedCompression(*editor, 1.0f, 15);
    writeSnapshot(*editor, "a-type-encoder-panel-bands-full-2x.png");
    setPlain(*proc, "Bypass", 1.0f);
    feedCompression(*editor, 1.0f, 60);
    writeSnapshot(*editor, "a-type-encoder-panel-bands-nr-out-2x.png");
}

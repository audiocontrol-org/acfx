// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-state-test.cpp: the "acfx A-Type Encoder" plugin's session state, programs,
// reset and output (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 9; operator decisions and review M7, M9, 2026-12-18):
//   - state: a round trip restores every parameter and the program; a partial blob (names missing,
//     an unknown name) sets the named ones and defaults the rest; garbage, another root, a missing
//     or newer version are refused with nothing changed; restoring from another thread while
//     audio runs never lets the effect latch a mix of two states;
//   - programs: the effect's four presets (design §9), by their labels; each sets exactly the
//     effect's presetValues, through the host-parameter path (the host is told);
//   - reset(): the effect's reset (output afterwards equals a fresh instance's);
//   - the plugin sets no FTZ/DAZ for this effect: in a thread without them (as here) its output
//     equals the effect's own, bit for bit, even on subnormal input samples. A host that sets DAZ
//     itself changes only such inputs (below about -750 dBFS); the plugin leaves its bits alone.

#include "a-type-encoder-plugin-test-support.h"

#include "effects/a-type-encoder/a-type-encoder-presets.h"

#include <atomic>
#include <thread>

using namespace plugin_test;
namespace effect = acfx::a_type_encoder_effect;

namespace {

std::vector<float> hostValues(PluginProcessor& proc) {
    std::vector<float> v;
    for (auto* p : proc.getParameters()) v.push_back(p->getValue());
    return v;
}

bool sameConfiguration(const effect::Configuration& a, const effect::Configuration& b) {
    return a.bandsOn == b.bandsOn && a.inputGain == b.inputGain && a.outputGain == b.outputGain && a.amount == b.amount &&
           a.timing == b.timing && a.bandGains == b.bandGains && a.referenceDbfs == b.referenceDbfs && a.inputDb == b.inputDb &&
           a.linked == b.linked && a.bypass == b.bypass && a.referencePositions == b.referencePositions;
}

// A state differing from the defaults in every kind of parameter.
void setNonDefaults(PluginProcessor& proc, float output) {
    setPlain(proc, "Input", 3.5f);
    setPlain(proc, "Output", output);
    setPlain(proc, "Reference", -22.0f);
    setPlain(proc, "Band 1", 1.0f);
    setPlain(proc, "Band 4", 0.0f);
    setPlain(proc, "Amount", 70.0f);
    setPlain(proc, "Stereo link", 1.0f);
    setPlain(proc, "Band 2 correction gain", -4.0f);
    setPlain(proc, "Detector timing", 0.5f);
}

juce::MemoryBlock stateOf(const juce::XmlElement& xml) {
    juce::MemoryBlock m;
    juce::AudioProcessor::copyXmlToBinary(xml, m);
    return m;
}

}  // namespace

TEST_CASE("state: a round trip restores every parameter and the program") {
    auto a = makeProcessor(juce::AudioChannelSet::stereo());
    a->setCurrentProgram(2);
    setNonDefaults(*a, -7.0f);
    juce::MemoryBlock blob;
    a->getStateInformation(blob);
    auto b = makeProcessor(juce::AudioChannelSet::stereo());
    b->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    const std::vector<float> want = hostValues(*a), got = hostValues(*b);
    REQUIRE(got.size() == want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        INFO("parameter " << i);
        CHECK(std::abs(got[i] - want[i]) <= 1e-6f);  // stored in plain units, normalized again
    }
    CHECK(b->getCurrentProgram() == 2);
}

TEST_CASE("state: a partial blob sets what it names and defaults the rest, unknown names ignored") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    const std::vector<float> defaults = hostValues(*proc);
    setNonDefaults(*proc, -7.0f);
    juce::XmlElement xml("ACFX_PLUGIN_STATE");
    xml.setAttribute("version", 1);
    auto* out = xml.createNewChildElement("PARAMETER");
    out->setAttribute("id", "Output");
    out->setAttribute("value", -6.0);
    auto* unknown = xml.createNewChildElement("PARAMETER");
    unknown->setAttribute("id", "Not a parameter");
    unknown->setAttribute("value", 3.0);
    auto* bad = xml.createNewChildElement("PARAMETER");
    bad->setAttribute("id", "Amount");
    bad->setAttribute("value", "loud");
    const juce::MemoryBlock blob = stateOf(xml);
    proc->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    const std::vector<float> now = hostValues(*proc);
    for (std::size_t i = 0; i < now.size(); ++i) {
        INFO("parameter " << i);
        if (i == 1)
            CHECK(proc->getParameters()[1]->getText(now[i], 32).getDoubleValue() == doctest::Approx(-6.0).epsilon(1e-4));
        else
            CHECK(now[i] == defaults[i]);
    }
}

// Editor state (plugin panel plan docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md,
// Task 4; review ruling R5): named properties saved as a child <EDITOR_STATE .../> of the session,
// version still 1, read and written only through the processor (one mutex, any non-audio thread).
TEST_CASE("editor state round-trips with the session") {
    auto a = makeProcessor(juce::AudioChannelSet::stereo());
    a->setEditorProperty("gainLink", true);
    juce::MemoryBlock blob;
    a->getStateInformation(blob);
    const std::unique_ptr<juce::XmlElement> xml = juce::AudioProcessor::getXmlFromBinary(blob.getData(), static_cast<int>(blob.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("version") == 1);
    CHECK(xml->getChildByName("EDITOR_STATE") != nullptr);
    auto b = makeProcessor(juce::AudioChannelSet::stereo());
    CHECK(b->editorProperty("gainLink").isVoid());
    b->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    // XML attributes are untyped: a restored property is its text ("1"), read through var's
    // conversions (bool, int, double).
    const juce::var restored = b->editorProperty("gainLink");
    REQUIRE_FALSE(restored.isVoid());
    CHECK(static_cast<bool>(restored));
}

TEST_CASE("a session saved before editor state loads with empty editor state") {
    juce::XmlElement xml("ACFX_PLUGIN_STATE");
    xml.setAttribute("version", 1);
    xml.setAttribute("program", 2);
    auto* out = xml.createNewChildElement("PARAMETER");
    out->setAttribute("id", "Output");
    out->setAttribute("value", -6.0);
    const juce::MemoryBlock blob = stateOf(xml);
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    proc->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(proc->getCurrentProgram() == 2);
    CHECK(proc->editorProperty("gainLink").isVoid());
    // As a parameter the blob does not name takes its default, editor state it does not hold is
    // cleared: a processor that had some loads such a session with none.
    proc->setEditorProperty("gainLink", true);
    proc->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    auto* output = proc->getParameters()[1];
    CHECK(output->getText(output->getValue(), 32).getDoubleValue() == doctest::Approx(-6.0).epsilon(1e-4));
    CHECK(proc->editorProperty("gainLink").isVoid());
}

TEST_CASE("a refused blob leaves the editor state unchanged") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    proc->setEditorProperty("gainLink", true);
    juce::XmlElement other("SOMETHING_ELSE");
    other.setAttribute("version", 1);
    other.createNewChildElement("EDITOR_STATE");
    juce::XmlElement newer("ACFX_PLUGIN_STATE");
    newer.setAttribute("version", 2);
    newer.createNewChildElement("EDITOR_STATE");
    const char garbage[] = "not a plugin state";
    for (const juce::MemoryBlock& m : {stateOf(other), stateOf(newer), juce::MemoryBlock(garbage, sizeof garbage)})
        proc->setStateInformation(m.getData(), static_cast<int>(m.getSize()));
    proc->setStateInformation(nullptr, 0);
    const juce::var kept = proc->editorProperty("gainLink");
    REQUIRE(kept.isBool());  // still the value set here, not one read from a blob
    CHECK(static_cast<bool>(kept));
}

// A smoke test of the editor-state lock (no thread sanitizer is run): a restore on another thread,
// as a host may do, while this thread sets and reads the property, completes, every read sees a
// whole value, and the last writer wins.
TEST_CASE("editor state: a restore on another thread while the editor sets and reads it") {
    auto source = makeProcessor(juce::AudioChannelSet::stereo());
    source->setEditorProperty("gainLink", true);
    juce::MemoryBlock blob;
    source->getStateInformation(blob);
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    std::thread restorer([&] {
        for (int k = 0; k < 300; ++k) proc->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    });
    // Every read is a whole value: the bool set here, or the restored text "1".
    int torn = 0;
    for (int k = 0; k < 300; ++k) {
        proc->setEditorProperty("gainLink", (k % 2) != 0);
        const juce::var v = proc->editorProperty("gainLink");
        if (!v.isBool() && v.toString() != "1") ++torn;
    }
    restorer.join();
    CHECK(torn == 0);
    proc->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(static_cast<bool>(proc->editorProperty("gainLink")));
    proc->setEditorProperty("gainLink", false);
    const juce::var last = proc->editorProperty("gainLink");
    REQUIRE(last.isBool());
    CHECK_FALSE(static_cast<bool>(last));
}

TEST_CASE("state: garbage, another root, a missing or newer version are refused, nothing changed") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    setNonDefaults(*proc, -7.0f);
    proc->setCurrentProgram(3);
    setNonDefaults(*proc, -7.0f);
    const std::vector<float> before = hostValues(*proc);
    const int program = proc->getCurrentProgram();

    std::vector<juce::MemoryBlock> blobs;
    juce::Random random(1234);
    for (int k = 0; k < 20; ++k) {
        juce::MemoryBlock m(static_cast<std::size_t>(1 + random.nextInt(400)));
        random.fillBitsRandomly(m.getData(), m.getSize());
        blobs.push_back(m);
    }
    juce::XmlElement other("SOMETHING_ELSE");
    other.setAttribute("version", 1);
    blobs.push_back(stateOf(other));
    juce::XmlElement noVersion("ACFX_PLUGIN_STATE");
    blobs.push_back(stateOf(noVersion));
    juce::XmlElement newer("ACFX_PLUGIN_STATE");
    newer.setAttribute("version", 2);
    blobs.push_back(stateOf(newer));
    juce::XmlElement older("ACFX_PLUGIN_STATE");
    older.setAttribute("version", 0);
    blobs.push_back(stateOf(older));

    for (const auto& m : blobs) proc->setStateInformation(m.getData(), static_cast<int>(m.getSize()));
    proc->setStateInformation(nullptr, 0);
    CHECK(hostValues(*proc) == before);
    CHECK(proc->getCurrentProgram() == program);
}

TEST_CASE("state: restored from another thread while audio runs, the effect never latches a mix") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo(), 48000.0, 64);
    auto source = makeProcessor(juce::AudioChannelSet::stereo());
    juce::MemoryBlock stateA, stateB;
    setNonDefaults(*source, -7.0f);
    source->getStateInformation(stateA);
    source->setCurrentProgram(0);
    source->getStateInformation(stateB);
    proc->setStateInformation(stateA.getData(), static_cast<int>(stateA.getSize()));
    runSine(*proc, 2, 1, 64);
    const effect::Configuration configA = proc->effect().configuration();
    proc->setStateInformation(stateB.getData(), static_cast<int>(stateB.getSize()));
    runSine(*proc, 2, 1, 64);
    const effect::Configuration configB = proc->effect().configuration();
    REQUIRE_FALSE(sameConfiguration(configA, configB));

    std::atomic<bool> stop{false};
    std::thread restorer([&] {
        while (!stop.load()) {
            proc->setStateInformation(stateA.getData(), static_cast<int>(stateA.getSize()));
            proc->setStateInformation(stateB.getData(), static_cast<int>(stateB.getSize()));
        }
    });
    int mixed = 0;
    juce::AudioBuffer<float> buffer(2, 64);
    juce::MidiBuffer midi;
    for (int k = 0; k < 3000; ++k) {
        fillSine(buffer, 48000.0, k * 64);
        proc->processBlock(buffer, midi);
        const effect::Configuration& c = proc->effect().configuration();
        if (!sameConfiguration(c, configA) && !sameConfiguration(c, configB)) ++mixed;
    }
    stop.store(true);
    restorer.join();
    CHECK(mixed == 0);
}

TEST_CASE("programs: the effect's four presets, each setting exactly its presetValues via the host path") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    REQUIRE(proc->getNumPrograms() == 4);
    CHECK(proc->getCurrentProgram() == 1);  // the default preset, Studio trick
    struct Counter final : juce::AudioProcessorListener {
        int changes = 0;
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override { ++changes; }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {}
    } counter;
    proc->addListener(&counter);
    for (int i = 0; i < 4; ++i) {
        INFO("program " << i);
        const auto& preset = effect::kPresets[static_cast<std::size_t>(i)];
        CHECK(proc->getProgramName(i) == juce::String::fromUTF8(preset.label.data(), static_cast<int>(preset.label.size())));
        setNonDefaults(*proc, -7.0f);
        runSine(*proc, 2, 1);
        counter.changes = 0;
        proc->setCurrentProgram(i);
        CHECK(counter.changes == 14);  // the host is told of every parameter but Bypass
        CHECK(proc->getCurrentProgram() == i);
        runSine(*proc, 2, 1);
        const effect::Configuration want = effect::configurationFrom(effect::presetValues(preset));
        CHECK(sameConfiguration(proc->effect().configuration(), want));
    }
    proc->removeListener(&counter);
}

TEST_CASE("reset(): the effect's reset, so the output afterwards is a fresh instance's") {
    auto used = makePrepared(juce::AudioChannelSet::stereo());
    auto fresh = makePrepared(juce::AudioChannelSet::stereo());
    juce::AudioBuffer<float> loud(2, 512);
    juce::MidiBuffer midi;
    for (int k = 0; k < 40; ++k) {
        fillSine(loud, 48000.0, k * 512);
        loud.applyGain(8.0f);
        used->processBlock(loud, midi);
    }
    used->reset();
    for (int k = 0; k < 10; ++k) {
        juce::AudioBuffer<float> a(2, 512), b(2, 512);
        fillSine(a, 48000.0, k * 512);
        fillSine(b, 48000.0, k * 512);
        used->processBlock(a, midi);
        fresh->processBlock(b, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i) REQUIRE(a.getSample(ch, i) == b.getSample(ch, i));
    }
}

TEST_CASE("the plugin sets no FTZ/DAZ: without them in the thread, its output is the effect's own, even on subnormal input") {
    const int n = 512 * 94;  // about 1 s
    Channels input(2, std::vector<float>(static_cast<std::size_t>(n)));
    const double amp = std::pow(10.0, -18.0 / 20.0) * std::sqrt(2.0);
    for (int i = 0; i < n; ++i) {
        // Subnormal floats from rest first (their output is subnormal too: FTZ/DAZ would zero
        // both), then the sine.
        const float s = i < n / 2 ? ((i % 2) != 0 ? 1.0e-39f : -3.0e-40f)
                                  : static_cast<float>(amp * std::sin(2.0 * M_PI * 850.0 * i / 48000.0));
        input[0][static_cast<std::size_t>(i)] = s;
        input[1][static_cast<std::size_t>(i)] = 0.5f * s;
    }
    const Channels want = effectReference(input, 48000.0, 512);
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    juce::MidiBuffer midi;
    int differing = 0;
    for (int start = 0; start < n; start += 512) {
        juce::AudioBuffer<float> b(2, 512);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i) b.setSample(ch, i, input[static_cast<std::size_t>(ch)][static_cast<std::size_t>(start + i)]);
        proc->processBlock(b, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                if (b.getSample(ch, i) != want[static_cast<std::size_t>(ch)][static_cast<std::size_t>(start + i)]) ++differing;
    }
    CHECK(differing == 0);
}

TEST_CASE("programs leave Bypass alone: with bypass on, each program sets the other 14 and bypass stays on") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo());
    proc->getBypassParameter()->setValueNotifyingHost(1.0f);
    for (int i = 0; i < 4; ++i) {
        INFO("program " << i);
        const auto& preset = effect::kPresets[static_cast<std::size_t>(i)];
        setNonDefaults(*proc, -7.0f);
        runSine(*proc, 2, 1);
        proc->setCurrentProgram(i);
        CHECK(proc->getBypassParameter()->getValue() == 1.0f);
        runSine(*proc, 2, 1);
        effect::PlainValues want = effect::presetValues(preset);
        want[acfx::kATypeBypass] = 1.0f;
        CHECK(sameConfiguration(proc->effect().configuration(), effect::configurationFrom(want)));
        CHECK(proc->effect().configuration().bypass);
    }
}

TEST_CASE("two writers (a restore and program changes) never overlap: the effect latches only whole sets") {
    auto proc = makePrepared(juce::AudioChannelSet::stereo(), 48000.0, 64);
    auto source = makeProcessor(juce::AudioChannelSet::stereo());
    juce::MemoryBlock stateA;
    setNonDefaults(*source, -7.0f);
    source->getStateInformation(stateA);
    std::vector<effect::Configuration> valid;
    proc->setStateInformation(stateA.getData(), static_cast<int>(stateA.getSize()));
    runSine(*proc, 2, 1, 64);
    valid.push_back(proc->effect().configuration());
    for (int i = 0; i < 4; ++i) {
        proc->setCurrentProgram(i);
        runSine(*proc, 2, 1, 64);
        valid.push_back(proc->effect().configuration());
    }
    std::atomic<bool> stop{false};
    std::thread restorer([&] {
        while (!stop.load()) proc->setStateInformation(stateA.getData(), static_cast<int>(stateA.getSize()));
    });
    std::thread programs([&] {
        for (int i = 0; !stop.load(); i = (i + 1) % 4) proc->setCurrentProgram(i);
    });
    int mixed = 0;
    juce::AudioBuffer<float> buffer(2, 64);
    juce::MidiBuffer midi;
    for (int k = 0; k < 3000; ++k) {
        fillSine(buffer, 48000.0, k * 64);
        proc->processBlock(buffer, midi);
        bool ok = false;
        for (const auto& v : valid) ok = ok || sameConfiguration(proc->effect().configuration(), v);
        if (!ok) ++mixed;
    }
    stop.store(true);
    restorer.join();
    programs.join();
    CHECK(mixed == 0);
}

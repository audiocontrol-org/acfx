// SPDX-License-Identifier: GPL-3.0-or-later
// a-type-encoder-plugin-test.cpp: the "acfx A-Type Encoder" plugin's processor (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 9; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4.1, §5, §8), linked from
// the plugin's own shared-code target, as the VST3 and CLAP wrappers link it:
//   - the parameter list the host sees matches the design §4.1 table, row for row: names, kinds,
//     ranges (the displayed plain value at normalized 0 and 1), units and defaults; the expected
//     values below are written from the design table, not read from the effect's descriptors;
//   - mono and stereo layouts (the same in and out) are accepted, anything else refused;
//   - the effect inside the plugin reads the pinned ceilings of its build (design §5): on a
//     measurable host outside Debug, the x86_64 rows (the desktop preset sets no -march);
//   - a sample rate the effect refuses (prepare throws) does not escape prepareToPlay: the plugin
//     keeps the effect's message and its output is silent until a supported rate is prepared;
//   - audio through the plugin is finite and not silent;
//   - the parameter IDs are pinned (a host stores automation by them), the host's bypass is the
//     effect's own Bypass, Detector timing reads in ×, typed text is read in each parameter's
//     units, and the VST3 sub-category is Fx|Dynamics (Task 9 review I3, M5, M11).
// The identity checked is the one the effect inside the plugin reports (status().build), compiled
// into the plugin's shared code; this test's own translation units are compiled without it.

#include "a-type-encoder-plugin-test-support.h"

#include "primitives/a-type-encoder/a-type-encoder-ceilings.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace plugin_test;

namespace {

namespace effect = acfx::a_type_encoder_effect;

struct ContinuousRow {
    const char* name;
    double min, max, defaultValue;
    const char* label;
};
struct SwitchRow {
    const char* name;
    std::vector<std::string> choices;
    int defaultIndex;
};
// A row of the design §4.1 table, in the order the plugin exposes it.
struct Row {
    bool continuous;
    ContinuousRow c;
    SwitchRow s;
};

Row cont(const char* name, double min, double max, double def, const char* label) {
    return Row{true, ContinuousRow{name, min, max, def, label}, SwitchRow{}};
}
Row sw(const char* name, std::vector<std::string> choices, int def) {
    return Row{false, ContinuousRow{}, SwitchRow{name, std::move(choices), def}};
}

std::vector<Row> designTable() {
    const std::vector<std::string> offOn{"off", "on"};
    return {
        cont("Input", -24.0, 24.0, 0.0, " dB"),
        cont("Output", -24.0, 24.0, 0.0, " dB"),
        cont("Reference", -30.0, -10.0, -18.0, " dB"),
        sw("Band 1", offOn, 0),  // the studio trick: off, off, on, on
        sw("Band 2", offOn, 0),
        sw("Band 3", offOn, 1),
        sw("Band 4", offOn, 1),
        cont("Amount", 0.0, 100.0, 100.0, " %"),
        sw("Stereo link", {"independent", "linked"}, 0),
        sw("Bypass", offOn, 0),
        cont("Band 1 correction gain", -12.0, 6.0, 0.0, " dB"),
        cont("Band 2 correction gain", -12.0, 6.0, 0.0, " dB"),
        cont("Band 3 correction gain", -12.0, 6.0, 0.0, " dB"),
        cont("Band 4 correction gain", -12.0, 6.0, 0.0, " dB"),
        cont("Detector timing", 0.25, 4.0, 1.0, " \xc3\x97"),  // ×
        sw("Level match", offOn, 1),  // level match plan 2026-12-19: appended, default on
    };
}

// The plain value the host displays for a normalized value (two decimals).
double displayed(juce::AudioProcessorParameter& p, float normalized) {
    return p.getText(normalized, 32).getDoubleValue();
}

}  // namespace

TEST_CASE("plugin parameters match the design §4.1 table: names, ranges, units, defaults") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    const auto& params = proc->getParameters();
    const std::vector<Row> table = designTable();
    REQUIRE(params.size() == static_cast<int>(table.size()));
    for (std::size_t i = 0; i < table.size(); ++i) {
        juce::AudioProcessorParameter& p = *params[static_cast<int>(i)];
        const Row& row = table[i];
        if (row.continuous) {
            INFO("row " << i << ": " << row.c.name);
            CHECK(p.getName(64) == juce::String(row.c.name));
            auto* f = dynamic_cast<juce::AudioParameterFloat*>(&p);
            REQUIRE(f != nullptr);
            CHECK(p.getLabel() == juce::String::fromUTF8(row.c.label));
            CHECK(std::abs(displayed(p, 0.0f) - row.c.min) <= 0.005);
            CHECK(std::abs(displayed(p, 1.0f) - row.c.max) <= 0.005);
            CHECK(std::abs(displayed(p, p.getDefaultValue()) - row.c.defaultValue) <= 0.005);
        } else {
            INFO("row " << i << ": " << row.s.name);
            CHECK(p.getName(64) == juce::String(row.s.name));
            auto* c = dynamic_cast<juce::AudioParameterChoice*>(&p);
            REQUIRE(c != nullptr);
            REQUIRE(c->choices.size() == static_cast<int>(row.s.choices.size()));
            for (std::size_t k = 0; k < row.s.choices.size(); ++k)
                CHECK(c->choices[static_cast<int>(k)] == juce::String(row.s.choices[k]));
            CHECK(p.getText(p.getDefaultValue(), 32) == juce::String(row.s.choices[static_cast<std::size_t>(row.s.defaultIndex)]));
        }
    }
}

TEST_CASE("detector timing is log-skewed: the normalized midpoint is 1x") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    juce::AudioProcessorParameter& timing = *proc->getParameters()[14];
    CHECK(std::abs(displayed(timing, 0.5f) - 1.0) <= 0.005);
    CHECK(std::abs(timing.getDefaultValue() - 0.5f) <= 1e-6f);
}

TEST_CASE("plugin layouts: mono and stereo, the same in and out, nothing else") {
    auto owned = makeProcessor(juce::AudioChannelSet::stereo());
    PluginProcessor& proc = *owned;
    auto layout = [](const juce::AudioChannelSet& in, const juce::AudioChannelSet& out) {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add(in);
        l.outputBuses.add(out);
        return l;
    };
    using S = juce::AudioChannelSet;
    CHECK(proc.checkBusesLayoutSupported(layout(S::mono(), S::mono())));
    CHECK(proc.checkBusesLayoutSupported(layout(S::stereo(), S::stereo())));
    CHECK_FALSE(proc.checkBusesLayoutSupported(layout(S::mono(), S::stereo())));
    CHECK_FALSE(proc.checkBusesLayoutSupported(layout(S::quadraphonic(), S::quadraphonic())));
    CHECK_FALSE(proc.checkBusesLayoutSupported(layout(S::create5point1(), S::create5point1())));
}

TEST_CASE("the plugin's effect reads the pinned ceilings of its build (design §5)") {
    for (const auto& set : {juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()}) {
        auto proc = makeProcessor(set);
        proc->prepareToPlay(48000.0, 512);
        CHECK(proc->prepareError().empty());
        const effect::EffectStatus& s = proc->effect().status();
        const int channels = set.size();
        INFO("channels " << channels << ", vector path " << s.vectorPath);
        // The identity is the effect's own (compiled into the shared code); its ceiling must be
        // that identity's pinned row.
        const double pinned = acfx::a_type_encoder::realtimeCeilingDbv(s.build, 48000.0, s.vectorPath, channels, false);
        if (std::isnan(pinned)) {
            CHECK(std::isnan(s.ceilingDbv));
        } else {
            CHECK(s.ceilingDbv == pinned);
        }
#if ACFX_PLUGIN_EXPECT_IDENTITY
        // On a measurable host outside Debug, the shared code is a measured build.
        REQUIRE(s.build != nullptr);
        MESSAGE("the plugin's effect identifies as " << std::string(s.build));
        CHECK((std::strcmp(s.build, "x86_64") == 0 || std::strcmp(s.build, "x86_64_v3") == 0));
        CHECK(!std::isnan(s.ceilingDbv));
        CHECK(s.realtime != effect::RealtimeWarning::unmeasured);
#else
        CHECK(s.build == nullptr);
        CHECK(s.realtime == effect::RealtimeWarning::unmeasured);
#endif
    }
}

TEST_CASE("an unsupported sample rate is reported, not thrown, and the output is silent") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    CHECK_NOTHROW(proc->prepareToPlay(32000.0, 512));
    CHECK(proc->prepareError().find("32000") != std::string::npos);
    juce::AudioBuffer<float> buffer(2, 512);
    fillSine(buffer, 32000.0, 0);
    juce::MidiBuffer midi;
    proc->processBlock(buffer, midi);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i) CHECK(buffer.getSample(ch, i) == 0.0f);

    // A supported rate prepared afterwards clears the error and the effect runs.
    proc->prepareToPlay(48000.0, 512);
    CHECK(proc->prepareError().empty());
    fillSine(buffer, 48000.0, 0);
    proc->processBlock(buffer, midi);
    CHECK(buffer.getMagnitude(0, 512) > 0.0f);
}

TEST_CASE("audio through the plugin is finite and not silent, mono and stereo") {
    for (const auto& set : {juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo()}) {
        auto proc = makeProcessor(set);
        proc->prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> buffer(set.size(), 512);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        for (int block = 0; block < 94; ++block) {  // about 1 s
            fillSine(buffer, 48000.0, block * 512);
            proc->processBlock(buffer, midi);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                for (int i = 0; i < 512; ++i) REQUIRE(std::isfinite(buffer.getSample(ch, i)));
            peak = std::max(peak, buffer.getMagnitude(0, 512));
        }
        CHECK(peak > 0.01f);
        CHECK_FALSE(proc->effect().status().failed);
    }
}

TEST_CASE("plugin parameter IDs are pinned (version 1, the table's names)") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    const std::vector<std::string> ids{"Input", "Output", "Reference", "Band 1", "Band 2", "Band 3", "Band 4", "Amount",
                                       "Stereo link", "Bypass", "Band 1 correction gain", "Band 2 correction gain",
                                       "Band 3 correction gain", "Band 4 correction gain", "Detector timing",
                                       "Level match"};
    const auto& params = proc->getParameters();
    REQUIRE(params.size() == static_cast<int>(ids.size()));
    for (std::size_t i = 0; i < ids.size(); ++i) {
        auto* p = dynamic_cast<juce::AudioProcessorParameterWithID*>(params[static_cast<int>(i)]);
        REQUIRE(p != nullptr);
        CHECK(p->paramID == juce::String(ids[i]));
        CHECK(p->getVersionHint() == 1);
    }
}

TEST_CASE("the host's bypass is the effect's own Bypass parameter") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    juce::AudioProcessorParameter* bypass = proc->getBypassParameter();
    REQUIRE(bypass != nullptr);
    CHECK(bypass == proc->getParameters()[9]);
    CHECK(bypass->getName(64) == juce::String("Bypass"));
}

TEST_CASE("units, typed text and the VST3 sub-category") {
    auto proc = makeProcessor(juce::AudioChannelSet::stereo());
    auto& timing = parameterNamed(*proc, "Detector timing");
    CHECK(timing.getLabel() == juce::String::fromUTF8(" \xc3\x97"));
    // Typed text is read in the parameter's own units (log skew for the timing).
    CHECK(std::abs(displayed(timing, timing.getValueForText("2")) - 2.0) <= 0.005);
    auto& output = parameterNamed(*proc, "Output");
    CHECK(std::abs(displayed(output, output.getValueForText("-6")) + 6.0) <= 0.005);
    auto& reference = parameterNamed(*proc, "Reference");
    CHECK(std::abs(displayed(reference, reference.getValueForText("-20")) + 20.0) <= 0.005);
    CHECK(juce::String(JucePlugin_Vst3Category) == juce::String("Fx|Dynamics"));
}

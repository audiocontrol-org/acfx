// SPDX-License-Identifier: GPL-3.0-or-later
// plugin-typed-text-test.cpp: typed parameter text, for every acfx plugin (built once per plugin:
// tests/adapters/plugin/a-type-encoder-plugin-tests.cmake; core effect plan Task 9 re-review
// minor 5). For each continuous parameter, through the processor a host gets from
// createPluginFilter():
//   - a number, with or without the parameter's own unit, is read in that unit: the text the
//     parameter displays (with its label) reads back to the value it shows;
//   - a unit prefix is read: "1 kHz" is 1000 Hz, "250 ms" is 0.25 s;
//   - text that is not a number in the parameter's unit ("abc", "", "12abc", "3 dB" for a
//     frequency) is rejected: the parameter keeps its value.

#include <juce_audio_processors/juce_audio_processors.h>

#include <doctest/doctest.h>

#include <memory>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace {

double shown(juce::AudioProcessorParameter& p, float normalized) { return p.getText(normalized, 32).getDoubleValue(); }

}  // namespace

TEST_CASE("typed text: numbers in the parameter's units are read, anything else is rejected") {
    std::unique_ptr<juce::AudioProcessor> proc(createPluginFilter());
    int continuous = 0;
    for (auto* p : proc->getParameters()) {
        if (dynamic_cast<juce::AudioParameterFloat*>(p) == nullptr) continue;
        ++continuous;
        INFO("parameter " << p->getName(64).toStdString() << ", label '" << p->getLabel().toStdString() << "'");
        p->setValueNotifyingHost(0.3f);
        const float current = p->getValue();
        for (const char* bad : {"abc", "", "  ", "12abc", "1.2.3", "--4", "3 parsecs"})
            CHECK(p->getValueForText(bad) == current);
        const juce::String label = p->getLabel().trim();
        for (const float norm : {0.0f, 0.6f, 1.0f}) {
            const juce::String text = p->getText(norm, 32);
            CHECK(shown(*p, p->getValueForText(text)) == doctest::Approx(shown(*p, norm)).epsilon(1e-6));
            if (label.isNotEmpty()) {
                CHECK(shown(*p, p->getValueForText(text + " " + label)) == doctest::Approx(shown(*p, norm)).epsilon(1e-6));
                CHECK(shown(*p, p->getValueForText(text + label)) == doctest::Approx(shown(*p, norm)).epsilon(1e-6));
            }
        }
        if (label == "Hz") {
            CHECK(p->getValueForText("3 dB") == current);
            const float at1k = p->getValueForText("1000");
            CHECK(p->getValueForText("1 kHz") == at1k);
            CHECK(p->getValueForText("1kHz") == at1k);
        }
        if (label == "s") {
            CHECK(p->getValueForText("250 ms") == p->getValueForText("0.25"));
            CHECK(p->getValueForText("3 Hz") == current);
        }
        if (label == "dB") CHECK(p->getValueForText("3 Hz") == current);
    }
    CHECK(continuous > 0);
}

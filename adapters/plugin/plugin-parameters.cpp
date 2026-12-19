#include "plugin-parameters.h"

#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace acfx::plugin {

namespace {

juce::String unitSuffix(ParamUnit unit) {
    switch (unit) {
    case ParamUnit::hz:
        return " Hz";
    case ParamUnit::decibels:
        return " dB";
    case ParamUnit::percent:
        return " %";
    case ParamUnit::seconds:
        return " s";
    case ParamUnit::ratio:
        // A multiplier (the A-type encoder's detector timing, 0.25x to 4x).
        return juce::String::fromUTF8(" \xc3\x97");
    case ParamUnit::none:
        return {};
    }
    return {};
}

// Typed text in a parameter's units: a plain number, optionally followed by the unit or a
// prefixed form of it (kHz for Hz, ms for seconds, x for ×). Anything else is not a value.
std::optional<float> parsePlain(ParamUnit unit, const juce::String& typed) {
    const juce::String text = typed.trim();
    // The number: an optional sign, digits with at most one point, an optional exponent.
    int i = 0;
    const int n = text.length();
    if (i < n && (text[i] == '-' || text[i] == '+')) ++i;
    int digits = 0, points = 0;
    while (i < n && (juce::CharacterFunctions::isDigit(text[i]) || text[i] == '.')) {
        if (text[i] == '.') ++points; else ++digits;
        ++i;
    }
    if (digits == 0 || points > 1) return std::nullopt;
    if (i < n && (text[i] == 'e' || text[i] == 'E')) {
        int j = i + 1;
        if (j < n && (text[j] == '-' || text[j] == '+')) ++j;
        int expDigits = 0;
        while (j < n && juce::CharacterFunctions::isDigit(text[j])) { ++j; ++expDigits; }
        if (expDigits > 0) i = j;
    }
    const double number = text.substring(0, i).getDoubleValue();
    const juce::String suffix = text.substring(i).trim();
    double scale = 1.0;
    bool known = suffix.isEmpty();
    switch (unit) {
    case ParamUnit::hz:
        if (suffix.equalsIgnoreCase("Hz")) known = true;
        if (suffix.equalsIgnoreCase("kHz")) { known = true; scale = 1000.0; }
        break;
    case ParamUnit::decibels:
        known = known || suffix.equalsIgnoreCase("dB");
        break;
    case ParamUnit::percent:
        known = known || suffix == "%";
        break;
    case ParamUnit::seconds:
        if (suffix == "s") known = true;
        if (suffix == "ms") { known = true; scale = 0.001; }
        break;
    case ParamUnit::ratio:
        known = known || suffix == juce::String::fromUTF8("\xc3\x97") || suffix.equalsIgnoreCase("x");
        break;
    case ParamUnit::none:
        break;
    }
    if (!known || !std::isfinite(number)) return std::nullopt;
    return static_cast<float>(number * scale);
}

} // namespace

void PluginParameters::build(juce::AudioProcessor& processor,
                             span<const ParameterDescriptor> descriptors) {
    if (descriptors.size() > kMaxParameters)
        throw std::length_error("plugin parameters: " + std::to_string(descriptors.size()) +
                                " parameters, more than the " + std::to_string(kMaxParameters) +
                                " a plugin supports");
    entries_.clear();
    entries_.reserve(descriptors.size());
    pushedValid_ = false;

    for (const ParameterDescriptor& d : descriptors) {
        Entry entry;
        entry.descriptor = d;
        const juce::String name(std::string(d.name));
        const juce::ParameterID paramId(name, 1);

        if (d.kind == ParamKind::discrete) {
            juce::StringArray choices;
            for (std::size_t i = 0; i < static_cast<std::size_t>(d.discreteCount); ++i)
                choices.add(juce::String(std::string(d.choices[i])));
            const int defaultIndex = static_cast<int>(d.defaultValue);
            auto param = std::make_unique<juce::AudioParameterChoice>(paramId, name, choices,
                                                                      defaultIndex);
            entry.choiceParam = param.get();
            entry.parameter = param.get();
            processor.addParameter(param.release());
        } else {
            // Normalized 0..1 automation; the descriptor owns the skew, so the
            // displayed plain value uses denormalize() — matching the workbench —
            // and typed text is read in the same plain units.
            const ParameterDescriptor desc = d;
            const float defaultNorm = normalize(d, d.defaultValue);
            // Text that is not a value keeps the parameter where it is (JUCE's text entry has no
            // way to refuse: the reader returns the current value).
            auto self = std::make_shared<juce::AudioParameterFloat*>(nullptr);
            auto attributes =
                juce::AudioParameterFloatAttributes()
                    .withLabel(unitSuffix(d.unit))
                    .withStringFromValueFunction([desc](float norm, int) {
                        const float plain = denormalize(desc, norm);
                        return juce::String(plain, 2);
                    })
                    .withValueFromStringFunction([desc, self, defaultNorm](const juce::String& text) {
                        const std::optional<float> plain = parsePlain(desc.unit, text);
                        if (plain) return normalize(desc, *plain);
                        return *self != nullptr ? (*self)->get() : defaultNorm;
                    });
            auto param = std::make_unique<juce::AudioParameterFloat>(
                paramId, name, juce::NormalisableRange<float>(0.0f, 1.0f), defaultNorm,
                attributes);
            *self = param.get();
            entry.floatParam = param.get();
            entry.parameter = param.get();
            processor.addParameter(param.release());
        }

        entries_.push_back(entry);
    }
}

std::size_t PluginParameters::indexOf(ParamId id) const noexcept {
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].descriptor.id.value == id.value) return i;
    return entries_.size();
}

float PluginParameters::plainValue(std::size_t i) const noexcept {
    const Entry& e = entries_[i];
    if (e.choiceParam != nullptr) return static_cast<float>(e.choiceParam->getIndex());
    return denormalize(e.descriptor, e.floatParam->get());
}

void PluginParameters::setPlainValue(std::size_t i, float plain) {
    const Entry& e = entries_[i];
    if (!std::isfinite(plain)) plain = e.descriptor.defaultValue;
    float hostNormalized = 0.0f;
    if (e.choiceParam != nullptr) {
        const int last = e.choiceParam->choices.size() - 1;
        const int index = juce::jlimit(0, last, static_cast<int>(std::lround(plain)));
        hostNormalized = e.choiceParam->convertTo0to1(static_cast<float>(index));
    } else {
        hostNormalized = normalize(e.descriptor, plain);
    }
    e.parameter->setValueNotifyingHost(hostNormalized);
}

} // namespace acfx::plugin

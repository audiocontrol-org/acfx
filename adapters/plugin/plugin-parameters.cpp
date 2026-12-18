#include "plugin-parameters.h"

#include <cmath>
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
            auto attributes =
                juce::AudioParameterFloatAttributes()
                    .withLabel(unitSuffix(d.unit))
                    .withStringFromValueFunction([desc](float norm, int) {
                        const float plain = denormalize(desc, norm);
                        return juce::String(plain, 2);
                    })
                    .withValueFromStringFunction([desc](const juce::String& text) {
                        const float plain = text.getFloatValue();
                        return normalize(desc, std::isfinite(plain) ? plain : desc.defaultValue);
                    });
            auto param = std::make_unique<juce::AudioParameterFloat>(
                paramId, name, juce::NormalisableRange<float>(0.0f, 1.0f), defaultNorm,
                attributes);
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

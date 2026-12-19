// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// panel-parameters.h: the A-type panel's view of the processor's host parameters, row for row
// with the effect's descriptor table (kATypeEncoderParams: PluginParameters builds one JUCE
// parameter per row, in order, its ID the row's name). The plain values read the way
// PluginParameters::plainValue does (a choice's index; a float denormalised through its
// descriptor), for matchesPreset and the gain link.

#include "effects/a-type-encoder/a-type-encoder-configuration.h"
#include "effects/a-type-encoder/a-type-encoder-parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <stdexcept>
#include <string>

namespace acfx::plugin {

class PanelParameters {
public:
    // Throws std::runtime_error when the processor's parameters are not the effect's table (a
    // panel opened on another effect's processor is a build fault).
    explicit PanelParameters(juce::AudioProcessor& processor) {
        const auto& all = processor.getParameters();
        if (static_cast<std::size_t>(all.size()) != kATypeParamCount)
            throw std::runtime_error("A-type panel: the processor has " + std::to_string(all.size()) +
                                     " parameters, the effect " + std::to_string(kATypeParamCount));
        for (std::size_t i = 0; i < kATypeParamCount; ++i) {
            auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(all[static_cast<int>(i)]);
            const juce::String name(std::string(kATypeEncoderParams[i].name));
            if (ranged == nullptr || ranged->getParameterID() != name)
                throw std::runtime_error("A-type panel: parameter " + std::to_string(i) + " is not the effect's \"" +
                                         name.toStdString() + "\"");
            params_[i] = ranged;
            choices_[i] = dynamic_cast<juce::AudioParameterChoice*>(ranged);
        }
    }

    juce::RangedAudioParameter& operator[](std::size_t i) const noexcept { return *params_[i]; }
    static const ParameterDescriptor& descriptor(std::size_t i) noexcept { return kATypeEncoderParams[i]; }

    float plain(std::size_t i) const noexcept {
        if (choices_[i] != nullptr) return static_cast<float>(choices_[i]->getIndex());
        return denormalize(kATypeEncoderParams[i], params_[i]->getValue());
    }

    a_type_encoder_effect::PlainValues plainValues() const noexcept {
        a_type_encoder_effect::PlainValues v{};
        for (std::size_t i = 0; i < kATypeParamCount; ++i) v[i] = plain(i);
        return v;
    }

private:
    std::array<juce::RangedAudioParameter*, kATypeParamCount> params_{};
    std::array<juce::AudioParameterChoice*, kATypeParamCount> choices_{};
};

}  // namespace acfx::plugin

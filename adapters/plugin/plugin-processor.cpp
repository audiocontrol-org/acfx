#include "plugin-processor.h"

#include <exception>

#include "plugin-state.h"
#include ACFX_EDITOR_HEADER

#include "dsp/audio-block.h"
#include "dsp/process-context.h"
#include "dsp/span.h"

namespace acfx::plugin {

PluginProcessor::PluginProcessor()
    : juce::AudioProcessor(BusesProperties()
                               .withInput("Input", juce::AudioChannelSet::stereo(), true)
                               .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    parameters_.build(*this, node_.parameters());
    currentProgram_.store(defaultProgramOf<AppEffect>(), std::memory_order_relaxed);
}

std::string PluginProcessor::prepareError() const {
    const std::lock_guard<std::mutex> lock(prepareErrorMutex_);
    return prepareError_;
}

const AppEffect& PluginProcessor::effect() const noexcept { return node_.effect(); }

AppEffect& PluginProcessor::effectForEditor() noexcept { return node_.effect(); }

void PluginProcessor::setPrepareError(const std::string& error) {
    if (!error.empty())
        juce::Logger::writeToLog(juce::String(JucePlugin_Name) + ": " + juce::String(error));
    const std::lock_guard<std::mutex> lock(prepareErrorMutex_);
    prepareError_ = error;
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    const ProcessContext ctx{sampleRate, samplesPerBlock, getTotalNumOutputChannels()};
    // An effect's prepare may refuse the host's setup by throwing (the A-type encoder refuses a
    // sample rate it has no tables for). Never let it reach the host: keep the effect's message,
    // log it, and silence the output until a later prepareToPlay succeeds.
    prepared_.store(false, std::memory_order_release);
    std::string error;
    try {
        node_.prepare(ctx);
    } catch (const std::exception& e) {
        error = e.what();
    }
    setPrepareError(error);
    // Defensive: the effect's pending values persist across prepare, so the changed-only push
    // would already be right; pushing every host value at the next block anyway costs one block's
    // writes and keeps the effect and the host in step whatever an effect's prepare does with them.
    parameters_.invalidate();
    prepared_.store(error.empty(), std::memory_order_release);

    // (Re)configure the shared live harmonic readout for the host's actual sample
    // rate (T031, US5, FR-014/FR-016). This call itself never touches the audio
    // path or the analysis engine -- it just publishes the rate; PluginEditor's
    // message-thread timer picks it up and rebuilds the shared LiveReadout (see
    // plugin-editor.h for why the editor pulls rather than being pushed to).
    currentSampleRate_.store(sampleRate, std::memory_order_relaxed);
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    // Same in/out layout (in-place processing).
    return layouts.getMainInputChannelSet() == out;
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    // The effect refused the last prepareToPlay (prepareError()): silence, not unprocessed audio.
    if (!prepared_.load(std::memory_order_acquire)) {
        buffer.clear();
        return;
    }
    // FTZ/DAZ for effects that rely on it; an effect that flushes its own subnormals runs in the
    // host's floating-point mode, so its output is its own unless the host sets DAZ, which
    // touches only subnormal inputs (plugin-effect-traits.h).
    if constexpr (effectFlushesSubnormals<AppEffect>()) {
        processEffect(buffer);
    } else {
        const juce::ScopedNoDenormals noDenormals;
        processEffect(buffer);
    }
}

void PluginProcessor::processEffect(juce::AudioBuffer<float>& buffer) noexcept {
    // Push current host-automation values to the effect (same normalized mapping
    // as the workbench). Allocation-free.
    lastParameterPushes_ = parameters_.apply([this](ParamId id, float normalized) {
        node_.setParameter(id, normalized);
    });

    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    std::array<float*, kMaxChannels> chans{};
    for (int ch = 0; ch < numChannels; ++ch)
        chans[ch] = buffer.getWritePointer(ch);

    AudioBlock block(chans.data(), numChannels, buffer.getNumSamples());
    node_.processBlock(block);

    // Harmonic readout (T031, US5, FR-014/FR-016): a bounded, lock-free, RT-safe
    // handoff of the POST-effect output just computed above -- one representative
    // channel (channel 0), no analysis on this thread (FR-016). See
    // plugin-editor.h/PluginEditor::timerCallback for the drain side.
    if (numChannels > 0) {
        harmonicProbe_.push(
            acfx::span<const float>(buffer.getReadPointer(0),
                                     static_cast<std::size_t>(buffer.getNumSamples())));
    }
}

void PluginProcessor::reset() {
    if (!prepared_.load(std::memory_order_acquire)) return;
    try {
        node_.reset();
    } catch (const std::exception& e) {
        prepared_.store(false, std::memory_order_release);
        setPrepareError(e.what());
    }
}

juce::AudioProcessorParameter* PluginProcessor::getBypassParameter() const {
    const std::optional<ParamId> id = bypassParameterOf<AppEffect>();
    if (!id) return nullptr;
    const std::size_t i = parameters_.indexOf(*id);
    return i < parameters_.size() ? parameters_.parameter(i) : nullptr;
}

int PluginProcessor::getNumPrograms() { return programCountOf<AppEffect>(); }

int PluginProcessor::getCurrentProgram() { return currentProgram_.load(std::memory_order_relaxed); }

void PluginProcessor::setCurrentProgram(int index) {
    if (index < 0 || index >= programCountOf<AppEffect>()) return;
    // Only the parameters the effect's presets set (its presetSetsParameter: for the A-type
    // encoder every one but Bypass, operator decision 2026-12-18, so the host's bypass, bound to
    // it, never moves).
    parameters_.beginTransaction();
    const bool any = forEachProgramValue<AppEffect>(index, parameters_.size(), [this](std::size_t i, float plain) {
        parameters_.setPlainValue(i, plain);
    });
    parameters_.endTransaction();
    if (any) currentProgram_.store(index, std::memory_order_relaxed);
}

const juce::String PluginProcessor::getProgramName(int index) {
    const std::string_view name = programNameOf<AppEffect>(index);
    return juce::String::fromUTF8(name.data(), static_cast<int>(name.size()));
}

juce::var PluginProcessor::editorProperty(const juce::Identifier& name) const {
    const std::lock_guard<std::mutex> lock(editorStateMutex_);
    return editorState_.getProperty(name);
}

void PluginProcessor::setEditorProperty(const juce::Identifier& name, const juce::var& value) {
    const std::lock_guard<std::mutex> lock(editorStateMutex_);
    editorState_.setProperty(name, value, nullptr);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& dest) {
    const std::lock_guard<std::mutex> lock(editorStateMutex_);
    writePluginState(parameters_, getCurrentProgram(), editorState_, dest);
}

void PluginProcessor::setStateInformation(const void* data, int sizeInBytes) {
    int program = -1;
    bool read = false;
    {
        const std::lock_guard<std::mutex> lock(editorStateMutex_);
        read = readPluginState(parameters_, editorState_, data, sizeInBytes, program);
    }
    if (!read) {
        juce::Logger::writeToLog(juce::String(JucePlugin_Name) + ": a saved state in an unknown format was refused");
        return;
    }
    if (program >= 0 && program < getNumPrograms()) currentProgram_.store(program, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() {
    // The editor the build selected (acfx_add_effect_plugin EDITOR_TYPE / EDITOR_HEADER). By
    // default the live harmonic readout editor (T031, US5, FR-014/FR-016): it drains the RT
    // capture probe above through the SAME shared acfx::analysis::LiveReadout engine the
    // workbench uses (host/analysis/live-readout.h). Host-automation parameters remain
    // host-automatable whichever editor is shown (a DAW's own parameter list is unaffected).
    return new ACFX_EDITOR_TYPE(*this);
}

} // namespace acfx::plugin

// The plugin factory JUCE's wrappers call to instantiate the processor.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new acfx::plugin::PluginProcessor();
}

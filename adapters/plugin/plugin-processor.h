#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

#include <juce_audio_processors/juce_audio_processors.h>

#include ACFX_EFFECT_HEADER
#include "plugin-editor.h"
#include "plugin-effect-traits.h"
#include "plugin-parameters.h"
#include "plugin-state.h"
#include "processor-node/processor-node.h"

// The DAW plugin AudioProcessor (T029). Wraps the SAME host boundary the
// workbench uses — EffectNode<SvfEffect> — adding only JUCE plugin glue and the
// host-automation parameters generated from the effect's descriptor table. One
// processor, exported as VST3 / AU / CLAP by the build (T028).
//
// Also owns the RT capture probe (T031, US5, FR-014/FR-016): processBlock() pushes
// the post-effect output into it (bounded, lock-free, RT-safe -- no analysis on
// the audio thread). createEditor() returns the editor the build selected
// (ACFX_EDITOR_TYPE from ACFX_EDITOR_HEADER, acfx_add_effect_plugin's EDITOR_TYPE /
// EDITOR_HEADER): by default the PluginEditor that drains the probe through the
// SAME shared acfx::analysis::LiveReadout engine the workbench uses (see
// plugin-editor.h); the A-type encoder's own panel for that plugin.

namespace acfx::plugin {

// The concrete effect this build targets. Injected by the build via compile
// definitions (ACFX_EFFECT_TYPE / ACFX_EFFECT_HEADER) so the SAME adapter source
// builds a plugin for any type satisfying acfx::Effect — no per-effect source.
using AppEffect = ACFX_EFFECT_TYPE;

class PluginProcessor final : public juce::AudioProcessor {
public:
    PluginProcessor();
    ~PluginProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    // The host's flush (between playbacks; never concurrent with processBlock): the effect's
    // reset. An effect whose reset throws is handled as a refused prepare (prepareError()).
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // The host's bypass: the effect's own Bypass parameter when it declares one
    // (EffectWithBypassParameter: a click-free crossfade, the engine running on), else
    // none (JUCE's hard bypass).
    juce::AudioProcessorParameter* getBypassParameter() const override;

    // Programs: the effect's presets when it declares them (EffectWithPresets), else one
    // "Default". Selecting one sets every parameter but the bypass through the host-parameter path, as one
    // transaction.
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    // Session state (plugin-state.h): every parameter and the program, versioned.
    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Parameters the last processBlock pushed to the effect (only changed ones are pushed).
    int lastParameterPushCount() const noexcept { return lastParameterPushes_; }

    // MESSAGE THREAD (or the host's audio-setup thread — never the RT audio
    // callback): the RT capture probe processBlock() pushes into, and the sample
    // rate prepareToPlay() last configured. PluginEditor reads both — see
    // plugin-editor.h for why it pulls rather than being pushed to.
    HarmonicProbe& harmonicProbe() noexcept { return harmonicProbe_; }
    double currentSampleRate() const noexcept {
        return currentSampleRate_.load(std::memory_order_relaxed);
    }

    // NOT the audio thread: why the effect refused the last prepareToPlay (its own message, e.g.
    // a sample rate it does not support), or empty when it accepted it. An effect's prepare may
    // throw (acfx::Effect); the exception never leaves prepareToPlay, and until a later
    // prepareToPlay succeeds every block is silent (no unprocessed audio passes as if processed).
    // Out of line (as effect() is): callers outside the shared code (the tests) never compile
    // the processor's members themselves.
    std::string prepareError() const;

    // The effect itself, for its status (tests; the Milestone 3 editor). Read-only.
    const AppEffect& effect() const noexcept;

    // MESSAGE THREAD only: the effect, for an editor's use of what the effect makes thread-safe by
    // construction (for the A-type encoder its meter ring's reader and requestClearFailure()).
    // Out of line, as effect() is.
    AppEffect& effectForEditor() noexcept;

    // The editor's own saved state (e.g. a panel-only gain link): named properties, saved and
    // restored with the session as a child <EDITOR_STATE .../> of the plugin state (plugin-state.h).
    // None for plugins whose editor stores nothing. Any non-audio thread: these and the host's
    // getStateInformation / setStateInformation (which a host may call off the message thread) are
    // serialized by one mutex; the audio thread never touches it. No listeners: an editor polls.
    // editorProperty is void when the property is not set. A restored property is its saved text
    // (XML attributes are untyped: true comes back as "1"): read it through var's conversions.
    juce::var editorProperty(const juce::Identifier& name) const;
    void setEditorProperty(const juce::Identifier& name, const juce::var& value);

private:
    static constexpr int kMaxChannels = 8;

    EffectNode<AppEffect> node_;
    PluginParameters parameters_;

    // Live harmonic readout (T031, US5, FR-014/FR-016): the RT capture probe --
    // the ONLY thing the audio thread touches (push(), in processBlock) -- plus
    // the sample rate the message-thread editor needs to (re)build the shared
    // LiveReadout. Never touched by the offline/embedded analysis engine itself.
    HarmonicProbe harmonicProbe_;
    std::atomic<double> currentSampleRate_{48000.0};

    // Whether the effect accepted the last prepareToPlay (read by processBlock), and if not, why.
    std::atomic<bool> prepared_{false};
    mutable std::mutex prepareErrorMutex_;
    std::string prepareError_;

    void processEffect(juce::AudioBuffer<float>& buffer) noexcept;
    void setPrepareError(const std::string& error);

    std::atomic<int> currentProgram_{0};
    int lastParameterPushes_ = 0;

    // The editor state (editorProperty), guarded by editorStateMutex_; never handed out.
    mutable std::mutex editorStateMutex_;
    juce::ValueTree editorState_{juce::Identifier{kEditorStateTag}};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};

} // namespace acfx::plugin

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/param-id.h"
#include "dsp/parameter.h"
#include "dsp/span.h"

// Host-automation parameters generated from the effect's descriptor table (T030).
// There is no hand-written parameter list: each ParameterDescriptor becomes a
// JUCE parameter (continuous -> AudioParameterFloat in normalized 0..1 space with
// a plain-unit display and plain-unit text entry; discrete -> AudioParameterChoice).
// The normalized value handed to setParameter is the same one the workbench
// produces, so the mapping is identical across adapters (SC-006).
//
// Changes (core effect plan Task 9 review, 2026-12-18):
//   - apply() pushes only the parameters whose value changed since the last push
//     (M10); invalidate() makes the next push send every value (after prepare).
//   - A transaction (beginTransaction/endTransaction, the message thread: a state
//     restore or a program change) writes several parameters as one change: while
//     one runs, or if one ran during the audio thread's read, apply() pushes
//     nothing that block and takes the whole set at a later block. The read is a
//     fixed-size copy: no allocation, no lock.
//   - Plain-value access per row (the state and the programs work in plain units).

namespace acfx::plugin {

class PluginParameters {
public:
    // The most parameters one effect may expose (the audio thread's fixed copy).
    static constexpr std::size_t kMaxParameters = 64;

    // Create one JUCE parameter per descriptor and add it to the processor.
    // Throws std::length_error past kMaxParameters.
    void build(juce::AudioProcessor& processor, span<const ParameterDescriptor> descriptors);

    std::size_t size() const noexcept { return entries_.size(); }
    const ParameterDescriptor& descriptor(std::size_t i) const noexcept { return entries_[i].descriptor; }
    juce::RangedAudioParameter* parameter(std::size_t i) const noexcept { return entries_[i].parameter; }
    // The row whose descriptor carries `id`, or size() when none does.
    std::size_t indexOf(ParamId id) const noexcept;

    // The row's value in plain units (a choice's index), and setting it through the
    // host-parameter path (setValueNotifyingHost: the host sees the change). Not the
    // audio thread.
    float plainValue(std::size_t i) const noexcept;
    void setPlainValue(std::size_t i, float plain);

    // Several parameters as one change (the message thread or a host's loader thread, never the
    // audio thread; not nested). The writer mutex is held from begin to end, so two writers (a
    // restore and a program change) never overlap: the generation's odd/even then means exactly
    // "a write in progress".
    void beginTransaction() {
        writerMutex_.lock();
        generation_.fetch_add(1, std::memory_order_acq_rel);
    }
    void endTransaction() noexcept {
        generation_.fetch_add(1, std::memory_order_release);
        writerMutex_.unlock();
    }

    // THE AUDIO THREAD. Push each parameter whose normalized value changed since
    // the last push via `fn` (fn: void(ParamId, float)); returns how many it pushed.
    // A template, not std::function, so the audio thread never allocates.
    template <typename Fn>
    int apply(Fn&& fn) noexcept {
        const std::uint32_t before = generation_.load(std::memory_order_acquire);
        if ((before & 1u) != 0u) return 0;
        const std::size_t n = entries_.size();
        for (std::size_t i = 0; i < n; ++i) scratch_[i] = effectNormalized(i);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (generation_.load(std::memory_order_relaxed) != before) return 0;
        int pushed = 0;
        for (std::size_t i = 0; i < n; ++i) {
            if (pushedValid_ && scratch_[i] == pushed_[i]) continue;
            fn(entries_[i].descriptor.id, scratch_[i]);
            pushed_[i] = scratch_[i];
            ++pushed;
        }
        pushedValid_ = true;
        return pushed;
    }
    // The next apply() pushes every value (not concurrently with apply()).
    void invalidate() noexcept { pushedValid_ = false; }

private:
    struct Entry {
        ParameterDescriptor descriptor;
        juce::RangedAudioParameter* parameter = nullptr;
        juce::AudioParameterFloat* floatParam = nullptr;
        juce::AudioParameterChoice* choiceParam = nullptr;
    };

    // The value setParameter takes: a float's own 0..1, a choice's bucket centre.
    float effectNormalized(std::size_t i) const noexcept {
        const Entry& e = entries_[i];
        if (e.floatParam != nullptr) return e.floatParam->get();
        const int count = e.descriptor.discreteCount < 2 ? 2 : e.descriptor.discreteCount;
        return (static_cast<float>(e.choiceParam->getIndex()) + 0.5f) / static_cast<float>(count);
    }

    std::vector<Entry> entries_;
    std::atomic<std::uint32_t> generation_{0};
    std::mutex writerMutex_;  // writers only (see beginTransaction)
    std::array<float, kMaxParameters> scratch_{};
    std::array<float, kMaxParameters> pushed_{};
    bool pushedValid_ = false;
};

} // namespace acfx::plugin

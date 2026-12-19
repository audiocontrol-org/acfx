// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-effect.h: the A-type encoder as an acfx::Effect (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §3-§8).
//
// Models: one real-time engine (RealtimeEncoder, core/primitives/a-type-encoder/) per channel, mono
//   or stereo, with:
//   - the level mapping (§5, a-type-encoder-calibration.h): pin 10 = (x·g_in)·k, out = (pin 4 / k)·
//     g_out, in double, float at the boundary; at reference positions, with nothing ramping, the
//     output is float(pin 4 / k), exactly the bare engine's under the mapping;
//   - the latch (§6, record §6b): setParameter writes a pending value; at the start of process, if
//     a whole set was committed, one Configuration is built and latched (a-type-encoder-
//     configuration.h). From it: the Input, Output, Amount and band gains and k(L_ref) ramp
//     linearly over 20 ms (the engine sees each sample's value; no state is touched); a band-mask
//     change crossfades the old and new summing lines over 20 ms in the engine (every compressor
//     runs on, R6), a change arriving during a crossfade waiting for the next block; bypass
//     crossfades processed to dry over 20 ms, the engine running on; the timing factor latches
//     at the block boundary; the link crossfades over 20 ms (below);
//   - the stereo link (§7, R7): each band of each channel takes max(Vc_own, Vc_other) where
//     Vc_other is the other channel's committed control voltage of the previous sample (its
//     running Vc, the band on or off); mono, or unlinked, runs each channel alone. A link change
//     crossfades over 20 ms (operator amendment 2026-12-17: latched at the block boundary, as
//     first planned, it steps the quieter channel's control voltage, a click by Task 6's bound): with a running from 0
//     to 1 (on) or 1 to 0 (off), the engine's link input is Vc_own,prev + a·(Vc_other − Vc_own,prev),
//     exactly Vc_other at a = 1 (the R7 link, bit for bit), and no link at all once a reaches 0;
//   - Level match (plan 2026-12-19-a-type-encoder-level-match, Task 3): the dry (NR-out) side is
//     scaled by f to the encoded signal's K-weighted short-term loudness (a-type-encoder-level-
//     match.h measures x and processed, the wet path with Output gain, on every sample, NR in or
//     out; a channel failed this block is not measured, neither its dry nor its encoded signal);
//     the switch ramps f between 1 and the tracker's gain over 20 ms; the output mix is
//     a-type-encoder-effect-mix.h's. With NR
//     fully in, or Level match off (f exactly 1), the output is bit-identical to before;
//   - failure (§8): when a channel's engine records a decision-7 failure, that channel's wet output
//     is silenced for the rest of the block (its output is (1 − wet)·f·x: 0 when not bypassed, the
//     dry input, matched, when bypass is fully on, operator 2026-12-17); the sticky flag keeps the first failure's SolveStatus and its
//     channel; at the next block the channel's engine is restored from its rest copy (both
//     channels when linked), counted as a reset; failures and rescues are counted;
//   - status (a-type-encoder-status.h): the reference indicator, the real-time warning against
//     the pinned ceiling of this build, rate, path and channel count, the flag and the counters.
// Supported: 44.1, 48, 64, 88.2, 96, 176.4 and 192 kHz (design decision 4), 1 or 2 channels;
//   prepare refuses anything else, naming what is supported. A block whose channel count differs
//   from the prepared one is a precondition failure: nothing runs, the block is silent, and the
//   status's channelMismatch flag (sticky until clearFailure) and counter record it.
// Presets (a-type-encoder-presets.h): applyPreset writes every parameter but Bypass and Level match as
//   one transaction.
//   - metering (plugin panel plan docs/superpowers/plans/2026-12-18-a-type-encoder-plugin-panel.md,
//     Task 2; a-type-encoder-meters.h): one MeterFrame per block (levels in, at the card and out;
//     band compression; the status bits; the Level match gain) pushed into meterRing(), never
//     blocking (a full ring drops and counts); metering only reads, so the output is unchanged. requestClearFailure (any thread)
//     asks the audio thread to clearFailure at the start of its next process.
// Omits: the editor (Milestone 3).
// Real-time: prepare may throw and allocate (it builds the shared tables once per process);
//   process, setParameter and the accessors allocate, lock and throw nothing.

#include "dsp/audio-block.h"
#include "dsp/parameter.h"
#include "dsp/process-context.h"
#include "dsp/span.h"
#include "effects/a-type-encoder/a-type-encoder-calibration.h"
#include "effects/a-type-encoder/a-type-encoder-configuration.h"
#include "effects/a-type-encoder/a-type-encoder-effect-mix.h"
#include "effects/a-type-encoder/a-type-encoder-level-match.h"
#include "effects/a-type-encoder/a-type-encoder-meters.h"
#include "effects/a-type-encoder/a-type-encoder-parameters.h"
#include "effects/a-type-encoder/a-type-encoder-presets.h"
#include "effects/a-type-encoder/a-type-encoder-status.h"
#include "primitives/a-type-encoder/a-type-encoder-ceilings.h"
#include "primitives/a-type-encoder/realtime-encoder.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace acfx {

#ifdef ACFX_A_TYPE_ENCODER_EFFECT_TEST_ACCESS
struct ATypeEncoderEffectTestAccess;  // test targets only (tests/core/a-type-encoder-effect-test-access.h)
#endif

class ATypeEncoderEffect {
public:
    using Engine = a_type_encoder::RealtimeEncoder;
    using EnginePath = a_type_encoder::RealtimeEnginePath;
    using Configuration = a_type_encoder_effect::Configuration;
    using PlainValues = a_type_encoder_effect::PlainValues;
    using Status = a_type_encoder_effect::EffectStatus;

    static constexpr std::array<double, 7> kSupportedRatesHz{44100.0, 48000.0, 64000.0, 88200.0, 96000.0, 176400.0, 192000.0};
    static constexpr double kTransitionSeconds = 0.020;

    static constexpr span<const ParameterDescriptor> parameters() noexcept { return kATypeEncoderParams; }

    // For host adapters (the plugin, Task 9 review 2026-12-18): the click-free Bypass parameter,
    // the presets (design §9) by index with their labels and plain values, and that the engine
    // and Level match's K-weighting filters flush their own subnormals (an adapter need not set
    // FTZ/DAZ; a host's DAZ changes only subnormal inputs).
    static constexpr ParamId bypassParameter() noexcept { return ParamId{kATypeBypass}; }
    static constexpr std::size_t presetCount() noexcept { return a_type_encoder_effect::kPresets.size(); }
    static constexpr std::string_view presetName(std::size_t i) noexcept { return a_type_encoder_effect::kPresets[i].label; }
    static PlainValues presetPlainValues(std::size_t i) noexcept {
        return a_type_encoder_effect::presetValues(a_type_encoder_effect::kPresets[i]);
    }
    static constexpr std::size_t defaultPreset() noexcept { return a_type_encoder_effect::kDefaultPreset; }
    // Which parameters a preset sets: every one but Bypass (design §9, operator decision 2026-12-18).
    static constexpr bool presetSetsParameter(std::size_t p) noexcept { return a_type_encoder_effect::presetSetsParameter(p); }
    static constexpr bool kFlushesSubnormals = true;

    ATypeEncoderEffect() noexcept { config_ = a_type_encoder_effect::configurationFrom(a_type_encoder_effect::defaultValues()); }

    // Before prepare: the engine path (automatic: AVX2 where available) and the engine's options
    // (the tests' hook for forced failures, design §8).
    void setEnginePath(EnginePath path) noexcept { path_ = path; }
    void setEngineOptions(const a_type_encoder::RealtimeNewtonOptions& options) noexcept { options_ = options; }

    void prepare(const ProcessContext& ctx) {
        prepared_ = false;
        bool supported = false;
        for (double r : kSupportedRatesHz) supported = supported || r == ctx.sampleRate;
        if (!supported) {
            throw std::invalid_argument("a-type encoder effect: sample rate " + std::to_string(ctx.sampleRate) +
                                        " Hz is not supported (supported: 44100, 48000, 64000, 88200, 96000, 176400, 192000 Hz)");
        }
        if (ctx.numChannels < 1 || ctx.numChannels > 2) {
            throw std::invalid_argument("a-type encoder effect: " + std::to_string(ctx.numChannels) +
                                        " channels are not supported (1 or 2)");
        }
        if (ctx.maxBlockSize < 1) throw std::invalid_argument("a-type encoder effect: the maximum block size must be at least 1");
        rate_ = ctx.sampleRate;
        channels_ = ctx.numChannels;
        transitionSamples_ = static_cast<int>(std::lround(kTransitionSeconds * rate_));
        config_ = a_type_encoder_effect::configurationFrom(pending_.snapshot());
        // Level match starts fresh (filters, history, g at 0 dB) only on a rate or channel-count
        // change: a host's prepare with nothing else changed (a new block size, reactivation)
        // keeps g, the target and the history, as reset() does.
        if (rate_ != matchedRate_ || channels_ != matchedChannels_) {
            levelMatch_.prepare(rate_, channels_);
            matchedRate_ = rate_;
            matchedChannels_ = channels_;
        } else {
            levelMatch_.reset();  // keeps g, the target and the history, but recovers a non-finite meter state
        }
        for (int ch = 0; ch < channels_; ++ch) {
            channels_state_[static_cast<std::size_t>(ch)] = ChannelState{};
            Engine& e = channels_state_[static_cast<std::size_t>(ch)].engine;
            e.prepare(rate_, config_.bandsOn, sharedLimiterTables(), sharedStringTables(), options_, path_);
        }
        status_ = Status{};
        status_.vectorPath = channels_state_[0].engine.vectorPath();
        status_.build = ceilingBuild_;
        // The pinned ceilings of this build, rate, path and channel count, resolved once (design §5):
        // the unlinked row, and in stereo the linked row too; updateStatus picks by the latched link.
        ceilingUnlinked_ = ceilingLookup_(ceilingBuild_, rate_, status_.vectorPath, channels_, false);
        ceilingLinked_ = channels_ == 2 ? ceilingLookup_(ceilingBuild_, rate_, status_.vectorPath, 2, true) : ceilingUnlinked_;
        settle();
        matchFactor_ = a_type_encoder_effect::levelMatchFactor(match_.value(), levelMatch_.gainLinear());
        prepared_ = true;
        updateStatus();
    }

    // Every channel's engine to its rest; the ramps settled at the latched configuration; the flag
    // cleared (the counters run on since prepare; a reset() is not counted as a failure's reset).
    // Level match keeps its gain, history and filters (a host's reset is not a new signal).
    void reset() {
        if (!prepared_) return;
        levelMatch_.reset();
        for (int ch = 0; ch < channels_; ++ch) restoreChannel(ch, false);
        settle();
        clearFailure();
        updateStatus();
    }

    void setParameter(ParamId id, float normalized) noexcept {
        if (id.value >= kATypeParamCount) return;
        pending_.write(id.value, denormalize(kATypeEncoderParams[id.value], normalized));
    }
    // Every parameter's plain value, as one transaction (a preset recall).
    void setPlainValues(const PlainValues& values) noexcept { pending_.writeAll(values); }
    // A preset (a-type-encoder-presets.h), recalled as one configuration.
    // It sets every parameter but Bypass and Level match (presetSetsParameter; operator decision 2026-12-18).
    void applyPreset(const a_type_encoder_effect::Preset& preset) noexcept {
        pending_.writeWhere(a_type_encoder_effect::presetValues(preset),
                            [](std::size_t p) { return a_type_encoder_effect::presetSetsParameter(p); });
    }

    void process(AudioBlock& io) noexcept {
        if (clearRequested_.exchange(false, std::memory_order_acq_rel)) clearFailure();
        if (!prepared_) return;
        if (io.numChannels() != channels_) {
            // A precondition failure (M7): the block holds a channel count other than the one
            // prepared. Nothing runs; every channel of the block is silent; the status says so.
            for (int ch = 0; ch < io.numChannels(); ++ch)
                for (int i = 0; i < io.numSamples(); ++i) io.channel(ch)[i] = 0.0f;
            status_.channelMismatch = true;
            status_.mismatchedChannels = io.numChannels();
            ++status_.channelMismatches;
            (void)meterRing_.push(withLevelMatch(a_type_encoder_effect::MeterAccumulator::emptyFrame(io.numSamples(), status_)));
            return;
        }
        const int chans = channels_;
        beginBlock();
        meters_.begin();
        for (int i = 0; i < io.numSamples(); ++i) {
            const double gIn = inputGain_.next(), gOut = outputGain_.next(), k = k_.next(), wet = wet_.next();
            const double f = a_type_encoder_effect::levelMatchFactor(match_.next(), levelMatch_.gainLinear());
            matchFactor_ = f;
            pushRampedEngineValues();
            double mix = 0.0;
            if (linkActive_) {
                mix = linkMix_.next();
                if (mix == 0.0 && !linkMix_.ramping()) unlinkEngines();
            }
            for (int ch = 0; ch < chans; ++ch) {
                float* s = io.channel(ch) + i;
                ChannelState& c = channels_state_[static_cast<std::size_t>(ch)];
                const double x = static_cast<double>(*s), xIn = x * gIn;
                meters_.input(ch, x, xIn);
                if (c.failedThisBlock) {
                    *s = static_cast<float>(a_type_encoder_effect::dryOnly(wet, x, f));
                    levelMatch_.skipChannel(ch);
                } else {
                    if (linkActive_) {
                        const ChannelState& other = channels_state_[static_cast<std::size_t>(1 - ch)];
                        for (std::size_t b = 0; b < 4; ++b) {
                            const double v = mix == 1.0 ? other.lastVc[b] : c.lastVc[b] + mix * (other.lastVc[b] - c.lastVc[b]);
                            (void)c.engine.setLinkedControlVolts(static_cast<int>(b) + 1, v);
                        }
                    }
                    const a_type_encoder::EncoderTaps t = c.engine.processSample(xIn * k);
                    c.taps = t;
                    if (!c.engine.status().ok()) {
                        fail(ch);
                        *s = static_cast<float>(a_type_encoder_effect::dryOnly(wet, x, f));
                        levelMatch_.skipChannel(ch);
                    } else {
                        const double processed = (t.pin4 / k) * gOut;
                        *s = static_cast<float>(a_type_encoder_effect::mixOutput(wet, processed, x, f));
                        levelMatch_.measure(ch, x, processed);
                    }
                }
                meters_.output(ch, *s);
            }
            levelMatch_.endSample(wet < 1.0 || wet_.ramping());
            if (linkActive_) {
                for (int ch = 0; ch < chans; ++ch) {
                    ChannelState& c = channels_state_[static_cast<std::size_t>(ch)];
                    for (int b = 1; b <= 4; ++b) c.lastVc[static_cast<std::size_t>(b - 1)] = c.engine.bandControlVolts(b);
                }
            }
        }
        updateStatus();
        publishMeters(io.numSamples());
    }

    // Audio thread only (non-atomic state); other threads read the meter feed's status bits.
    const Status& status() const noexcept { return status_; }
    // The meter feed's reader side: one frame per processed block (the message thread drains it).
    a_type_encoder_effect::MeterRing& meterRing() noexcept { return meterRing_; }
    // From any thread: the audio thread calls clearFailure() at the start of its next process().
    void requestClearFailure() noexcept { clearRequested_.store(true, std::memory_order_release); }
    // True between requestClearFailure() and the start of the next process().
    bool clearFailureRequested() const noexcept { return clearRequested_.load(std::memory_order_acquire); }
    // Clears the sticky failure flag and the channel-mismatch flag (the counters run on).
    void clearFailure() noexcept {
        status_.failed = false;
        status_.failedChannel = -1;
        status_.failure = a_type_encoder::SolveStatus{};
        status_.channelMismatch = false;
        status_.mismatchedChannels = 0;
    }
    const Configuration& configuration() const noexcept { return config_; }
    double sampleRate() const noexcept { return rate_; }
    int channels() const noexcept { return channels_; }
    // A channel's engine (0 or 1, as prepared), for the tests and the CLI's metadata.
    const Engine& engine(int ch) const noexcept { return channels_state_[static_cast<std::size_t>(ch)].engine; }
    // A channel's engine taps (volts) at its last processed sample, for metering and the scoring
    // tool's small-signal fits.
    const a_type_encoder::EncoderTaps& lastTaps(int ch) const noexcept { return channels_state_[static_cast<std::size_t>(ch)].taps; }
    // The volts-per-unit factor k now (ramping or not).
    double voltsPerUnit() const noexcept { return k_.value(); }
    // The gain applied to the NR-out side at the last processed sample, in dB (0 at unity). Audio
    // thread only (non-atomic state, as for status()); other threads read the meter feed.
    double levelMatchDb() const noexcept { return 20.0 * std::log10(matchFactor_); }

private:
    struct ChannelState {
        Engine engine{};
        bool failedThisBlock = false;
        bool restorePending = false;
        std::int64_t rescuesBefore = 0;  // rescues of the engine before its last restore
        std::array<double, 4> lastVc{};
        a_type_encoder::EncoderTaps taps{};
    };

    static const a_type_encoder::LimiterTables& sharedLimiterTables() {
        static const a_type_encoder::LimiterTables t = [] {
            a_type_encoder::LimiterTables v;
            v.build();
            return v;
        }();
        return t;
    }
    static const a_type_encoder::StringTables& sharedStringTables() {
        static const a_type_encoder::StringTables t = [] {
            a_type_encoder::StringTables v;
            v.build();
            return v;
        }();
        return t;
    }

    // Every ramp at the latched configuration, and the engines set to it (prepare, reset).
    void settle() noexcept {
        inputGain_.set(config_.inputGain);
        outputGain_.set(config_.outputGain);
        k_.set(a_type_encoder_effect::voltsPerUnit(config_.referenceDbfs));
        amount_.set(config_.amount);
        for (std::size_t b = 0; b < 4; ++b) bandGains_[b].set(config_.bandGains[b]);
        wet_.set(config_.bypass ? 0.0 : 1.0);
        match_.set(config_.levelMatch ? 1.0 : 0.0);
        for (int ch = 0; ch < channels_; ++ch) {
            Engine& e = channels_state_[static_cast<std::size_t>(ch)].engine;
            (void)e.setAmount(config_.amount);
            for (int b = 1; b <= 4; ++b) (void)e.setBandOutputGain(b, config_.bandGains[static_cast<std::size_t>(b - 1)]);
            (void)e.setTimingFactor(config_.timing);
            (void)e.setBandMask(config_.bandsOn, 0);
        }
        setLink(config_.linked && channels_ == 2, 0);
    }

    // The block boundary: restores after last block's failures, then the latch.
    void beginBlock() noexcept {
        const bool restoreAll = linkActive_ && (channels_state_[0].restorePending || channels_state_[1].restorePending);
        for (int ch = 0; ch < channels_; ++ch) {
            ChannelState& c = channels_state_[static_cast<std::size_t>(ch)];
            if (c.restorePending || restoreAll) restoreChannel(ch, true);
            c.failedThisBlock = false;
        }
        PlainValues v{};
        if (pending_.latch(v)) {
            config_ = a_type_encoder_effect::configurationFrom(v);
            inputGain_.moveTo(config_.inputGain, transitionSamples_);
            outputGain_.moveTo(config_.outputGain, transitionSamples_);
            k_.moveTo(a_type_encoder_effect::voltsPerUnit(config_.referenceDbfs), transitionSamples_);
            amount_.moveTo(config_.amount, transitionSamples_);
            for (std::size_t b = 0; b < 4; ++b) bandGains_[b].moveTo(config_.bandGains[b], transitionSamples_);
            wet_.moveTo(config_.bypass ? 0.0 : 1.0, transitionSamples_);
            match_.moveTo(config_.levelMatch ? 1.0 : 0.0, transitionSamples_);
            for (int ch = 0; ch < channels_; ++ch)
                (void)channels_state_[static_cast<std::size_t>(ch)].engine.setTimingFactor(config_.timing);
            setLink(config_.linked && channels_ == 2, transitionSamples_);
        }
        // The mask, now or (while a crossfade runs) at a later block.
        for (int ch = 0; ch < channels_; ++ch) {
            Engine& e = channels_state_[static_cast<std::size_t>(ch)].engine;
            if (e.bandsOn() != config_.bandsOn) (void)e.setBandMask(config_.bandsOn, transitionSamples_);
        }
    }

    void pushRampedEngineValues() noexcept {
        if (amount_.ramping()) {
            const double a = amount_.next();
            for (int ch = 0; ch < channels_; ++ch) (void)channels_state_[static_cast<std::size_t>(ch)].engine.setAmount(a);
        }
        for (std::size_t b = 0; b < 4; ++b) {
            if (!bandGains_[b].ramping()) continue;
            const double g = bandGains_[b].next();
            for (int ch = 0; ch < channels_; ++ch)
                (void)channels_state_[static_cast<std::size_t>(ch)].engine.setBandOutputGain(static_cast<int>(b) + 1, g);
        }
    }

    // The link toward on or off: at once (prepare, reset) or over the transition (a latch).
    void setLink(bool on, int samples) noexcept {
        if (on && !linkActive_) {
            for (int ch = 0; ch < channels_; ++ch) {
                ChannelState& c = channels_state_[static_cast<std::size_t>(ch)];
                for (int b = 1; b <= 4; ++b) c.lastVc[static_cast<std::size_t>(b - 1)] = c.engine.bandControlVolts(b);
            }
            linkActive_ = true;
        }
        if (samples > 0) {
            linkMix_.moveTo(on ? 1.0 : 0.0, samples);
        } else {
            linkMix_.set(on ? 1.0 : 0.0);
        }
        if (!on && !linkMix_.ramping()) unlinkEngines();
    }
    void unlinkEngines() noexcept {
        for (int ch = 0; ch < channels_; ++ch)
            for (int b = 1; b <= 4; ++b)
                (void)channels_state_[static_cast<std::size_t>(ch)].engine.setLinkedControlVolts(b, std::numeric_limits<double>::quiet_NaN());
        linkActive_ = false;
    }

    void fail(int ch) noexcept {
        ChannelState& c = channels_state_[static_cast<std::size_t>(ch)];
        c.failedThisBlock = true;
        c.restorePending = true;
        ++status_.failures;
        if (!status_.failed) {
            status_.failed = true;
            status_.failedChannel = ch;
            status_.failure = c.engine.status().first;
        }
    }

    // A channel's engine to its rest; counted as a reset when it follows a failure.
    void restoreChannel(int ch, bool afterFailure) noexcept {
        ChannelState& c = channels_state_[static_cast<std::size_t>(ch)];
        c.rescuesBefore += c.engine.rescues();
        c.engine.restoreRest();
        c.restorePending = false;
        for (int b = 1; b <= 4; ++b) c.lastVc[static_cast<std::size_t>(b - 1)] = c.engine.bandControlVolts(b);
        if (afterFailure) ++status_.resets;
    }

    void updateStatus() noexcept {
        bool ramping = inputGain_.ramping() || outputGain_.ramping() || k_.ramping() || amount_.ramping() || wet_.ramping() ||
                       linkMix_.ramping();
        for (const a_type_encoder_effect::LinearRamp& r : bandGains_) ramping = ramping || r.ramping();
        std::int64_t rescues = 0;
        for (int ch = 0; ch < channels_; ++ch) {
            const ChannelState& c = channels_state_[static_cast<std::size_t>(ch)];
            ramping = ramping || c.engine.lineCrossfading() || c.engine.bandsOn() != config_.bandsOn;
            rescues += c.rescuesBefore + c.engine.rescues();
        }
        status_.rescues = rescues;
        // In mono the Stereo link setting is ignored (operator, 2026-12-17).
        status_.reference = config_.referencePositions && !(config_.linked && channels_ == 2) && !config_.bypass &&
                            a_type_encoder_effect::isHardwareReferenceMask(config_.bandsOn) && !ramping;
        status_.fullScaleDbv = a_type_encoder_effect::fullScaleDbv(config_.referenceDbfs, config_.inputDb);
        status_.ceilingDbv = linkActiveRow() ? ceilingLinked_ : ceilingUnlinked_;
        status_.realtime = a_type_encoder_effect::realtimeWarningFor(status_.fullScaleDbv, status_.ceilingDbv);
    }

    // The block's meter frame (a-type-encoder-meters.h): band compression read once per channel per
    // band, after updateStatus so the status bits are the block's; a full ring drops it.
    void publishMeters(int samples) noexcept {
        for (int ch = 0; ch < channels_; ++ch) {
            const Engine& e = channels_state_[static_cast<std::size_t>(ch)].engine;
            for (std::size_t b = 0; b < 4; ++b) meters_.bandFactor(b, e.bandsOn()[b], e.bandAttenuatorFactor(static_cast<int>(b) + 1));
        }
        (void)meterRing_.push(withLevelMatch(meters_.frame(samples, channels_, status_)));
    }
    a_type_encoder_effect::MeterFrame withLevelMatch(a_type_encoder_effect::MeterFrame f) const noexcept {
        f.levelMatchDb = static_cast<float>(levelMatchDb());
        f.levelMatchOn = config_.levelMatch;
        f.levelMatchClamped = config_.levelMatch && !match_.ramping() && match_.value() == 1.0 && levelMatch_.atLimit();
        return f;
    }

    // The linked row applies when two channels run with the Stereo link on (latched).
    bool linkActiveRow() const noexcept { return config_.linked && channels_ == 2; }

    a_type_encoder_effect::PendingParameters pending_{};
    Configuration config_{};
    EnginePath path_ = EnginePath::automatic;
    a_type_encoder::RealtimeNewtonOptions options_{};
    // The build whose pinned ceilings prepare reads: always this build's (ACFX_A_TYPE_ENCODER_BUILD,
    // detected by CMake); only the tests' friend names another, so no host can borrow figures.
    const char* ceilingBuild_ = a_type_encoder::thisBuild();
    // The pinned table's lookup (the tests' friend may put a fixed table in its place).
    using CeilingLookup = double (*)(const char*, double, bool, int, bool) noexcept;
    CeilingLookup ceilingLookup_ = static_cast<CeilingLookup>(&a_type_encoder::realtimeCeilingDbv);
    double ceilingUnlinked_ = std::numeric_limits<double>::quiet_NaN(), ceilingLinked_ = std::numeric_limits<double>::quiet_NaN();
#ifdef ACFX_A_TYPE_ENCODER_EFFECT_TEST_ACCESS
    friend struct ATypeEncoderEffectTestAccess;
#endif
    double rate_ = 0.0;
    int channels_ = 0;
    int transitionSamples_ = 0;
    bool prepared_ = false;
    bool linkActive_ = false;
    std::array<ChannelState, 2> channels_state_{};
    a_type_encoder_effect::LinearRamp inputGain_{}, outputGain_{}, k_{}, amount_{}, wet_{}, linkMix_{};
    a_type_encoder_effect::LinearRamp match_{};  // the Level match switch: 0 off, 1 on (never in the reference status)
    a_type_encoder_effect::LevelMatch levelMatch_{};
    double matchFactor_ = 1.0;  // f at the last processed sample
    double matchedRate_ = 0.0;  // the rate and channel count Level match was last prepared for
    int matchedChannels_ = 0;
    std::array<a_type_encoder_effect::LinearRamp, 4> bandGains_{};
    Status status_{};
    a_type_encoder_effect::MeterAccumulator meters_{};
    a_type_encoder_effect::MeterRing meterRing_{};
    std::atomic<bool> clearRequested_{false};
    static_assert(std::atomic<bool>::is_always_lock_free, "the clear request is read on the audio path");
};

}  // namespace acfx

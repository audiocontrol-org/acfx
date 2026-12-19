// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-configuration.h: the A-type encoder effect's latched configuration, the pending
// values it is built from, and the linear ramp (core effect plan
// docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 4; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §4, §6, record §6b).
//
// Models:
//   - PendingParameters: one plain value per parameter (kATypeEncoderParams order), written by any
//     thread, lock-free, a seqlock. A write is a transaction: begin (the writer count up, then a
//     release fence, so a reader that sees any of the values also sees the count), the values
//     (relaxed), commit (the generation up, release; the count down, release). The audio thread
//     latches only a whole set: it reads the count and the generation (acquire), the values
//     (relaxed), then an acquire fence, then the count and the generation again; it keeps the set
//     only if no writer was active and the generation is unchanged (otherwise it tries again at
//     the next block). A preset is one transaction, so no block ever runs a partial preset (record
//     §6b). snapshot() (prepare) retries the same read until it is consistent and marks that
//     generation latched, so a commit after it is latched at the next block, never lost;
//   - snapToReference: a continuous value within 1e-5 of its range of its reference position is
//     that position (a host's normalized default, as float, lands a rounding away from it);
//   - sanitize: each plain value inside its descriptor's range (clamped), and a NaN replaced by the
//     descriptor's default, so no value set by a host or a caller can put a NaN out or leave the
//     configuration disagreeing with what the engine runs;
//   - Configuration: the band mask, the Input, Output and band gains as linear factors, Amount as
//     a factor (percent/100), the timing factor, link, Reference (dBFS), bypass and Level match,
//     from one set of plain values (sanitized, then snapped);
//   - referencePositions: every control with a reference position at it, the Stereo link aside
//     (the effect judges it with the channel count, design §4.3); Level match has none;
//   - LinearRamp: a value moving linearly to its target over a fixed number of samples N (20 ms,
//     design §6), restarting from where it is when the target changes: from v0, the j-th sample
//     after the change is v0 + (j/N)·(target − v0), computed afresh each sample (no accumulated
//     step), and exactly the target from j = N. Asking again for the target it is already heading
//     to (or at) changes nothing, so a latch of other parameters never bends a ramp in flight.
// Omits: what the effect does with each value (a-type-encoder-effect.h).
// Real-time: nothing here allocates, locks or throws.

#include "effects/a-type-encoder/a-type-encoder-calibration.h"
#include "effects/a-type-encoder/a-type-encoder-parameters.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace acfx::a_type_encoder_effect {

// The reference-position tolerance: a fraction of a parameter's range.
inline constexpr float kReferenceTolerance = 1e-5f;

inline float snapToReference(std::size_t p, float plain) noexcept {
    const ParameterDescriptor& d = kATypeEncoderParams[p];
    if (d.kind != ParamKind::continuous || !hasReferencePosition(p)) return plain;
    const float ref = kATypeReferencePositions[p];
    return std::fabs(plain - ref) <= kReferenceTolerance * (d.max - d.min) ? ref : plain;
}

using PlainValues = std::array<float, kATypeParamCount>;

inline PlainValues defaultValues() noexcept {
    PlainValues v{};
    for (std::size_t p = 0; p < v.size(); ++p) v[p] = kATypeEncoderParams[p].defaultValue;
    return v;
}

class PendingParameters {
public:
    PendingParameters() noexcept { store(defaultValues()); }

    // One parameter, as its own transaction.
    void write(std::size_t p, float plain) noexcept {
        begin();
        bits_[p].store(toBits(plain), std::memory_order_relaxed);
        commit();
    }
    // Every parameter, as one transaction (a preset recall).
    void writeAll(const PlainValues& v) noexcept {
        begin();
        for (std::size_t p = 0; p < v.size(); ++p) bits_[p].store(toBits(v[p]), std::memory_order_relaxed);
        commit();
    }
    // The parameters `which` selects, as one transaction (a preset recall, which leaves Bypass).
    template <typename Which>
    void writeWhere(const PlainValues& v, Which which) noexcept {
        begin();
        for (std::size_t p = 0; p < v.size(); ++p)
            if (which(p)) bits_[p].store(toBits(v[p]), std::memory_order_relaxed);
        commit();
    }
    // The audio thread: true, with the whole set in `out`, when something was committed since the
    // last latch and no transaction overlapped the read.
    bool latch(PlainValues& out) noexcept {
        PlainValues v{};
        std::uint64_t g = 0;
        if (!tryRead(v, g) || g == latched_) return false;
        latched_ = g;
        out = v;
        return true;
    }
    // A consistent set (retried until no transaction overlaps the read), its generation marked
    // latched (prepare; not real-time).
    PlainValues snapshot() noexcept {
        PlainValues v{};
        std::uint64_t g = 0;
        while (!tryRead(v, g)) {
        }
        latched_ = g;
        return v;
    }

private:
    void begin() noexcept {
        writers_.fetch_add(1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
    }
    void commit() noexcept {
        generation_.fetch_add(1, std::memory_order_release);
        writers_.fetch_sub(1, std::memory_order_release);
    }
    // One read of the whole set; false when a transaction was active or committed during it.
    bool tryRead(PlainValues& v, std::uint64_t& g) const noexcept {
        if (writers_.load(std::memory_order_acquire) != 0) return false;
        g = generation_.load(std::memory_order_acquire);
        for (std::size_t p = 0; p < v.size(); ++p) v[p] = fromBits(bits_[p].load(std::memory_order_relaxed));
        std::atomic_thread_fence(std::memory_order_acquire);
        if (writers_.load(std::memory_order_acquire) != 0) return false;
        return generation_.load(std::memory_order_acquire) == g;
    }
    void store(const PlainValues& v) noexcept {
        for (std::size_t p = 0; p < v.size(); ++p) bits_[p].store(toBits(v[p]), std::memory_order_relaxed);
    }
    static std::uint32_t toBits(float f) noexcept {
        std::uint32_t u = 0;
        std::memcpy(&u, &f, sizeof u);
        return u;
    }
    static float fromBits(std::uint32_t u) noexcept {
        float f = 0.0f;
        std::memcpy(&f, &u, sizeof f);
        return f;
    }

    std::array<std::atomic<std::uint32_t>, kATypeParamCount> bits_{};
    std::atomic<std::uint32_t> writers_{0};
    std::atomic<std::uint64_t> generation_{0};
    std::uint64_t latched_ = 0;  // the audio thread's own
};

struct Configuration {
    std::array<bool, 4> bandsOn{false, false, true, true};
    double inputGain = 1.0, outputGain = 1.0, amount = 1.0, timing = 1.0;
    std::array<double, 4> bandGains{1.0, 1.0, 1.0, 1.0};
    double referenceDbfs = -18.0, inputDb = 0.0;
    bool linked = false, bypass = false;
    // Level match (plan 2026-12-19-a-type-encoder-level-match): the NR-out side follows the
    // encoded loudness.
    bool levelMatch = true;
    // Every control with a reference position at it, the Stereo link aside (its reference, off,
    // matters only in stereo: the effect checks it with the channel count, design §4.3).
    bool referencePositions = true;
};

// A plain value inside its descriptor's range; NaN becomes the descriptor's default.
inline float sanitize(std::size_t p, float plain) noexcept {
    const ParameterDescriptor& d = kATypeEncoderParams[p];
    if (std::isnan(plain)) return d.defaultValue;
    return plain < d.min ? d.min : plain > d.max ? d.max : plain;
}

inline Configuration configurationFrom(const PlainValues& raw) noexcept {
    PlainValues v{};
    for (std::size_t p = 0; p < v.size(); ++p) v[p] = snapToReference(p, sanitize(p, raw[p]));
    Configuration c;
    for (std::size_t b = 0; b < 4; ++b) {
        c.bandsOn[b] = v[kATypeBand1 + b] >= 0.5f;
        c.bandGains[b] = decibelsToFactor(v[kATypeBand1Gain + b]);
    }
    c.inputDb = v[kATypeInput];
    c.inputGain = decibelsToFactor(v[kATypeInput]);
    c.outputGain = decibelsToFactor(v[kATypeOutput]);
    c.referenceDbfs = v[kATypeReference];
    c.amount = static_cast<double>(v[kATypeAmount]) / 100.0;
    c.timing = v[kATypeTiming];
    c.linked = v[kATypeStereoLink] >= 0.5f;
    c.bypass = v[kATypeBypass] >= 0.5f;
    c.levelMatch = v[kATypeLevelMatch] >= 0.5f;
    c.referencePositions = true;
    for (std::size_t p = 0; p < v.size(); ++p)
        if (hasReferencePosition(p) && p != kATypeStereoLink && v[p] != kATypeReferencePositions[p]) c.referencePositions = false;
    return c;
}

class LinearRamp {
public:
    // Settled at v.
    void set(double v) noexcept {
        value_ = target_ = start_ = v;
        total_ = done_ = 0;
    }
    // Toward v over `samples` from the current value (no ramp when already there or samples < 1).
    void moveTo(double v, int samples) noexcept {
        if (v == target_) return;
        target_ = v;
        if (samples < 1 || v == value_) {
            set(v);
            return;
        }
        start_ = value_;
        total_ = samples;
        done_ = 0;
    }
    // The value for the next sample.
    double next() noexcept {
        if (total_ > 0) {
            if (++done_ >= total_) {
                value_ = target_;
                total_ = done_ = 0;
            } else {
                value_ = start_ + (static_cast<double>(done_) / total_) * (target_ - start_);
            }
        }
        return value_;
    }
    double value() const noexcept { return value_; }
    bool ramping() const noexcept { return total_ > 0; }

private:
    double value_ = 0.0, target_ = 0.0, start_ = 0.0;
    int total_ = 0, done_ = 0;
};

}  // namespace acfx::a_type_encoder_effect

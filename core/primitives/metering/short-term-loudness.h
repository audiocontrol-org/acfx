// SPDX-License-Identifier: MIT
#pragma once

// Short-term loudness (3 s window) in LUFS, per ITU-R BS.1770 / EBU R128: each
// channel is K-weighted, squared and summed into 100 ms hops; the reading is
// -0.691 + 10*log10 of the sum over channels of the mean square over the last
// 30 hops (fewer until 30 have filled). Channel weights are all 1 (no surround
// weighting) and there is no gating: this is the short-term value, not the
// integrated one. The caller drives it per sample: push() once per channel, then
// endSample() once. Hops are counted in samples, so grouping into blocks cannot
// change the result. push/endSample/lufs are noexcept and allocation-free; the
// storage is fixed at compile time. Contract: push()'s channel must be in
// 0..channels-1 as given to prepare(); it is unchecked in the noexcept hot path. Portable core: stdlib only.

#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "primitives/metering/k-weighting.h"

namespace acfx::metering {

template <int MaxChannels>
class ShortTermLoudness {
    static_assert(MaxChannels > 0, "ShortTermLoudness needs at least one channel");

public:
    static constexpr int kHopsInWindow = 30;
    static constexpr double kSilenceMeanSquare = 1e-20;

    // Throws std::invalid_argument for a bad rate or a channel count outside 1..MaxChannels.
    void prepare(double sampleRate, int channels) {
        if (channels < 1 || channels > MaxChannels)
            throw std::invalid_argument("ShortTermLoudness: channel count out of range");
        if (!(sampleRate > 0.0))
            throw std::invalid_argument("ShortTermLoudness: sample rate must be positive");
        const long hop = std::lround(0.1 * sampleRate);
        if (hop < 1)
            throw std::invalid_argument("ShortTermLoudness: sample rate too low for a 100 ms hop");
        for (int c = 0; c < channels; ++c) filters_[static_cast<std::size_t>(c)].prepare(sampleRate);
        channels_ = channels;
        hopLength_ = static_cast<int>(hop);
        reset();
    }

    void reset() noexcept {
        for (auto& f : filters_) f.reset();
        for (auto& ring : hopSums_) ring.fill(0.0);
        current_.fill(0.0);
        samplesInHop_ = 0;
        writeIndex_ = 0;
        filledHops_ = 0;
        hopEnded_ = false;
    }

    void push(int channel, double x) noexcept {
        const auto c = static_cast<std::size_t>(channel);
        const double y = filters_[c].process(x);
        current_[c] += y * y;
    }

    void endSample() noexcept {
        hopEnded_ = false;
        if (++samplesInHop_ < hopLength_) return;
        for (int c = 0; c < channels_; ++c) {
            const auto i = static_cast<std::size_t>(c);
            hopSums_[i][static_cast<std::size_t>(writeIndex_)] = current_[i];
            current_[i] = 0.0;
        }
        writeIndex_ = (writeIndex_ + 1) % kHopsInWindow;
        if (filledHops_ < kHopsInWindow) ++filledHops_;
        samplesInHop_ = 0;
        hopEnded_ = true;
    }

    bool hasReading() const noexcept { return filledHops_ > 0; }

    double lufs() const noexcept {
        if (filledHops_ == 0) return -std::numeric_limits<double>::infinity();
        const double samples = static_cast<double>(filledHops_) * static_cast<double>(hopLength_);
        double sum = 0.0;
        for (int c = 0; c < channels_; ++c) {
            double s = 0.0;
            for (int h = 0; h < filledHops_; ++h) s += hopSums_[static_cast<std::size_t>(c)][static_cast<std::size_t>(h)];
            sum += s / samples;
        }
        // The weighting filters' tails never reach exactly zero, so a window of
        // digital silence still holds ~1e-26 of ring-down; anything under -200 LUFS
        // (far below any representable signal) reads as silence.
        if (!(sum > kSilenceMeanSquare)) return -std::numeric_limits<double>::infinity();
        return -0.691 + 10.0 * std::log10(sum);
    }

    bool hopEnded() const noexcept { return hopEnded_; }

    // Calls fn(double) on every state value of the prepared channels: the weighting filters', the
    // running hop sums and the ring of hop sums.
    template <class Fn>
    void visitState(Fn&& fn) const {
        for (int c = 0; c < channels_; ++c) {
            const auto i = static_cast<std::size_t>(c);
            filters_[i].visitState(fn);
            fn(current_[i]);
            for (const double s : hopSums_[i]) fn(s);
        }
    }

private:
    std::array<KWeighting, MaxChannels> filters_{};
    std::array<std::array<double, kHopsInWindow>, MaxChannels> hopSums_{};
    std::array<double, MaxChannels> current_{};
    int channels_ = 1;
    int hopLength_ = 1;
    int samplesInHop_ = 0;
    int writeIndex_ = 0;
    int filledHops_ = 0;
    bool hopEnded_ = false;
};

}  // namespace acfx::metering

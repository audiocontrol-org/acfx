// SPDX-License-Identifier: GPL-3.0-or-later
#include "meter-display.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace acfx::plugin {

namespace {

constexpr double kNegInf = -std::numeric_limits<double>::infinity();

double rmsDbfs(double sumSquares, long long samples) noexcept {
    if (samples <= 0 || !(sumSquares > 0.0)) return kNegInf;
    return 10.0 * std::log10(2.0 * sumSquares / static_cast<double>(samples));
}

double peakDbfs(float peak) noexcept {
    return peak > 0.0f ? 20.0 * std::log10(static_cast<double>(peak)) : kNegInf;
}

}  // namespace

MeterReading combineFrames(span<const a_type_encoder_effect::MeterFrame> frames) {
    MeterReading r{};
    r.failedChannel = -1;
    r.frames = static_cast<int>(frames.size());
    if (frames.size() == 0) {
        r.inputDbfs = r.outputDbfs = r.inputPeakDbfs = r.outputPeakDbfs = r.cardDbfs = kNegInf;
        r.warning = a_type_encoder_effect::RealtimeWarning::unmeasured;
        return r;
    }
    long long samples = 0;
    double inSum = 0.0, outSum = 0.0, cardSum = 0.0;
    float inPeak = 0.0f, outPeak = 0.0f;
    for (const a_type_encoder_effect::MeterFrame& f : frames) {
        samples += f.samples;
        inSum += f.inputSumSquares;
        outSum += f.outputSumSquares;
        cardSum += f.cardSumSquares;
        inPeak = std::max(inPeak, f.inputPeak);
        outPeak = std::max(outPeak, f.outputPeak);
        for (std::size_t b = 0; b < 4; ++b)
            r.bandCompression[b] = std::max(r.bandCompression[b], static_cast<double>(f.bandCompression[b]));
    }
    r.inputDbfs = rmsDbfs(inSum, samples);
    r.outputDbfs = rmsDbfs(outSum, samples);
    r.cardDbfs = rmsDbfs(cardSum, samples);
    r.inputPeakDbfs = peakDbfs(inPeak);
    r.outputPeakDbfs = peakDbfs(outPeak);
    const a_type_encoder_effect::MeterFrame& newest = frames[frames.size() - 1];
    r.reference = newest.reference;
    r.warning = newest.warning;
    r.failed = newest.failed;
    r.failedChannel = newest.failedChannel;
    r.channelMismatch = newest.channelMismatch;
    r.levelMatchDb = newest.levelMatchDb;
    r.levelMatchOn = newest.levelMatchOn;
    r.levelMatchClamped = newest.levelMatchClamped;
    return r;
}

double VuBallistics::step(double levelDb, double dtSeconds) noexcept {
    if (!(dtSeconds > 0.0)) return value();
    // The held input amplitude; -inf (silence) and NaN are 0, below the floor.
    const double x = levelDb > kFloorDb ? std::pow(10.0, levelDb / 20.0) : 0.0;
    // Exact step of the critically damped system towards the held input x: with d = a - x,
    // d(t) = (d0 + (v0 + d0/tau)·t)·e^(-t/tau), v(t) = (v0 - (v0 + d0/tau)·t/tau)·e^(-t/tau).
    const double d0 = a_ - x;
    const double k = v_ + d0 / kTauSeconds;
    const double e = std::exp(-dtSeconds / kTauSeconds);
    a_ = x + (d0 + k * dtSeconds) * e;
    v_ = (v_ - k * dtSeconds / kTauSeconds) * e;
    return value();
}

double VuBallistics::value() const noexcept {
    // Piecewise-held inputs can carry the amplitude briefly below the target (even below 0 after
    // a fall): the reading is clamped to the floor.
    constexpr double kFloorAmplitude = 1.0e-6;  // 10^(kFloorDb/20)
    return a_ > kFloorAmplitude ? 20.0 * std::log10(a_) : kFloorDb;
}

double refMeterReading(double cardDbfs, double referenceDbfs) noexcept {
    return cardDbfs - referenceDbfs;
}

}  // namespace acfx::plugin

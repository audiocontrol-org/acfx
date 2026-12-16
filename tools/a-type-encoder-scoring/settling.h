#pragma once

// settling.h: the fixtures' settling rule for a steady-level run (host-side tool code, not core
// code).
//
// Models: the C3/C4 settling rule as the fixtures state it (provenance.method.settling;
//   validation-method.md, C3 and C4): 20-cycle windows; a point is settled when the AC RMS of
//   the window ending at the stop and of the window 20 cycles earlier agree within 0.2%; the
//   stop is 0.5 s, doubled to 1, 2 and 4 s until settled, trying only the stops that hold at
//   least 40 cycles. Each stop is moved down to the last whole-cycle boundary at or before it.
//   Two window measurements:
//   - for scoring (settleOverStops), the band-limited AC RMS of band-limited-rms.h, by the
//     operator's ruling of 2026-12-16 (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-
//     scoring.md, "Operator, 2026-12-16"; validation-method.md, C3): it measures both windows of
//     the settling test (confirmed by the operator, 2026-12-16) and gives the level. Content not
//     at a harmonic of the test frequency, such as a leftover transient, is left out of the
//     settling comparison as it is of the level;
//   - the TypeScript baseline's (cycleRms, windowRms, settledWindows): each whole cycle
//     [kT, (k+1)T] at 64 phases (j + 0.5)·T/64 by 4-point Catmull-Rom interpolation, the cycle's
//     own mean removed, a window being the RMS of its per-cycle values; samples before 0 s are
//     the rest, 0. It under-reads a sine at 48 kHz (5 kHz −0.019 dB, 9 kHz −0.18 dB, 15 kHz
//     −1.13 dB) and is kept for the figure printed beside each C3/C4 cell and for C6's own
//     settling flags (c6-timing.h), whose rule it is.
//   A point still unsettled at the last stop is returned with settled false, never dropped (the
//   caller reports it as a mismatch). The test scale (validation-method.md): a level of L dBV
//   is a sine whose pin 10 RMS is 10^(L/20) V, so gain is 20·log10(output AC RMS / 10^(L/20)).
// Omits: the encoder and the stimulus (the caller renders through a callback).
// Reference: tools/a-type-encoder-research/src/settled-run.ts (cycleRms, windowRms,
//   settledWindows, cycleBoundaryAtOrBefore, STOPS_SECONDS, SETTLE_RELATIVE, settledRun).

#include "a-type-encoder-scoring/band-limited-rms.h"

#include <cmath>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

inline constexpr double kStopsSeconds[] = {0.5, 1.0, 2.0, 4.0};
inline constexpr double kSettleRelative = 0.002;
inline constexpr int kWindowCycles = 20;
inline constexpr int kMinimumCyclesPerStop = 40;
inline constexpr int kPointsPerCycle = 64;
// Catmull-Rom reads two samples past the last point; the render runs this many past the stop.
inline constexpr std::size_t kTailSamples = 3;

namespace detail {

// 4-point Catmull-Rom interpolation between p1 and p2 at fraction u.
inline double catmullRom(double p0, double p1, double p2, double p3, double u) {
    return 0.5 * (2 * p1 + (p2 - p0) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u +
                  (3 * p1 - p0 - 3 * p2 + p3) * u * u * u);
}

inline void requirePositive(double value, const char* label) {
    if (!std::isfinite(value) || value <= 0) {
        throw std::invalid_argument(std::string(label) + " must be finite and greater than zero");
    }
}

}  // namespace detail

// AC RMS of whole cycle k, [kT, (k+1)T], sample 0 at 0 s; samples before 0 s are the rest, 0.
inline double cycleRms(std::span<const double> samples, double sampleRateHz, double frequencyHz, long k) {
    detail::requirePositive(sampleRateHz, "cycleRms: sampleRateHz");
    detail::requirePositive(frequencyHz, "cycleRms: frequencyHz");
    auto at = [&](long i) -> double {
        if (i < 0) {
            return 0.0;
        }
        if (static_cast<std::size_t>(i) >= samples.size()) {
            throw std::out_of_range("cycleRms: cycle " + std::to_string(k) + " needs sample " + std::to_string(i) +
                                    ", outside the " + std::to_string(samples.size()) + " rendered");
        }
        return samples[static_cast<std::size_t>(i)];
    };
    const double period = 1.0 / frequencyHz;
    double values[kPointsPerCycle];
    double mean = 0;
    for (int j = 0; j < kPointsPerCycle; ++j) {
        const double x = (static_cast<double>(k) * period + ((j + 0.5) * period) / kPointsPerCycle) * sampleRateHz;
        const double fl = std::floor(x);
        const long i = static_cast<long>(fl);
        const double v = detail::catmullRom(at(i - 1), at(i), at(i + 1), at(i + 2), x - fl);
        values[j] = v;
        mean += v;
    }
    mean /= kPointsPerCycle;
    double square = 0;
    for (double v : values) {
        square += (v - mean) * (v - mean);
    }
    return std::sqrt(square / kPointsPerCycle);
}

// AC RMS of `cycles` whole cycles ending at the cycle boundary stopSeconds: the RMS of the
// per-cycle AC RMS values. The stop must be a cycle boundary within 1e-9 s.
inline double windowRms(std::span<const double> samples, double sampleRateHz, double frequencyHz, double stopSeconds,
                        int cycles) {
    const double stopCycle = std::round(stopSeconds * frequencyHz);
    if (std::fabs(stopCycle / frequencyHz - stopSeconds) > 1e-9) {
        throw std::invalid_argument("windowRms: " + std::to_string(stopSeconds) + " s is not a cycle boundary at " +
                                    std::to_string(frequencyHz) + " Hz");
    }
    if (stopCycle - cycles < 0) {
        throw std::invalid_argument("windowRms: " + std::to_string(cycles) + " cycles do not fit before " +
                                    std::to_string(stopSeconds) + " s");
    }
    double s = 0;
    for (long k = static_cast<long>(stopCycle) - cycles; k < static_cast<long>(stopCycle); ++k) {
        const double r = cycleRms(samples, sampleRateHz, frequencyHz, k);
        s += r * r;
    }
    return std::sqrt(s / cycles);
}

struct WindowPair {
    // AC RMS of the 20 cycles ending at the stop.
    double rms;
    // |later − earlier| / earlier, the earlier window being the 20 cycles before.
    double relativeChange;
};

// The two adjacent 20-cycle windows ending at stopSeconds.
inline WindowPair settledWindows(std::span<const double> samples, double sampleRateHz, double frequencyHz,
                                 double stopSeconds) {
    const double last = windowRms(samples, sampleRateHz, frequencyHz, stopSeconds, kWindowCycles);
    const double earlier =
        windowRms(samples, sampleRateHz, frequencyHz, stopSeconds - kWindowCycles / frequencyHz, kWindowCycles);
    return {last, std::fabs(last - earlier) / earlier};
}

// The settling test: the two windows agree within 0.2%, inclusive.
inline bool settledBy(double relativeChange) { return relativeChange <= kSettleRelative; }

// The last whole-cycle boundary at or before t.
inline double cycleBoundaryAtOrBefore(double t, double frequencyHz) {
    return std::floor(t * frequencyHz + 1e-9) / frequencyHz;
}

// The nominal stops tried at this frequency: those holding at least 40 cycles, in order.
inline std::vector<double> stopsFor(double frequencyHz) {
    detail::requirePositive(frequencyHz, "stopsFor: frequencyHz");
    std::vector<double> out;
    for (double s : kStopsSeconds) {
        if (s * frequencyHz >= kMinimumCyclesPerStop) {
            out.push_back(s);
        }
    }
    if (out.empty()) {
        throw std::invalid_argument("stopsFor: no stop holds " + std::to_string(kMinimumCyclesPerStop) +
                                    " cycles at " + std::to_string(frequencyHz) + " Hz");
    }
    return out;
}

// The number of samples a render needs for the windows ending at the cycle-boundary stop.
inline std::size_t samplesNeededFor(double stopSeconds, double sampleRateHz) {
    return static_cast<std::size_t>(std::floor(stopSeconds * sampleRateHz)) + kTailSamples + 1;
}

struct SettledLevel {
    // Band-limited AC RMS of the 20 cycles ending at the stop (the scored level).
    double outputRms;
    bool settled;
    // |later − earlier| / earlier of the two band-limited windows.
    double relativeChange;
    // The stop used: the last tried, moved to a cycle boundary.
    double stopSeconds;
    // The TypeScript baseline's Catmull-Rom AC RMS of the same 20 cycles, for comparison only.
    double catmullRomRms;
};

// The settling rule over the stops, measured by the band-limited meter (its rate and frequency
// are the run's). renderTo(n) renders the run (continuing it, never restarting) until at least n
// samples exist and returns every sample rendered so far, sample 0 at 0 s.
template <class RenderTo>
SettledLevel settleOverStops(BandLimitedWindowMeter& meter, RenderTo&& renderTo) {
    const double sampleRateHz = meter.sampleRateHz();
    const double frequencyHz = meter.frequencyHz();
    detail::requirePositive(sampleRateHz, "settleOverStops: sampleRateHz");
    SettledLevel result{0, false, 0, 0, 0};
    for (double nominal : stopsFor(frequencyHz)) {
        const double stop = cycleBoundaryAtOrBefore(nominal, frequencyHz);
        const std::size_t need = samplesNeededFor(stop, sampleRateHz);
        const std::span<const double> samples = renderTo(need);
        if (samples.size() < need) {
            throw std::logic_error("settleOverStops: the render returned " + std::to_string(samples.size()) +
                                   " samples; " + std::to_string(need) + " were asked for");
        }
        const double last = meter.windowRms(samples, stop, kWindowCycles);
        const double earlier = meter.windowRms(samples, stop - kWindowCycles / frequencyHz, kWindowCycles);
        const double change = std::fabs(last - earlier) / earlier;
        result = {last, settledBy(change), change, stop,
                  windowRms(samples, sampleRateHz, frequencyHz, stop, kWindowCycles)};
        if (result.settled) {
            return result;
        }
    }
    return result;
}

// Gain on the test scale: output AC RMS against the pin 10 RMS of a level-L dBV sine, 10^(L/20) V.
inline double gainDbOnTestScale(double outputRms, double levelDbv) {
    return 20.0 * std::log10(outputRms / std::pow(10.0, levelDbv / 20.0));
}

}  // namespace acfx::tools::a_type_encoder_scoring

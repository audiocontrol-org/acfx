#pragma once

// small-signal.h: P10, C1's rendered small-signal runs (host-side tool code, not core code). C2
// reads its taps from the same runs and C5 is derived from C1's runs.
//
// Models: validation-method.md, "C1: small-signal frequency response", decided by the operator
//   as P10 (docs/a-type-encoder/research/README.md, row P10), with plan
//   docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, decision 1, and the
//   operator's rulings of 2026-12-16:
//   - the measurement: amplitude and phase by a least-squares sine fit with a constant at the
//     known frequency, x[n] ≈ c + a·cos(ωn) + b·sin(ωn), ω = 2π·f/fs, n the absolute sample
//     index (so every tap of a run shares one phase reference), over the samples whose times lie
//     in the 20 whole cycles ending at the stop; the phasor is a − j·b (x = Re(X·e^(jωn)) + c).
//     The fit is exact for a sinusoid at f whatever the window's alignment to the sample grid;
//     when the window is a whole number of samples per 20 cycles it equals the single-bin DFT,
//     (2/N)·Σ x[n]·e^(−jωn). A ratio of two taps' phasors gives magnitude (dB) and phase (deg);
//   - the level rule: each C1 grid frequency is driven at −80 dBV; the run is accepted as
//     small-signal only if the −90 dBV run's magnitude agrees with it within 0.01 dB; otherwise
//     the pair moves down 10 dB (−90 against −100), and so on; a frequency whose pairs never
//     agree by −140 dBV (the last pair is −130 against −140) is a mismatch with that reason.
//     The level used is the upper level of the agreeing pair, and its run is the one read. Each
//     level is measured once;
//   - an unsettled run (the C3/C4 settling rule not holding by the last stop) is a mismatch
//     with its reason stated, as C6 treats an unsettled run; the rule goes no lower.
// Omits: rendering the runs (the caller's, through a callback).
// Reference: none in the TypeScript scorer, which scores C1, C2 and C5 on the analog
//   smallSignal (src/plausibility-ac.ts); README.md's P10 row says the rule "has not yet been
//   exercised on a rendered run".

#include "a-type-encoder-scoring/band-limited-rms.h"

#include <cmath>
#include <complex>
#include <charconv>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <system_error>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

inline constexpr double kSmallSignalStartDbv = -80.0;
inline constexpr double kSmallSignalStepDb = 10.0;
inline constexpr double kSmallSignalLowestDbv = -140.0;
inline constexpr double kSmallSignalAgreementDb = 0.01;
inline constexpr int kSmallSignalCycles = 20;

struct SineFit {
    double constant;
    // Peak phasor, x[n] ≈ Re(phasor·e^(jωn)) + constant, n the absolute sample index.
    std::complex<double> phasor;
};

// The least-squares sine fit with a constant over samples [first, first + count), absolute indices.
inline SineFit fitSineAt(std::span<const double> samples, double sampleRateHz, double frequencyHz,
                         std::size_t first, std::size_t count) {
    if (!(frequencyHz > 0) || !(frequencyHz < sampleRateHz / 2)) {
        throw std::invalid_argument("fitSineAt: the frequency must lie between 0 and Nyquist");
    }
    if (count < 3 || first + count > samples.size()) {
        throw std::out_of_range("fitSineAt: samples " + std::to_string(first) + " to " +
                                std::to_string(first + count) + " for a fit, " + std::to_string(samples.size()) +
                                " rendered");
    }
    const double omega = 2.0 * std::numbers::pi * frequencyHz / sampleRateHz;
    // Normal equations for [c, a, b].
    double g[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    double r[3] = {0, 0, 0};
    for (std::size_t n = first; n < first + count; ++n) {
        const double y = samples[n];
        if (!std::isfinite(y)) {
            throw std::invalid_argument("fitSineAt: sample " + std::to_string(n) + " is not finite");
        }
        const double cs = std::cos(omega * static_cast<double>(n));
        const double sn = std::sin(omega * static_cast<double>(n));
        const double col[3] = {1.0, cs, sn};
        for (int i = 0; i < 3; ++i) {
            r[i] += col[i] * y;
            for (int j = 0; j < 3; ++j) g[i][j] += col[i] * col[j];
        }
    }
    // Gaussian elimination with partial pivoting on the 3×3 system.
    int perm[3] = {0, 1, 2};
    for (int k = 0; k < 3; ++k) {
        int p = k;
        for (int i = k + 1; i < 3; ++i) {
            if (std::fabs(g[perm[i]][k]) > std::fabs(g[perm[p]][k])) p = i;
        }
        std::swap(perm[k], perm[p]);
        const double pivot = g[perm[k]][k];
        if (!(std::fabs(pivot) > 0) || !std::isfinite(pivot)) {
            throw std::runtime_error("fitSineAt: singular normal equations");
        }
        for (int i = k + 1; i < 3; ++i) {
            const double f = g[perm[i]][k] / pivot;
            for (int j = k; j < 3; ++j) g[perm[i]][j] -= f * g[perm[k]][j];
            r[perm[i]] -= f * r[perm[k]];
        }
    }
    double x[3];
    for (int k = 2; k >= 0; --k) {
        double s = r[perm[k]];
        for (int j = k + 1; j < 3; ++j) s -= g[perm[k]][j] * x[j];
        x[k] = s / g[perm[k]][k];
    }
    return {x[0], std::complex<double>(x[1], -x[2])};
}

// The fit over the 20 whole cycles ending at stopSeconds.
inline SineFit fitSineOverCycles(std::span<const double> samples, double sampleRateHz, double frequencyHz,
                                 double stopSeconds) {
    const SampleWindow w = sampleWindow(sampleRateHz, frequencyHz, stopSeconds, kSmallSignalCycles);
    return fitSineAt(samples, sampleRateHz, frequencyHz, w.first, w.count);
}

struct TransferPoint {
    double magnitudeDb;
    double phaseDeg;  // principal value, (−180, 180]
};

// One tap against another: 20·log10|num/den| and arg(num/den).
inline TransferPoint transferOf(const SineFit& numerator, const SineFit& denominator) {
    if (std::abs(denominator.phasor) == 0.0) {
        throw std::invalid_argument("transferOf: the denominator's amplitude is zero");
    }
    const std::complex<double> h = numerator.phasor / denominator.phasor;
    return {20.0 * std::log10(std::abs(h)), std::arg(h) * 180.0 / std::numbers::pi};
}

// A number in its shortest round-trip form (−90, 0.004, 4), for reasons and messages.
inline std::string shortNumber(double v) {
    char buffer[32];
    const std::to_chars_result r = std::to_chars(buffer, buffer + sizeof buffer, v);
    if (r.ec != std::errc()) {
        throw std::runtime_error("shortNumber: cannot format the number");
    }
    return std::string(buffer, r.ptr);
}

// One pair the rule compared: the upper level, the lower level and |magnitude difference|, dB.
struct LevelPair {
    double upperDbv;
    double lowerDbv;
    double differenceDb;
};

template <class Measurement>
struct SmallSignalOutcome {
    // True when a pair agreed; false is a mismatch with `reason`.
    bool accepted = false;
    // The level used (the upper level of the agreeing pair), when accepted.
    std::optional<double> levelDbv;
    // The run at the level used, when accepted.
    std::optional<Measurement> measurement;
    // Every pair compared, in order.
    std::vector<LevelPair> pairs;
    std::string reason;
};

// The level rule. measureAt(levelDbv) renders one run at that level and returns its
// measurement, which carries `magnitudeDb` (C1's pin 4 / pin 10 magnitude), `settled`,
// `relativeChange` and `stopSeconds` (the settling rule's outcome).
template <class Measurement, class MeasureAt>
SmallSignalOutcome<Measurement> applySmallSignalLevelRule(MeasureAt&& measureAt) {
    std::map<double, Measurement> runs;
    auto run = [&](double level) -> const Measurement& {
        auto it = runs.find(level);
        if (it == runs.end()) {
            it = runs.emplace(level, measureAt(level)).first;
        }
        return it->second;
    };
    SmallSignalOutcome<Measurement> out;
    for (double upper = kSmallSignalStartDbv; upper - kSmallSignalStepDb >= kSmallSignalLowestDbv;
         upper -= kSmallSignalStepDb) {
        const double lower = upper - kSmallSignalStepDb;
        for (double level : {upper, lower}) {
            const Measurement& m = run(level);
            if (!m.settled) {
                out.reason = "small-signal mismatch: the run at " + shortNumber(level) +
                             " dBV did not settle (relative change " + shortNumber(m.relativeChange) + " at the " +
                             shortNumber(m.stopSeconds) + " s stop)";
                return out;
            }
            if (!std::isfinite(m.magnitudeDb)) {
                throw std::runtime_error("small-signal level rule: the run at " + shortNumber(level) +
                                         " dBV has a non-finite magnitude");
            }
        }
        const double difference = std::fabs(run(upper).magnitudeDb - run(lower).magnitudeDb);
        out.pairs.push_back({upper, lower, difference});
        if (difference <= kSmallSignalAgreementDb) {
            out.accepted = true;
            out.levelDbv = upper;
            out.measurement = run(upper);
            return out;
        }
    }
    out.reason = "small-signal mismatch: no pair of runs 10 dB apart agreed within 0.01 dB in magnitude by −140 dBV";
    return out;
}

}  // namespace acfx::tools::a_type_encoder_scoring

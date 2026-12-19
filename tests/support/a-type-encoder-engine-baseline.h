// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-engine-baseline.h: the real-time engine's bit-identity baseline for the core
// effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md, Task 0; design
// docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md §12).
//
// Models: the engine as it stood before the plan, kept as a frozen side-by-side copy of its
//   headers (tests/core/frozen/a-type-encoder-engine-dec968a/, namespace
//   acfx::frozen::a_type_encoder_engine_dec968a), run beside the live engine on one machine; no
//   stored bytes or hashes (the repo's platform-ulp note: libm and FMA differ across machines).
//   The copy includes the shared headers the engine reads too (dsp/span.h and the circuit models
//   diode, forward-active BJT, junction limit and node, as dsp-span.h and circuit-*.h; review,
//   2026-12-17), so a change to a junction law is caught.
//   - the inputs, each at the rate it runs at (pin 10, volts):
//     - the C3 ramp: a 1 kHz sine whose level rises linearly in dB from −60 to +15 dBV RMS over
//       0.4 s (the static curve's whole range);
//     - noise: 0.2 s of uniform white noise at −20 dBV RMS, from a fixed xorshift64 seed;
//     - the C6 step: a 1 kHz sine at −50 dBV RMS for 0.1 s, then −10 dBV RMS for 0.2 s,
//       phase-continuous;
//   - a run records, per sample, the three taps (tp33, pin 8, pin 4) and the four control
//     voltages (quiet NaN for an off band, as the engine reports them), and the status at the end;
//   - two runs are the same when every recorded double has the same 64 bits (NaN payloads
//     included), and the statuses agree.
// Omits: the effect's mapping (Task 4 onwards); the lab (its own bit-identity tests).
// Reference: core/labs/a-type-encoder/realtime-encoder.h at dec968a (since promoted to
//   core/primitives/a-type-encoder/).

#include "core/frozen/a-type-encoder-engine-dec968a/realtime-encoder.h"
#include "primitives/a-type-encoder/realtime-encoder.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace acfx::test_support::a_type_encoder_engine_baseline {

namespace live = acfx::a_type_encoder;
namespace frozen = acfx::frozen::a_type_encoder_engine_dec968a;

// The rates generated before the plan, and the seven line configurations then generated.
inline constexpr std::array<double, 6> kBaselineRatesHz{44100.0, 48000.0, 64000.0, 96000.0, 192000.0, 320000.0};
inline constexpr std::array<std::array<bool, 4>, 7> kBaselineMasks{{
    {true, true, true, true},      // stock
    {false, false, true, true},    // studio trick
    {false, false, false, false},  // all off
    {true, false, false, false},   // band 1 alone
    {false, true, false, false},   // band 2 alone
    {false, false, true, false},   // band 3 alone
    {false, false, false, true},   // band 4 alone
}};
inline constexpr std::array<bool, 4> kStock{true, true, true, true};

enum class BaselineInput { c3Ramp, noise, c6Step };

inline const char* inputName(BaselineInput input) {
    switch (input) {
        case BaselineInput::c3Ramp: return "C3 ramp";
        case BaselineInput::noise: return "noise";
        case BaselineInput::c6Step: return "C6 step";
    }
    return "?";
}

inline double rmsVolts(double dbv) { return std::pow(10.0, dbv / 20.0); }

// The input at a rate (header); seconds scales the noise's length (the default 0.2 s).
inline std::vector<double> renderInput(BaselineInput input, double rateHz, double noiseSeconds = 0.2) {
    constexpr double kPi = 3.14159265358979323846;
    std::vector<double> x;
    switch (input) {
        case BaselineInput::c3Ramp: {
            const long n = std::lround(0.4 * rateHz);
            for (long i = 0; i < n; ++i) {
                const double dbv = -60.0 + 75.0 * static_cast<double>(i) / static_cast<double>(n);
                x.push_back(std::sqrt(2.0) * rmsVolts(dbv) * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / rateHz));
            }
            break;
        }
        case BaselineInput::noise: {
            const long n = std::lround(noiseSeconds * rateHz);
            std::uint64_t s = 0x9E3779B97F4A7C15ull;
            const double half = rmsVolts(-20.0) * std::sqrt(3.0);  // uniform on [−a, a] has RMS a/√3
            for (long i = 0; i < n; ++i) {
                s ^= s << 13;
                s ^= s >> 7;
                s ^= s << 17;
                const double u = static_cast<double>(s >> 11) * (1.0 / 9007199254740992.0);  // [0, 1)
                x.push_back(half * (2.0 * u - 1.0));
            }
            break;
        }
        case BaselineInput::c6Step: {
            const long n = std::lround(0.3 * rateHz), at = std::lround(0.1 * rateHz);
            for (long i = 0; i < n; ++i) {
                const double level = i < at ? rmsVolts(-50.0) : rmsVolts(-10.0);
                x.push_back(std::sqrt(2.0) * level * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / rateHz));
            }
            break;
        }
    }
    return x;
}

struct EngineRun {
    std::array<std::vector<double>, 3> taps;          // tp33, pin 8, pin 4
    std::array<std::vector<double>, 4> controlVolts;  // bands 1-4
    int failure = 0;                                  // the status's SolveFailure, as an integer
    int failingBand = 0;
    std::int64_t failingSample = 0;
};

template <class Encoder>
void recordSample(EngineRun& r, const Encoder& enc, double tp33, double pin8, double pin4) {
    r.taps[0].push_back(tp33);
    r.taps[1].push_back(pin8);
    r.taps[2].push_back(pin4);
    for (int b = 1; b <= 4; ++b) r.controlVolts[static_cast<std::size_t>(b - 1)].push_back(enc.controlVolts(b));
}

inline const live::LimiterTables& liveLimiterTables() {
    static const live::LimiterTables t = [] {
        live::LimiterTables v;
        v.build();
        return v;
    }();
    return t;
}
inline const live::StringTables& liveStringTables() {
    static const live::StringTables t = [] {
        live::StringTables v;
        v.build();
        return v;
    }();
    return t;
}
inline const frozen::LimiterTables& frozenLimiterTables() {
    static const frozen::LimiterTables t = [] {
        frozen::LimiterTables v;
        v.build();
        return v;
    }();
    return t;
}
inline const frozen::StringTables& frozenStringTables() {
    static const frozen::StringTables t = [] {
        frozen::StringTables v;
        v.build();
        return v;
    }();
    return t;
}

// The frozen engine on an input (vector: the AVX2 path, else the scalar).
inline EngineRun runFrozen(double rateHz, const std::array<bool, 4>& mask, bool vector, const std::vector<double>& pin10) {
    frozen::RealtimeEncoder enc;
    enc.prepare(rateHz, mask, frozenLimiterTables(), frozenStringTables(), frozen::RealtimeNewtonOptions{},
                vector ? frozen::RealtimeEnginePath::vector : frozen::RealtimeEnginePath::scalar);
    EngineRun r;
    for (double x : pin10) {
        const frozen::EncoderTaps t = enc.processSample(x);
        recordSample(r, enc, t.tp33, t.pin8, t.pin4);
    }
    r.failure = static_cast<int>(enc.status().first.failure);
    r.failingBand = enc.status().first.band;
    r.failingSample = enc.status().first.sampleIndex;
    return r;
}

// The live engine on an input; configure(encoder) runs after prepare (the hooks' settings).
template <class Configure>
EngineRun runLive(double rateHz, const std::array<bool, 4>& mask, bool vector, const std::vector<double>& pin10,
                  Configure configure) {
    live::RealtimeEncoder enc;
    enc.prepare(rateHz, mask, liveLimiterTables(), liveStringTables(), live::RealtimeNewtonOptions{},
                vector ? live::RealtimeEnginePath::vector : live::RealtimeEnginePath::scalar);
    configure(enc);
    EngineRun r;
    for (double x : pin10) {
        const live::EncoderTaps t = enc.processSample(x);
        recordSample(r, enc, t.tp33, t.pin8, t.pin4);
    }
    r.failure = static_cast<int>(enc.status().first.failure);
    r.failingBand = enc.status().first.band;
    r.failingSample = enc.status().first.sampleIndex;
    return r;
}
inline EngineRun runLive(double rateHz, const std::array<bool, 4>& mask, bool vector, const std::vector<double>& pin10) {
    return runLive(rateHz, mask, vector, pin10, [](live::RealtimeEncoder&) {});
}

inline bool sameBits(double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; }

// The first difference between two runs ("" when they are the same bit for bit).
inline std::string firstDifference(const EngineRun& a, const EngineRun& b) {
    static const char* const tapNames[3] = {"tp33", "pin 8", "pin 4"};
    for (std::size_t c = 0; c < 3; ++c) {
        if (a.taps[c].size() != b.taps[c].size()) return std::string(tapNames[c]) + ": lengths differ";
        for (std::size_t n = 0; n < a.taps[c].size(); ++n) {
            if (!sameBits(a.taps[c][n], b.taps[c][n])) {
                return std::string(tapNames[c]) + " at sample " + std::to_string(n) + ": " + std::to_string(a.taps[c][n]) +
                       " against " + std::to_string(b.taps[c][n]);
            }
        }
    }
    for (std::size_t band = 0; band < 4; ++band) {
        for (std::size_t n = 0; n < a.controlVolts[band].size(); ++n) {
            if (!sameBits(a.controlVolts[band][n], b.controlVolts[band][n])) {
                return "control voltage " + std::to_string(band + 1) + " at sample " + std::to_string(n);
            }
        }
    }
    if (a.failure != b.failure || a.failingBand != b.failingBand || a.failingSample != b.failingSample) return "status";
    return "";
}

}  // namespace acfx::test_support::a_type_encoder_engine_baseline

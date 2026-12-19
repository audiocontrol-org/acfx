#pragma once

// run-execution.h: one scoring run of the A-type encoder lab (host-side tool code, not core code).
//
// Models: plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md, Task 2. Each
//   worker owns its context: its Encoder, prepared for each run from rest against the process's
//   one LimiterTables (built before the pool starts, shared read-only; plan A, decision 4), and a
//   cache of band-limited window meters keyed by frequency, kept across its runs so each window
//   length's factorisation is paid once per worker. The stimulus is the test scale
//   (validation-method.md): a level of L dBV is a sine of peak √2·10^(L/20) V at pin 10, sample i
//   at i/fs, from rest (settled-run.ts testSineVolts). Per run kind:
//   - settled (C3, C4): rendered stop by stop through settleOverStops (band-limited windows; the
//     Catmull-Rom figure kept beside), only pin 4 kept; gain on the test scale;
//   - small-signal (P10; C1, C2, C5): each level the level rule asks for is its own render from
//     rest, pin 10, tp33, pin 8 and pin 4 kept, settled on pin 4 by the same rule, then each tap
//     fitted by the sine fit over the 20 whole cycles ending at the stop; C1's magnitude is pin 4
//     against pin 10;
//   - C6 step: the level L1 until sample round(2·fs), L2 from it (phase continuous), floor(6·fs) + 4
//     samples, pin 4's per-cycle envelope from 2 s to 6 s, afterDrive times, and preSettled and
//     settled by settledWindows at 2 s and 6 s (plausibility-c6.ts runC6Step).
//   Any EncoderStatus failure throws, naming the failure (the pool prefixes the run's name).
//   The engine (real-time engine plan, Task 9): the lab's Encoder (the default) or the real-time
//   engine's RealtimeEncoder at its own options and default path (automatic: AVX2 where
//   available), each worker's own, against the process's one StringTables as well; the runs and
//   the rules are the same for both. The loop diagnostic reads the lab's loop evaluations or the
//   engine's Newton iterations per band-sample. The engine's rescued samples (its design §4b) are
//   tallied per context (tallyRescues) for the report's header.
//   The effect (core effect plan, Task 6): ATypeEncoderEffect, one channel, every control at its
//   reference position and the run's band set, prepared at the run's rate (the effect supports
//   44.1 to 192 kHz; the runner leaves out the runs at other rates), fed 1-sample blocks: the
//   input in volts becomes the effect's float input x/k (k = k(−18 dBFS), as a host would hand it
//   over), pin 4 is the effect's float output times k, and tp33 and pin 8 are its engine's taps
//   (the effect has no output for them). Any failure the effect flags throws, naming it.
// Omits: the schedule (run-pool.h); the report (report-checks.h).
// Reference: tools/a-type-encoder-research/src/settled-run.ts, plausibility-c6.ts.

#include "a-type-encoder-scoring/c6-timing.h"
#include "a-type-encoder-scoring/run-list.h"
#include "a-type-encoder-scoring/settling.h"
#include "a-type-encoder-scoring/small-signal.h"
#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "labs/a-type-encoder/encoder.h"
#include "primitives/a-type-encoder/realtime-encoder.h"

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace acfx::tools::a_type_encoder_scoring {

namespace lab = acfx::labs::a_type_encoder;

namespace eng = acfx::a_type_encoder;

enum class EngineKind { lab, realtime, effect };

inline const char* engineName(EngineKind e) {
    return e == EngineKind::lab ? "lab" : e == EngineKind::realtime ? "realtime" : "effect";
}

// Whether the effect runs at a rate (its supported list, design decision 4).
inline bool effectSupportsRate(double sampleRateHz) {
    for (double r : acfx::ATypeEncoderEffect::kSupportedRatesHz)
        if (r == sampleRateHz) return true;
    return false;
}

inline void requireOkStatus(const lab::EncoderStatus& status) {
    const lab::SolveStatus& s = status.first;
    if (!s.ok()) {
        throw std::runtime_error("encoder failure: " + std::string(eng::solveFailureName(s.failure)) + ", band " +
                                 std::to_string(s.band) + ", sample " + std::to_string(s.sampleIndex) +
                                 ", Newton iterations " + std::to_string(s.newtonIterations) + ", pivot column " +
                                 std::to_string(s.pivotColumn) + ", value " + shortNumber(s.value));
    }
}

struct WorkerContext;
inline void requireOk(const WorkerContext& ctx);

struct WorkerContext {
    const lab::LimiterTables* tables = nullptr;
    const eng::StringTables* strings = nullptr;  // the real-time engine's
    EngineKind engine = EngineKind::lab;
    std::unique_ptr<lab::Encoder> encoder = std::make_unique<lab::Encoder>();
    std::unique_ptr<eng::RealtimeEncoder> realtime = std::make_unique<eng::RealtimeEncoder>();
    std::unique_ptr<acfx::ATypeEncoderEffect> effect;

    lab::EncoderTaps processSample(double x) {
        if (engine == EngineKind::lab) return encoder->processSample(x);
        if (engine == EngineKind::realtime) return realtime->processSample(x);
        const double k = effect->voltsPerUnit();
        float sample = static_cast<float>(x / k);
        float* ch = &sample;
        acfx::AudioBlock io(&ch, 1, 1);
        effect->process(io);
        const lab::EncoderTaps& t = effect->lastTaps(0);
        return {t.tp33, t.pin8, static_cast<double>(sample) * k};
    }
    const lab::EncoderStatus& status() const {
        if (engine == EngineKind::lab) return encoder->status();
        if (engine == EngineKind::realtime) return realtime->status();
        return effect->engine(0).status();
    }
    std::map<double, BandLimitedWindowMeter> meters;  // 48 kHz, keyed by frequency

    BandLimitedWindowMeter& meter(double frequencyHz) {
        auto it = meters.find(frequencyHz);
        if (it == meters.end()) {
            it = meters.emplace(frequencyHz, BandLimitedWindowMeter(kScoringRateHz, frequencyHz)).first;
        }
        return it->second;
    }

    void prepare(double sampleRateHz, const BandsOnArray& bandsOn) {
        if (tables == nullptr || !tables->built()) {
            throw std::logic_error("worker context: the limiter tables are not built");
        }
        if (engine == EngineKind::lab) {
            encoder->prepare(sampleRateHz, bandsOn, *tables, eng::kReferenceSolverTolerances);
            return;
        }
        if (engine == EngineKind::effect) {
            if (!effectSupportsRate(sampleRateHz)) {
                throw std::invalid_argument("worker context: the effect does not run at " + shortNumber(sampleRateHz) +
                                            " Hz (it supports 44.1 to 192 kHz); the runner should have left this run out");
            }
            tallyRescues();
            effect = std::make_unique<acfx::ATypeEncoderEffect>();
            acfx::a_type_encoder_effect::PlainValues v = acfx::a_type_encoder_effect::defaultValues();
            for (std::size_t b = 0; b < 4; ++b) v[acfx::kATypeBand1 + b] = bandsOn[b] ? 1.0f : 0.0f;
            effect->setPlainValues(v);
            effect->prepare(acfx::ProcessContext{sampleRateHz, 1, 1});
            realtimeRan = true;
            return;
        }
        if (strings == nullptr || !strings->built()) {
            throw std::logic_error("worker context: the real-time engine's string tables are not built");
        }
        tallyRescues();
        realtime->prepare(sampleRateHz, bandsOn, *tables, *strings);
        realtimeBandsOn = bandsOn;
        realtimeRan = true;
    }

    // The real-time engine's rescued samples (design §4b) over this context's runs: the last run's
    // counted when the next is prepared, or here at the end.
    std::int64_t rescuedSamples = 0;
    void tallyRescues() {
        if (!realtimeRan) return;
        if (engine == EngineKind::effect) {
            rescuedSamples += effect->status().rescues;
            realtimeRan = false;
            return;
        }
        for (int b = 1; b <= 4; ++b)
            if (realtimeBandsOn[static_cast<std::size_t>(b - 1)]) rescuedSamples += realtime->compressor(b).stats().rescues;
        realtimeRan = false;
    }

private:
    BandsOnArray realtimeBandsOn{};
    bool realtimeRan = false;
};

inline void requireOk(const WorkerContext& ctx) {
    if (ctx.engine == EngineKind::effect && ctx.effect->status().failed) {
        const lab::SolveStatus& s = ctx.effect->status().failure;
        throw std::runtime_error("effect failure (flagged; its engine restored since): " + std::string(eng::solveFailureName(s.failure)) +
                                 ", band " + std::to_string(s.band) + ", sample " + std::to_string(s.sampleIndex));
    }
    requireOkStatus(ctx.status());
}

inline double testScalePeak(double levelDbv) { return std::sqrt(2.0) * std::pow(10.0, levelDbv / 20.0); }

inline double testSine(double peak, double frequencyHz, double sampleRateHz, std::size_t i) {
    return peak * std::sin((2.0 * std::numbers::pi * frequencyHz * static_cast<double>(i)) / sampleRateHz);
}

struct SettledResult {
    SettledLevel level;
    double gainDb;
    double catmullRomGainDb;
};

struct SmallSignalLevel {
    double magnitudeDb;  // pin 4 against pin 10
    bool settled;
    double relativeChange;
    double stopSeconds;
    std::complex<double> pin10, tp33, pin8, pin4;  // peak phasors, one phase reference
};

struct SmallSignalResult {
    SmallSignalOutcome<SmallSignalLevel> outcome;
    std::map<double, SmallSignalLevel> levels;  // every level rendered
};

struct C6RunResult {
    AcfxC6Run run;
};

using RunResult = std::variant<SettledResult, SmallSignalResult, C6RunResult>;

inline SettledResult runSettled(WorkerContext& ctx, const BandsOnArray& bandsOn, double frequencyHz,
                                double levelDbv) {
    ctx.prepare(kScoringRateHz, bandsOn);
    std::vector<double> pin4;
    const double peak = testScalePeak(levelDbv);
    auto renderTo = [&](std::size_t n) -> std::span<const double> {
        pin4.reserve(n);
        for (std::size_t i = pin4.size(); i < n; ++i) {
            pin4.push_back(ctx.processSample(testSine(peak, frequencyHz, kScoringRateHz, i)).pin4);
        }
        requireOk(ctx);
        return pin4;
    };
    const SettledLevel s = settleOverStops(ctx.meter(frequencyHz), renderTo);
    return {s, gainDbOnTestScale(s.outputRms, levelDbv), gainDbOnTestScale(s.catmullRomRms, levelDbv)};
}

inline SmallSignalLevel renderSmallSignalLevel(WorkerContext& ctx, const BandsOnArray& bandsOn, double frequencyHz,
                                               double levelDbv) {
    ctx.prepare(kScoringRateHz, bandsOn);
    std::vector<double> pin10, tp33, pin8, pin4;
    const double peak = testScalePeak(levelDbv);
    auto renderTo = [&](std::size_t n) -> std::span<const double> {
        for (std::size_t i = pin4.size(); i < n; ++i) {
            const double x = testSine(peak, frequencyHz, kScoringRateHz, i);
            const lab::EncoderTaps t = ctx.processSample(x);
            pin10.push_back(x);
            tp33.push_back(t.tp33);
            pin8.push_back(t.pin8);
            pin4.push_back(t.pin4);
        }
        requireOk(ctx);
        return pin4;
    };
    const SettledLevel s = settleOverStops(ctx.meter(frequencyHz), renderTo);
    const auto fit = [&](const std::vector<double>& x) {
        return fitSineOverCycles(x, kScoringRateHz, frequencyHz, s.stopSeconds);
    };
    const SineFit f10 = fit(pin10), f33 = fit(tp33), f8 = fit(pin8), f4 = fit(pin4);
    return {transferOf(f4, f10).magnitudeDb, s.settled, s.relativeChange, s.stopSeconds,
            f10.phasor, f33.phasor, f8.phasor, f4.phasor};
}

inline SmallSignalResult runSmallSignal(WorkerContext& ctx, const BandsOnArray& bandsOn, double frequencyHz) {
    SmallSignalResult r;
    r.outcome = applySmallSignalLevelRule<SmallSignalLevel>([&](double level) {
        SmallSignalLevel m = renderSmallSignalLevel(ctx, bandsOn, frequencyHz, level);
        r.levels.emplace(level, m);
        return m;
    });
    return r;
}

inline C6RunResult runC6Step(WorkerContext& ctx, const BandsOnArray& bandsOn, double frequencyHz, double fromDbv,
                             double toDbv, double sampleRateHz) {
    ctx.prepare(sampleRateHz, bandsOn);
    const std::size_t n = c6RenderSamples(sampleRateHz);
    const auto stepIndex = static_cast<std::size_t>(std::llround(kC6StepSeconds * sampleRateHz));
    const double a1 = testScalePeak(fromDbv), a2 = testScalePeak(toDbv);
    std::vector<double> pin4(n);
    for (std::size_t i = 0; i < n; ++i) {
        pin4[i] = ctx.processSample(testSine(i < stepIndex ? a1 : a2, frequencyHz, sampleRateHz, i)).pin4;
    }
    requireOk(ctx);
    const CycleEnvelope env = perCycleEnvelope(pin4, sampleRateHz, frequencyHz, kC6StepSeconds, kC6StopSeconds);
    const WindowPair pre = settledWindows(pin4, sampleRateHz, frequencyHz, kC6StepSeconds);
    const WindowPair post = settledWindows(pin4, sampleRateHz, frequencyHz, kC6StopSeconds);
    return {{afterDriveTimes(env, frequencyHz), settledBy(pre.relativeChange), settledBy(post.relativeChange)}};
}

inline RunResult executeRun(WorkerContext& ctx, const Run& run) {
    switch (run.kind) {
        case RunKind::settled:
            return runSettled(ctx, run.bandsOn, run.frequencyHz, run.levelDbv);
        case RunKind::smallSignal:
            return runSmallSignal(ctx, run.bandsOn, run.frequencyHz);
        case RunKind::c6Step:
            return runC6Step(ctx, run.bandsOn, run.frequencyHz, run.levelDbv, run.toDbv, run.sampleRateHz);
    }
    throw std::logic_error("executeRun: unknown run kind");
}

// The loop-solve diagnostic (the TypeScript report's section): stock at 1 kHz for 1 s at a level,
// each band's maximum and mean evaluations of the loop per sample.
struct LoopDiagnostic {
    double levelDbv;
    std::array<int, 4> maxEvaluations;
    std::array<double, 4> meanEvaluations;
};

inline LoopDiagnostic loopDiagnostic(WorkerContext& ctx, double levelDbv) {
    ctx.prepare(kScoringRateHz, {true, true, true, true});
    const double peak = testScalePeak(levelDbv);
    for (std::size_t i = 0; i < static_cast<std::size_t>(kScoringRateHz); ++i) {
        ctx.processSample(testSine(peak, 1000.0, kScoringRateHz, i));
    }
    requireOk(ctx);
    LoopDiagnostic d{levelDbv, {}, {}};
    // Stock: every band is on, so every band's compressor was prepared and its stats are read.
    for (int b = 1; b <= 4; ++b) {
        const std::size_t k = static_cast<std::size_t>(b - 1);
        if (ctx.engine != EngineKind::lab) {
            const eng::RealtimeLoopStats& s =
                (ctx.engine == EngineKind::realtime ? *ctx.realtime : ctx.effect->engine(0)).compressor(b).stats();
            if (s.samples == 0) throw std::logic_error("loop diagnostic: band " + std::to_string(b) + " solved nothing");
            d.maxEvaluations[k] = s.maxIterations;
            d.meanEvaluations[k] = static_cast<double>(s.totalIterations) / static_cast<double>(s.samples);
            continue;
        }
        if (ctx.encoder->compressor(b).status().failure == lab::SolveFailure::notPrepared) {
            throw std::logic_error("loop diagnostic: band " + std::to_string(b) + " is off");
        }
        const lab::LoopStats& s = ctx.encoder->compressor(b).stats();
        d.maxEvaluations[k] = s.maxEvaluations;
        d.meanEvaluations[k] = static_cast<double>(s.totalEvaluations) / static_cast<double>(s.samples);
    }
    return d;
}

}  // namespace acfx::tools::a_type_encoder_scoring

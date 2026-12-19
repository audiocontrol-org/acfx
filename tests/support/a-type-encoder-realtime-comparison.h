// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-realtime-comparison.h: the real-time engine run beside the exact lab on one group
// of the comparison set (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md,
// Task 6, with the operator's reference decision of 2026-12-16).
//
// Models, per group (one input at one rate):
//   - per band any of its band sets has on: the band's input x = H_band(H_lp(pin 10)) through the
//     lab's own GeneratedFilter, then four standalone compressors on it: the lab at its reference
//     settings, the lab at newtonStepToleranceV = 1e-13 V (a settings choice, no code change), and
//     the engine with its line trust region (the guard) on and off; corner snapping and the
//     limiter extension are the engine's own and on in both (operator, 2026-12-16). A band's y and control voltage are the
//     same as inside an encoder (the encoder feeds its compressor the same x), so the band runs
//     carry the per-band comparison (y and control) and the iteration counts;
//   - per band set: the lab encoder at both settings and the engine encoder with the trust region
//     on and off, for the taps (tp33, pin 8, pin 4); the engine encoder runs in blocks of 32 through
//     process(), each block's wall time kept (its maximum: raw, under the run's thread load);
//   - the reference (operator, 2026-12-16): the reference-setting lab where it runs the whole input
//     ok; else the 1e-13 V lab where it does; else none (the engine alone). Every lab failure is kept
//     by value. Where both labs run, their difference is kept (ε and control ratio), for the check
//     that the 1e-13 V lab matches the reference-setting lab;
//   - ε = max|Δ| / peak|reference| per channel; the control ratio = max|Δ control| / bound, the bound
//     0.01 dB through the attenuator: 0.01/max|d(20·log10 A)/dVc| over the reference's control
//     voltages (infinite where the slope is 0 throughout: the ratio is then 0);
//   - the engine path (operator, 2026-12-16; design §4a): scalar, or the AVX2 four-band path
//     (vector), for every engine run of a call: a band run on the vector path is its compressor
//     alone in its lane (the other lanes off), a band set the encoder on that path;
//   - the worst 32-sample block in iterations: per band run, the largest sum over a block of its
//     per-sample iterations; per band set, of its bands' (deterministic; the timing is noisy).
// Omits: the checks (the test does them); the benchmark (Task 7).

#include "labs/a-type-encoder/band-compressor.h"
#include "labs/a-type-encoder/encoder.h"
#include "primitives/a-type-encoder/realtime-encoder.h"
#include "support/a-type-encoder-comparison-set.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>

namespace acfx::test_support::a_type_encoder_comparison {

// The exact lab's own classes (Encoder, BandCompressor, DetectorCircuit); the shared pieces are lab::.
namespace exact = acfx::labs::a_type_encoder;

enum class Reference { lab, lab13, none };

inline const char* referenceName(Reference r) {
    return r == Reference::lab ? "lab" : r == Reference::lab13 ? "lab 1e-13" : "none";
}

inline lab::SolverTolerances lab13Tolerances() {
    lab::SolverTolerances t = lab::kReferenceSolverTolerances;
    t.newtonStepToleranceV = 1e-13;
    return t;
}

struct Trace {
    lab::SolveStatus status{lab::SolveFailure::notPrepared, 0, 0, 0, -1, lab::ResidualCheck{}, 0.0};
    std::vector<double> y, control;
};

struct EngineBand {
    lab::SolveStatus status{lab::SolveFailure::notPrepared, 0, 0, 0, -1, lab::ResidualCheck{}, 0.0};
    lab::RealtimeLoopStats stats{};
    std::vector<int> iterations;  // per sample
    long worstBlockIterations = 0;
    double epsY = std::numeric_limits<double>::quiet_NaN();
    double controlRatio = std::numeric_limits<double>::quiet_NaN();
};

struct BandRun {
    int band = 0;
    double edgeDbv = 0.0;  // the band's edge at the loudest segment's frequency
    lab::SolveStatus labStatus{}, lab13Status{};
    Reference reference = Reference::none;
    double eps13 = std::numeric_limits<double>::quiet_NaN(), control13 = std::numeric_limits<double>::quiet_NaN();
    std::array<EngineBand, 2> engine{};  // trust region on, off
};

struct EngineSet {
    lab::EncoderStatus status{};
    std::array<double, 3> eps{std::nan(""), std::nan(""), std::nan("")};
    long worstBlockIterations = 0;
    double worstBlockNs = 0.0;
};

struct SetRun {
    BandSet on{};
    double edgeDbv = 0.0;
    lab::EncoderStatus labStatus{}, lab13Status{};
    Reference reference = Reference::none;
    std::array<double, 3> eps13{std::nan(""), std::nan(""), std::nan("")};
    std::array<EngineSet, 2> engine{};
};

struct GroupResult {
    Group group;
    std::vector<BandRun> bands;
    std::vector<SetRun> sets;
};

// ε (header); a non-finite difference or a length mismatch is unbounded (+inf), never skipped
// (review, 2026-12-16: std::max drops a NaN).
inline double epsilonOf(const std::vector<double>& a, const std::vector<double>& ref) {
    const double inf = std::numeric_limits<double>::infinity();
    if (a.size() != ref.size()) return inf;
    double peak = 0.0, worst = 0.0;
    for (std::size_t n = 0; n < ref.size(); ++n) {
        const double d = std::fabs(a[n] - ref[n]);
        if (!std::isfinite(d)) return inf;
        peak = std::max(peak, std::fabs(ref[n]));
        worst = std::max(worst, d);
    }
    if (peak == 0.0) return worst == 0.0 ? 0.0 : std::numeric_limits<double>::infinity();
    return worst / peak;
}

inline double controlRatioOf(int band, double rateHz, const std::vector<double>& a, const std::vector<double>& ref,
                             const lab::LimiterTables& tables) {
    const double inf = std::numeric_limits<double>::infinity();
    if (a.size() != ref.size()) return inf;
    lab::GainStage g;
    g.prepare(band, rateHz, tables);
    double slope = 0.0, worst = 0.0;
    for (std::size_t n = 0; n < ref.size(); ++n) {
        const double d = 1e-6;
        const double diff = std::fabs(a[n] - ref[n]);
        if (!std::isfinite(diff)) return inf;  // unbounded, never skipped (as epsilonOf)
        slope = std::max(slope, std::fabs(20.0 * std::log10(g.attenuatorFactor(ref[n] + d)) -
                                          20.0 * std::log10(g.attenuatorFactor(ref[n] - d))) / (2.0 * d));
        worst = std::max(worst, diff);
    }
    return slope > 0.0 ? worst / (0.01 / slope) : 0.0;
}

inline Trace runLabBand(int band, double rateHz, const std::vector<double>& x, const lab::LimiterTables& tables,
                        const lab::SolverTolerances& tolerances) {
    exact::BandCompressor<exact::DetectorCircuit<lab::DriveNode::splitter>> comp;
    comp.prepare(band, rateHz, tables, tolerances);
    Trace t;
    t.y.reserve(x.size());
    t.control.reserve(x.size());
    for (double v : x) {
        t.y.push_back(comp.step(v));
        t.control.push_back(comp.controlVolts());
        if (!comp.status().ok()) break;
    }
    t.status = comp.status();
    return t;
}

// One sample of a compressor alone, on the scalar path or in its lane of the vector path.
inline double stepEngine(lab::RealtimeBandCompressor<>& comp, int band, double v, lab::RealtimeEnginePath path,
                         const lab::VectorLaneConstants& constants, const lab::StringTables& strings) {
#if ACFX_A_TYPE_ENCODER_VECTOR_PATH
    // As the engine's own dispatch: vector, or automatic where the vector path is available.
    if (path != lab::RealtimeEnginePath::scalar && lab::vectorPathAvailable()) {
        std::array<lab::RealtimeLaneCompressor*, 4> lanes{};
        lanes[static_cast<std::size_t>(band - 1)] = &comp;
        std::array<double, 4> xs{}, ys{};
        xs[static_cast<std::size_t>(band - 1)] = v;
        lab::lanes::realtimeVectorStep(lanes, constants, strings, xs.data(), ys.data());
        return ys[static_cast<std::size_t>(band - 1)];
    }
#else
    (void)band;
    (void)path;
    (void)constants;
    (void)strings;
#endif
    return comp.step(v);
}

inline Trace runEngineBand(int band, double rateHz, const std::vector<double>& x, const lab::LimiterTables& limiter,
                           const lab::StringTables& strings, bool trustRegion, EngineBand& out,
                           lab::RealtimeEnginePath path = lab::RealtimeEnginePath::scalar) {
    if (path == lab::RealtimeEnginePath::vector && !lab::vectorPathAvailable())
        throw std::invalid_argument("comparison: the vector path is not available here");
    lab::RealtimeNewtonOptions options;
    options.lineTrustRegion = trustRegion;
    lab::RealtimeBandCompressor<> comp;
    comp.prepare(band, rateHz, limiter, strings, options);
    std::array<lab::RealtimeLaneCompressor*, 4> lanes{};
    lanes[static_cast<std::size_t>(band - 1)] = &comp;
    const lab::VectorLaneConstants constants = lab::vectorLaneConstants(lanes);
    Trace t;
    std::int64_t before = 0;
    for (double v : x) {
        t.y.push_back(stepEngine(comp, band, v, path, constants, strings));
        t.control.push_back(comp.controlVolts());
        out.iterations.push_back(static_cast<int>(comp.stats().totalIterations - before));
        before = comp.stats().totalIterations;
        if (!comp.status().ok()) break;
    }
    t.status = comp.status();
    out.status = comp.status();
    out.stats = comp.stats();
    return t;
}

// The band's input from pin 10: the lab's own filters.
inline std::vector<double> bandInput(int band, double rateHz, const std::vector<double>& pin10) {
    const gen::RateFilterTables& r = filtersAt(rateHz);
    lab::GeneratedFilter lowPass, bandFilter;
    lowPass.prepare(r.inputLowPass);
    bandFilter.prepare(r.bandFilter[band - 1]);
    std::vector<double> x(pin10.size());
    for (std::size_t n = 0; n < pin10.size(); ++n) x[n] = bandFilter.step(lowPass.step(pin10[n]));
    return x;
}

// The four compressors on one band's input x (header); edgeDbv for the record.
inline BandRun runBand(int band, double rateHz, const std::vector<double>& x, double edgeDbv, const lab::LimiterTables& limiter,
                       const lab::StringTables& strings, lab::RealtimeEnginePath path = lab::RealtimeEnginePath::scalar) {
    BandRun r;
    r.band = band;
    r.edgeDbv = edgeDbv;
    const Trace labRef = runLabBand(band, rateHz, x, limiter, lab::kReferenceSolverTolerances);
    const Trace lab13 = runLabBand(band, rateHz, x, limiter, lab13Tolerances());
    r.labStatus = labRef.status;
    r.lab13Status = lab13.status;
    if (labRef.status.ok() && lab13.status.ok()) {
        r.eps13 = epsilonOf(lab13.y, labRef.y);
        r.control13 = controlRatioOf(band, rateHz, lab13.control, labRef.control, limiter);
    }
    const Trace* ref = labRef.status.ok() ? &labRef : lab13.status.ok() ? &lab13 : nullptr;
    r.reference = labRef.status.ok() ? Reference::lab : lab13.status.ok() ? Reference::lab13 : Reference::none;
    for (int k = 0; k < 2; ++k) {
        EngineBand& e = r.engine[static_cast<std::size_t>(k)];
        const Trace t = runEngineBand(band, rateHz, x, limiter, strings, k == 0, e, path);
        for (std::size_t at = 0; at < e.iterations.size(); at += 32) {
            long sum = 0;
            for (std::size_t n = at; n < std::min(at + 32, e.iterations.size()); ++n) sum += e.iterations[n];
            e.worstBlockIterations = std::max(e.worstBlockIterations, sum);
        }
        if (ref != nullptr && t.status.ok()) {
            e.epsY = epsilonOf(t.y, ref->y);
            e.controlRatio = controlRatioOf(band, rateHz, t.control, ref->control, limiter);
        }
    }
    return r;
}

struct Taps {
    lab::EncoderStatus status{};
    std::array<std::vector<double>, 3> v;
};

inline Taps runLabSet(const BandSet& on, double rateHz, const std::vector<double>& pin10, const lab::LimiterTables& limiter,
                      const lab::SolverTolerances& tolerances) {
    exact::Encoder enc;
    enc.prepare(rateHz, on, limiter, tolerances);
    Taps t;
    for (double v : pin10) {
        const lab::EncoderTaps s = enc.processSample(v);
        t.v[0].push_back(s.tp33);
        t.v[1].push_back(s.pin8);
        t.v[2].push_back(s.pin4);
        if (!enc.status().ok()) break;
    }
    t.status = enc.status();
    return t;
}

inline Taps runEngineSet(const BandSet& on, double rateHz, const std::vector<double>& pin10, const lab::LimiterTables& limiter,
                         const lab::StringTables& strings, bool trustRegion, double& worstBlockNs,
                         lab::RealtimeEnginePath path = lab::RealtimeEnginePath::scalar) {
    lab::RealtimeNewtonOptions options;
    options.lineTrustRegion = trustRegion;
    lab::RealtimeEncoder enc;
    enc.prepare(rateHz, on, limiter, strings, options, path);
    Taps t;
    for (auto& v : t.v) v.assign(pin10.size(), 0.0);
    worstBlockNs = 0.0;
    for (std::size_t at = 0; at < pin10.size(); at += 32) {
        const std::size_t len = std::min<std::size_t>(32, pin10.size() - at);
        const auto start = std::chrono::steady_clock::now();
        const bool ok = enc.process(acfx::span<const double>(pin10.data() + at, len), acfx::span<double>(t.v[0].data() + at, len),
                                    acfx::span<double>(t.v[1].data() + at, len), acfx::span<double>(t.v[2].data() + at, len));
        const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
        worstBlockNs = std::max(worstBlockNs, ns);
        if (!ok || !enc.status().ok()) break;
    }
    t.status = enc.status();
    return t;
}

// A group on a given pin-10 input (the fixture's step), or on its rendered segments (below).
inline GroupResult runGroupOn(const Group& g, const std::vector<double>& pin10, const lab::LimiterTables& limiter,
                              const lab::StringTables& strings, lab::RealtimeEnginePath path = lab::RealtimeEnginePath::scalar) {
    GroupResult out{g, {}, {}};
    const Segment loud = loudest(g.segments);
    std::array<bool, 4> needed{};
    for (const BandSet& on : g.bandSets)
        for (std::size_t b = 0; b < 4; ++b) needed[b] = needed[b] || on[b];
    for (int b = 1; b <= 4; ++b) {
        if (!needed[static_cast<std::size_t>(b - 1)]) continue;
        out.bands.push_back(runBand(b, g.rateHz, bandInput(b, g.rateHz, pin10), edgeDbvAt(b, g.rateHz, loud.frequencyHz, limiter),
                                    limiter, strings, path));
    }
    for (const BandSet& on : g.bandSets) {
        SetRun s;
        s.on = on;
        s.edgeDbv = edgeDbvAt(on, g.rateHz, loud.frequencyHz, limiter);
        const Taps labRef = runLabSet(on, g.rateHz, pin10, limiter, lab::kReferenceSolverTolerances);
        const Taps lab13 = runLabSet(on, g.rateHz, pin10, limiter, lab13Tolerances());
        s.labStatus = labRef.status;
        s.lab13Status = lab13.status;
        if (labRef.status.ok() && lab13.status.ok())
            for (std::size_t c = 0; c < 3; ++c) s.eps13[c] = epsilonOf(lab13.v[c], labRef.v[c]);
        const Taps* ref = labRef.status.ok() ? &labRef : lab13.status.ok() ? &lab13 : nullptr;
        s.reference = labRef.status.ok() ? Reference::lab : lab13.status.ok() ? Reference::lab13 : Reference::none;
        for (int k = 0; k < 2; ++k) {
            EngineSet& e = s.engine[static_cast<std::size_t>(k)];
            const Taps t = runEngineSet(on, g.rateHz, pin10, limiter, strings, k == 0, e.worstBlockNs, path);
            e.status = t.status;
            if (ref != nullptr && t.status.ok())
                for (std::size_t c = 0; c < 3; ++c) e.eps[c] = epsilonOf(t.v[c], ref->v[c]);
            // The worst block in iterations, from the band runs (the same inputs, the same compressors).
            for (std::size_t at = 0; at < pin10.size(); at += 32) {
                long sum = 0;
                for (const BandRun& br : out.bands) {
                    if (!on[static_cast<std::size_t>(br.band - 1)]) continue;
                    const std::vector<int>& its = br.engine[static_cast<std::size_t>(k)].iterations;
                    for (std::size_t n = at; n < std::min(at + 32, its.size()); ++n) sum += its[n];
                }
                e.worstBlockIterations = std::max(e.worstBlockIterations, sum);
            }
        }
        out.sets.push_back(s);
    }
    return out;
}

inline GroupResult runGroup(const Group& g, const lab::LimiterTables& limiter, const lab::StringTables& strings,
                            lab::RealtimeEnginePath path = lab::RealtimeEnginePath::scalar) {
    return runGroupOn(g, render(g.segments, g.rateHz), limiter, strings, path);
}

// Every group on `threads` worker threads (each group independent; the tables shared read-only).
inline std::vector<GroupResult> runGroups(const std::vector<Group>& groups, const lab::LimiterTables& limiter,
                                          const lab::StringTables& strings, unsigned threads,
                                          lab::RealtimeEnginePath path = lab::RealtimeEnginePath::scalar) {
    std::vector<GroupResult> results(groups.size());
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < std::max(1u, threads); ++t) {
        pool.emplace_back([&] {
            for (std::size_t i = next++; i < groups.size(); i = next++) results[i] = runGroup(groups[i], limiter, strings, path);
        });
    }
    for (std::thread& th : pool) th.join();
    return results;
}

}  // namespace acfx::test_support::a_type_encoder_comparison

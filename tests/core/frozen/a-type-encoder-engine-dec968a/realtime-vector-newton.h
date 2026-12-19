// FROZEN COPY of core/labs/a-type-encoder/realtime-vector-newton.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// realtime-vector-newton.h: the AVX2 four-band path's Newton solve, the four bands in lockstep per
// sample (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, "The AVX2
// four-band path"; design §4a).
//
// Models: realtimeNewtonSolve (realtime-detector-newton.h) on four lanes, one band compressor each,
//   with the same per-lane logic in the same order:
//   - each running lane's drive law evaluated at its line (the compressor's own law, scalar per
//     lane: its limiter search and extension count as on the scalar path);
//   - the rows and the elimination (realtime-vector-system.h); a lane whose rows are not finite is
//     nonFiniteIterate (last step NaN), one with a bad pivot singularPivot at its first bad row,
//     both before its iterate moves;
//   - the largest |step| (NaN if any is not finite), each lane's own trust region (if its options
//     have it), corner snapping on its own corners (of two crossed, the first in ascending order),
//     the whole step scaled; each junction limited by the lab's limitJunctionStep: the floor branch
//     per lane in vector form, the logarithmic branch (a large forward step, rare) per lane by
//     std::log, as limitJunctionStep itself;
//   - a lane's iterate not finite after its step is nonFiniteIterate; converged when no step was
//     limited and its largest |step| is under its tolerance; iterationCap at its options' cap;
//   - a lane that has converged or failed stops: its iterate and counts no longer change (the
//     per-lane mask). The loop ends when no lane runs.
//   realtimeVectorStep(lanes, x, y): each lane's beginStep, the solve, each lane's finishStep (the
//   compressor's rescue of a lane at its cap, design §4b, in scalar code after vzeroupper; then
//   decision 7, commit and stats), lane by lane; a lane that is off (null) gives 0, a
//   lane that has failed gives quiet NaN, as its step() would.
// Omits: rest mode (never solved in after prepare); the scalar path (realtime-detector-newton.h).
// Real-time: no allocation, locks or exceptions. Called only after vectorPathAvailable() (the
//   encoder at prepare); compiled only where ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH is 1.
// Reference: realtime-detector-newton.h, realtime-band-compressor.h.

#include "core/frozen/a-type-encoder-engine-dec968a/realtime-band-compressor.h"
#include "core/frozen/a-type-encoder-engine-dec968a/realtime-vector-system.h"

#include <array>
#include <cmath>
#include <limits>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

using RealtimeLaneCompressor = RealtimeBandCompressor<>;

// Each lane's band constants from its compressor (null lanes take the first non-null one's).
inline VectorLaneConstants vectorLaneConstants(const std::array<RealtimeLaneCompressor*, 4>& lanes) noexcept {
    const DetectorElements* any = nullptr;
    for (RealtimeLaneCompressor* c : lanes)
        if (c != nullptr && any == nullptr) any = &c->core().elements();
    const DetectorElements unusedLaneElements = any == nullptr ? DetectorElements{} : *any;
    std::array<const DetectorElements*, 4> bands{};
    for (std::size_t k = 0; k < 4; ++k)
        bands[k] = lanes[k] != nullptr ? &lanes[k]->core().elements() : any != nullptr ? any : &unusedLaneElements;
    return vectorLaneConstants(bands);
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a

#if ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH

ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_BEGIN

namespace acfx::frozen::a_type_encoder_engine_dec968a::lanes {

// The junction step limit per lane (limitJunctionStep, header); `running` lanes only for the log.
inline V4 limitJunction4(V4 want, V4 old, const std::array<JunctionLimit, 4>& limit, int running) noexcept {
    alignas(32) double nvt[4], vcrit[4];
    for (std::size_t k = 0; k < 4; ++k) {
        nvt[k] = limit[k].nvt;
        vcrit[k] = limit[k].vcrit;
    }
    const V4 zero = _mm256_setzero_pd(), one = splat(1.0);
    const V4 large = andMask(gt(want, load(vcrit)), gt(abs(_mm256_sub_pd(want, old)), _mm256_mul_pd(splat(2.0), load(nvt))));
    const V4 floorV = select(gt(old, zero), _mm256_sub_pd(_mm256_sub_pd(zero, old), one), _mm256_sub_pd(_mm256_add_pd(old, old), one));
    V4 got = select(andMask(lt(want, zero), lt(want, floorV)), floorV, want);
    const int logLanes = bits(large) & running;
    if (logLanes != 0) {
        alignas(32) double w[4], o[4], g[4];
        store(w, want);
        store(o, old);
        store(g, got);
        beforeScalarCall();
        for (int k = 0; k < 4; ++k)
            if (logLanes >> k & 1) g[k] = limitJunctionStep(w[k], o[k], limit[static_cast<std::size_t>(k)]);
        got = load(g);
    }
    return got;
}

// The lanes' Newton solve (header): lanes[k] runs if bit k of `running` is set.
inline void vectorNewtonSolve(const std::array<RealtimeLaneCompressor*, 4>& lanes, int running, const VectorLaneConstants& c,
                              const StringTables& tables, std::array<RealtimeNewtonOutcome, 4>& out) noexcept {
    using L = RealtimeLayout;
    alignas(32) double nodes[6][4] = {}, junctions[3][4] = {};
    alignas(32) double k09i[4], b09[4], k08i[4], b08[4], r10i[4], b10[4], k06i[4], b06[4];
    alignas(32) double tol[4], corner0[4], corner1[4], trustOn[4];
    std::array<int, 4> cap{};
    std::array<StringTableStats*, 4> stats{};
    for (std::size_t k = 0; k < 4; ++k) {
        out[k] = RealtimeNewtonOutcome{RealtimeNewtonResult::iterationCap, 0, 0, -1, 0.0, 0};
        RealtimeLaneCompressor* lane = (running >> k & 1) ? lanes[k] : nullptr;
        const RealtimeLaneCompressor* src = lane != nullptr ? lane : nullptr;
        if (src == nullptr) {
            for (int i = 0; i < 6; ++i) nodes[i][k] = 0.0;
            k09i[k] = k08i[k] = r10i[k] = k06i[k] = 1.0;
            b09[k] = b08[k] = b10[k] = b06[k] = tol[k] = 0.0;
            corner0[k] = corner1[k] = std::numeric_limits<double>::quiet_NaN();
            trustOn[k] = 0.0;
            continue;
        }
        const RealtimeDetectorCore& core = src->core();
        const RealtimeUnknowns& x = core.committed();
        for (int i = 0; i < 6; ++i) nodes[i][k] = x.node[static_cast<std::size_t>(i)];
        for (int i = 0; i < 3; ++i) junctions[i][k] = x.junction[static_cast<std::size_t>(i)];
        const StepMode& m = core.mode();
        k09i[k] = 1.0 / m.c09.k;
        b09[k] = companionBase(m.c09);
        k08i[k] = 1.0 / m.c08.k;
        b08[k] = companionBase(m.c08);
        r10i[k] = 1.0 / (c.r37[k] + m.c10.k);
        b10[k] = companionBase(m.c10);
        k06i[k] = 1.0 / m.c06.k;
        b06[k] = companionBase(m.c06);
        tol[k] = core.options().stepToleranceV;
        cap[k] = core.options().maxIterations;
        trustOn[k] = core.options().lineTrustRegion ? 1.0 : 0.0;
        corner0[k] = src->lineCorners().line[0];
        corner1[k] = src->lineCorners().line[1];
        stats[k] = &lane->mutableCore().countingStats();
    }
    const VectorCompanions comp{load(k09i), load(b09), load(k08i), load(b08), load(r10i), load(b10), load(k06i), load(b06)};
    V4 n[6];
    V4 j[3];
    for (std::size_t i = 0; i < 6; ++i) n[i] = load(nodes[i]);
    for (std::size_t i = 0; i < 3; ++i) j[i] = load(junctions[i]);
    const V4 zero = _mm256_setzero_pd(), one = splat(1.0), nan = splat(std::numeric_limits<double>::quiet_NaN());
    const V4 trust = gt(load(trustOn), zero), tolerance = load(tol), c0 = load(corner0), c1 = load(corner1);
    V4 allowed = splat(std::numeric_limits<double>::infinity()), lastTaken = zero;
    VectorRows r;
    V4 dx[6];
    std::array<int, 4> pivotRow{-1, -1, -1, -1};
    for (int it = 0; running != 0; ++it) {
        alignas(32) double lineNow[4], drv[4] = {0.0, 0.0, 0.0, 0.0}, slope[4] = {0.0, 0.0, 0.0, 0.0};
        store(lineNow, n[L::line]);
        beforeScalarCall();
        for (int k = 0; k < 4; ++k) {
            if ((running >> k & 1) == 0) continue;
            out[static_cast<std::size_t>(k)].iterations = it + 1;
            const DriveSample d = lanes[static_cast<std::size_t>(k)]->drive(lineNow[k]);
            drv[k] = d.drive;
            slope[k] = d.slope;
        }
        evaluateRows4(r, c, comp, tables, n, j, load(drv), load(slope), running, stats);
        // Not finite: v·0 is NaN for an infinite or NaN v.
        V4 probe = _mm256_add_pd(_mm256_mul_pd(r.fd1, zero), _mm256_add_pd(_mm256_mul_pd(r.fd2, zero), _mm256_mul_pd(r.fvbe, zero)));
        for (std::size_t i = 0; i < 6; ++i) probe = _mm256_add_pd(probe, _mm256_mul_pd(r.f[i], zero));
        const V4 entries[18] = {r.a00, r.a02, r.a05, r.a11, r.a12, r.a15, r.a20, r.a21, r.a22,
                                r.a23, r.a32, r.a33, r.a34, r.a43, r.a44, r.a45, r.a54, r.a55};
        for (V4 a : entries)
            probe = _mm256_add_pd(probe, _mm256_mul_pd(a, zero));
        const int badRows = bits(isNan(probe)) & running;
        for (int k = 0; k < 4; ++k) {
            if ((badRows >> k & 1) == 0) continue;
            out[static_cast<std::size_t>(k)].result = RealtimeNewtonResult::nonFiniteIterate;
            out[static_cast<std::size_t>(k)].lastMaxStepV = std::numeric_limits<double>::quiet_NaN();
        }
        running &= ~badRows;
        const int singular = solveRows4(r, dx, running, pivotRow);
        for (int k = 0; k < 4; ++k) {
            if ((singular >> k & 1) == 0) continue;
            out[static_cast<std::size_t>(k)].result = RealtimeNewtonResult::singularPivot;
            out[static_cast<std::size_t>(k)].pivotRow = pivotRow[static_cast<std::size_t>(k)];
        }
        running &= ~singular;
        if (running == 0) break;
        const V4 run = maskFromBits(running);
        const V4 dd[3]{_mm256_sub_pd(_mm256_sub_pd(dx[L::anode1], dx[L::tp67]), r.fd1),
                                   _mm256_sub_pd(_mm256_sub_pd(dx[L::anode2], dx[L::tp67]), r.fd2),
                                   _mm256_sub_pd(_mm256_sub_pd(dx[L::tp66], dx[L::tp65]), r.fvbe)};
        V4 maxStep = zero, stepProbe = zero;
        for (V4 v : dx) {
            maxStep = _mm256_max_pd(abs(v), maxStep);
            stepProbe = _mm256_add_pd(stepProbe, _mm256_mul_pd(v, zero));
        }
        for (V4 v : dd) {
            maxStep = _mm256_max_pd(abs(v), maxStep);
            stepProbe = _mm256_add_pd(stepProbe, _mm256_mul_pd(v, zero));
        }
        maxStep = select(isNan(stepProbe), nan, maxStep);
        // The trust region, each lane's own (scaleFor), where its options have it.
        const V4 dl = dx[L::line], adl = abs(dl);
        const V4 reversal = andMask(lt(_mm256_mul_pd(dl, lastTaken), zero), gt(adl, splat(kReversalFloorV)));
        const V4 allowedNext = select(reversal, _mm256_mul_pd(splat(0.5), adl), _mm256_mul_pd(allowed, splat(2.0)));
        const V4 trustScale = select(gt(adl, allowedNext), _mm256_div_pd(allowedNext, adl), one);
        allowed = select(andMask(trust, run), allowedNext, allowed);
        lastTaken = select(andMask(trust, run), _mm256_mul_pd(trustScale, dl), lastTaken);
        V4 scale = select(trust, trustScale, one);
        // Corner snapping (snapLineStep).
        const V4 l0 = n[L::line], l1 = fma(scale, dl, l0);
        V4 snapped = zero;
        const V4 corners[2] = {c0, c1};
        for (V4 lk : corners) {
            const V4 cross = andMask(andMask(isFinite(lk), gt(abs(_mm256_sub_pd(l0, lk)), splat(kCornerArrivalV))),
                                     lt(_mm256_mul_pd(_mm256_sub_pd(l0, lk), _mm256_sub_pd(l1, lk)), zero));
            const V4 take = andNotMask(snapped, cross);
            scale = select(take, _mm256_div_pd(_mm256_sub_pd(lk, l0), dl), scale);
            snapped = orMask(snapped, take);
        }
        V4 limited = orMask(lt(scale, one), snapped);
        for (std::size_t i = 0; i < 6; ++i) n[i] = select(run, fma(scale, dx[i], n[i]), n[i]);
        for (std::size_t i = 0; i < 3; ++i) {
            const V4 want = fma(scale, dd[i], j[i]);
            const V4 got = limitJunction4(want, j[i], i < 2 ? c.rectLimit : c.vbeLimit, running);
            limited = orMask(limited, ne(got, want));
            j[i] = select(run, got, j[i]);
        }
        V4 after = zero;
        for (V4 v : n) after = _mm256_add_pd(after, _mm256_mul_pd(v, zero));
        for (V4 v : j) after = _mm256_add_pd(after, _mm256_mul_pd(v, zero));
        const int notFinite = bits(orMask(isNan(after), isNan(maxStep))) & running;
        const int converged = bits(andNotMask(limited, lt(maxStep, tolerance))) & running & ~notFinite;
        const int limitedBits = bits(limited), snappedBits = bits(snapped);
        alignas(32) double steps[4];
        store(steps, maxStep);
        for (int k = 0; k < 4; ++k) {
            if ((running >> k & 1) == 0) continue;
            RealtimeNewtonOutcome& o = out[static_cast<std::size_t>(k)];
            o.lastMaxStepV = steps[k];
            if (limitedBits >> k & 1) ++o.limitedIterations;
            if (snappedBits >> k & 1) ++o.snappedIterations;
            if (notFinite >> k & 1) {
                o.result = RealtimeNewtonResult::nonFiniteIterate;
                running &= ~(1 << k);
            } else if (converged >> k & 1) {
                o.result = RealtimeNewtonResult::converged;
                running &= ~(1 << k);
            } else if (o.iterations >= cap[static_cast<std::size_t>(k)]) {
                o.result = RealtimeNewtonResult::iterationCap;
                running &= ~(1 << k);
            }
        }
    }
    for (std::size_t i = 0; i < 6; ++i) store(nodes[i], n[i]);
    for (std::size_t i = 0; i < 3; ++i) store(junctions[i], j[i]);
    for (std::size_t k = 0; k < 4; ++k) {
        if (stats[k] == nullptr) continue;
        RealtimeUnknowns x{};
        for (std::size_t i = 0; i < 6; ++i) x.node[i] = nodes[i][k];
        for (std::size_t i = 0; i < 3; ++i) x.junction[i] = junctions[i][k];
        lanes[k]->mutableCore().setSolved(x);
    }
}

// One sample of the four lanes (header): x[k] lane k's input, y[k] its output.
inline void realtimeVectorStep(const std::array<RealtimeLaneCompressor*, 4>& lanes, const VectorLaneConstants& c,
                               const StringTables& tables, const double* x, double* y) noexcept {
    int running = 0;
    for (std::size_t k = 0; k < 4; ++k) {
        if (lanes[k] == nullptr) {
            y[k] = 0.0;
        } else if (lanes[k]->beginStep(x[k])) {
            running |= 1 << k;
        } else {
            y[k] = std::numeric_limits<double>::quiet_NaN();
        }
    }
    std::array<RealtimeNewtonOutcome, 4> out;
    if (running != 0) vectorNewtonSolve(lanes, running, c, tables, out);
    beforeScalarCall();
    for (std::size_t k = 0; k < 4; ++k)
        if (running >> k & 1) y[k] = lanes[k]->finishStep(out[k]);
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a::lanes

ACFX_FROZEN_ENGINE_DEC968A_VECTOR_REGION_END

#endif  // ACFX_FROZEN_ENGINE_DEC968A_VECTOR_PATH

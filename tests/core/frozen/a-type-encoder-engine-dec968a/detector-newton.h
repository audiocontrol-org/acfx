// FROZEN COPY of core/labs/a-type-encoder/detector-newton.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// detector-newton.h: the Newton solve of the A-type encoder lab's detector system, and the solver
// tolerances the lab names.
//
// Models (tools/a-type-encoder-research/src/detector-elements-solve.ts newton, one region): from
//   the start x, each iteration evaluates the rows and Jacobian (detector-system.h), solves
//   J·Δx = −f in place (dense-solve.h), proposes x + Δx, and limits each junction's proposal by
//   limitJunctionStep with that junction's constants (the rectifier d1, d2, the pair's vj, Qn09's
//   vbe, the attack a1, a2 and the release r, in that order); it converges when no step was limited
//   and every |Δx| (unlimited) is under the step tolerance; it ends early on a singular pivot or a
//   non-finite iterate, and stops as not converged at the iteration cap.
//   SolverTolerances carries the lab's four tolerances explicitly (no default arguments), so the
//   sensitivity-floor task can perturb them, and the WARM switch (on unless a test turns it off); kReferenceSolverTolerances holds the reference's
//   values: the compressor loop's 1e-12 V and 100 evaluations (compressor-sim.ts), Newton's
//   1e-14 V step and 200 iterations (ELEMENTS_MAX_ITERATIONS).
// Omits: the region search (no PWL branch in the adopted model); the reference's reverse-limit
//   diagnostic counters; the outcome text (the caller reports the outcome by value).
// Real-time: no allocation, no locks, no exceptions.

#include "core/frozen/a-type-encoder-engine-dec968a/detector-system.h"
#include "core/frozen/a-type-encoder-engine-dec968a/circuit-junction-limit.h"

#include <array>
#include <cmath>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

struct SolverTolerances {
    double loopToleranceV;        // the compressor loop's root tolerance (V)
    int loopMaxEvaluations;       // the compressor loop's evaluation cap
    double newtonStepToleranceV;  // the detector Newton's step tolerance (V)
    int newtonMaxIterations;      // the detector Newton's iteration cap
    // WARM (detector-circuit.h): a sample's later trials start from the previous converged trial.
    // On by default. Off restores the reference's start for every trial (the committed state), so
    // the lab's outputs equal the TypeScript fixture bit for bit; it is a test seam for that check
    // (operator, 2026-12-16, plan A Task 14 amendment), read once per trial, not per iteration.
    bool warmStartLaterTrials = true;
};

inline constexpr SolverTolerances kReferenceSolverTolerances{1e-12, 100, 1e-14, 200};

enum class NewtonResult { converged, notConverged, singular, nonFinite };

// One Newton's outcome: the result; the iterations, the failing one included; a singular pivot's
// column (−1 otherwise); and the last iteration's step: whether any junction was limited and the
// largest |Δx| before limiting.
struct NewtonOutcome {
    NewtonResult result;
    int iterations;
    int column;
    bool lastStepLimited;
    double lastMaxStepV;
};

namespace detector_newton_detail {

struct LimitedJunction {
    int index;
    JunctionLimit limit;
};

inline std::array<LimitedJunction, 7> limitedJunctions(const DetectorElements& e,
                                                       DetectorLayout<DriveNode::splitter>) noexcept {
    using L = DetectorLayout<DriveNode::splitter>;
    return {LimitedJunction{L::d1, e.rectifierLimit}, LimitedJunction{L::d2, e.rectifierLimit},
            LimitedJunction{L::vj, e.preLimit},       LimitedJunction{L::vbe, e.vbeLimit},
            LimitedJunction{L::a1, e.attack1Limit},   LimitedJunction{L::a2, e.attack2Limit},
            LimitedJunction{L::r, e.releaseLimit}};
}

inline std::array<LimitedJunction, 4> limitedJunctions(const DetectorElements& e, DetectorLayout<DriveNode::tp66>) noexcept {
    using L = DetectorLayout<DriveNode::tp66>;
    return {LimitedJunction{L::vbe, e.vbeLimit}, LimitedJunction{L::a1, e.attack1Limit},
            LimitedJunction{L::a2, e.attack2Limit}, LimitedJunction{L::r, e.releaseLimit}};
}

}  // namespace detector_newton_detail

// Newton from x (overwritten with the last iterate) under this mode and drive (header).
template <DriveNode D>
NewtonOutcome newtonSolve(Workspace<D>& ws, const DetectorElements& e, const StepMode& mode, double drive,
                          std::array<double, DetectorLayout<D>::size>& x, const SolverTolerances& tolerances) noexcept {
    using namespace detector_newton_detail;
    constexpr int n = DetectorLayout<D>::size;
    const auto junctions = limitedJunctions(e, DetectorLayout<D>{});
    NewtonOutcome out{NewtonResult::notConverged, 0, -1, false, 0.0};
    for (int it = 0; it < tolerances.newtonMaxIterations; ++it) {
        out.iterations = it + 1;
        evaluateInto<D>(ws, e, mode, drive, x.data(), false);
        ws.dense.a = ws.jac;
        for (int i = 0; i < n; ++i) {
            ws.dense.b[i] = -ws.f[i];
        }
        const int column = solveDenseInPlace(ws.dense);
        if (column >= 0) {
            out.result = NewtonResult::singular;
            out.column = column;
            return out;
        }
        double maxStep = 0.0;
        for (int i = 0; i < n; ++i) {
            const double d = ws.dense.x[i];
            maxStep = dense_solve_detail::javascriptMax(maxStep, std::fabs(d));
            ws.proposed[i] = x[i] + d;
        }
        bool limited = false;
        for (const LimitedJunction& j : junctions) {
            const double want = ws.proposed[j.index];
            const double got = limitJunctionStep(want, x[j.index], j.limit);
            if (got != want) {
                limited = true;
                ws.proposed[j.index] = got;
            }
        }
        x = ws.proposed;
        out.lastStepLimited = limited;
        out.lastMaxStepV = maxStep;
        for (int i = 0; i < n; ++i) {
            if (!std::isfinite(x[i])) {
                out.result = NewtonResult::nonFinite;
                return out;
            }
        }
        if (!limited && maxStep < tolerances.newtonStepToleranceV) {
            out.result = NewtonResult::converged;
            return out;
        }
    }
    out.iterations = tolerances.newtonMaxIterations;
    out.result = NewtonResult::notConverged;
    return out;
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a

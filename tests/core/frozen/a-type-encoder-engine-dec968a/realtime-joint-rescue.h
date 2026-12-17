// FROZEN COPY of core/labs/a-type-encoder/realtime-joint-rescue.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// realtime-joint-rescue.h: the real-time engine's one rescue, the full joint system for a sample
// on which the reduced solve reached its cap (operator, 2026-12-16, amending "no second solver
// method"; design docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md
// §4b; plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 9
// amendment).
//
// Models: the lab's 13-unknown detector system (detector-system.h evaluateInto, the splitter
//   drive) with the loop's line joined in as a column, solved by Newton for one sample:
//   - the same equations and the same trapezoidal step as the lab and the reduced engine: the
//     rows are the lab's own evaluateInto at the engine's step mode, with the exact junction and
//     string laws (no tables); the drive is the compressor's law of the line, D(l), with its slope
//     D'(l) entering the anode rows' line column as D'/k09 and −D'/k08 (the anode rows carry
//     (D − anode − base)/k), as the investigation's prototype (tools/a-type-encoder-research/
//     prototypes/real-time/joint.h) did;
//   - the start: the committed reduced solution (the six nodes, d1, d2, vbe), with the string
//     internals the reduced engine does not keep recovered from the strings' terminal voltages:
//     each string's current I = seriesCurrent at its terminal voltage; the pair's vj and the
//     release's r from their series rows at I (exact also in reverse, where a junction's current
//     saturates and its inversion is ill-conditioned); the attack string's a1 and a2, one by
//     inversion at I (string_tables_detail::referenceJunctionVoltage) and the other by the series
//     row, whichever way their junction currents agree better. A recovery that is not finite is a
//     failure (nonFiniteIterate, 0 iterations), never a guess;
//   - each iteration: the dense solve (solveDenseInPlace, the lab's), every junction (the seven of
//     the lab: d1, d2, vj, vbe, a1, a2, r) limited by the lab's limitJunctionStep with the lab's
//     constants; converged when no junction was limited and every |Δ| is under the step
//     tolerance; its own iteration cap (RealtimeNewtonOptions::rescueMaxIterations, 200 by default,
//     kRealtimeRescueIterations); a singular pivot or a
//     non-finite iterate ends it.
//   The rescue has no trust region and no corner snapping: it is the lab's Newton with the line
//   joined, not the reduced solve again. Its result is the reduced solution (nodes and d1, d2, vbe)
//   for the compressor's ordinary commit.
// Omits: the lab's WARM and bracketed loop (one joint Newton instead); the residual check (the
//   engine is compared with the lab by its outputs; the rescue's agreement with the lab on rescued
//   samples is a test).
// Real-time: no allocation, locks or exceptions. Worst case bounded: kRealtimeRescueIterations
//   iterations, each one evaluateInto (exact junction laws) and one 13×13 dense solve, plus the
//   start's three string recoveries (seriesCurrent up to 500 iterations and the junction-voltage
//   recovery up to 100 each); plan Task 7's guaranteed worst sample carries it.
// Reference: detector-system.h, detector-newton.h (newtonSolve), dense-solve.h,
//   string-tables.h, primitives/circuit/models/junction-limit.h.

#include "core/frozen/a-type-encoder-engine-dec968a/dense-solve.h"
#include "core/frozen/a-type-encoder-engine-dec968a/detector-system.h"
#include "core/frozen/a-type-encoder-engine-dec968a/realtime-detector-newton.h"
#include "core/frozen/a-type-encoder-engine-dec968a/string-tables.h"
#include "core/frozen/a-type-encoder-engine-dec968a/circuit-junction-limit.h"

#include <array>
#include <cmath>
#include <limits>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// The rescue's own iteration cap by default (the lab's detector Newton's, kReferenceSolverTolerances):
// RealtimeNewtonOptions::rescueMaxIterations.
inline constexpr int kRealtimeRescueIterations = RealtimeNewtonOptions{}.rescueMaxIterations;

// The rescue's scratch: the lab's workspace for the 13-unknown layout, and the iterate.
struct RealtimeRescueWorkspace {
    Workspace<DriveNode::splitter> ws{};
    std::array<double, DetectorLayout<DriveNode::splitter>::size> x{};
};

// The full unknowns from the reduced solution (header): false if a string recovery is not finite.
inline bool fullUnknownsFromReduced(const DetectorElements& e, const RealtimeUnknowns& r,
                                    std::array<double, DetectorLayout<DriveNode::splitter>::size>& x) noexcept {
    using F = DetectorLayout<DriveNode::splitter>;
    using R = RealtimeLayout;
    using string_tables_detail::referenceJunctionVoltage;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (int i = 0; i < R::nodes; ++i) x[static_cast<std::size_t>(i)] = r.node[static_cast<std::size_t>(i)];
    x[F::d1] = r.junction[R::d1];
    x[F::d2] = r.junction[R::d2];
    x[F::vbe] = r.junction[R::vbe];
    const double pq = r.node[R::tp67] - r.node[R::tp66];
    const double tl = r.node[R::tp65] - r.node[R::line];
    const double lt = -tl;
    const double iPre = seriesCurrent(e.preString, pq, nan);
    const double iAttack = seriesCurrent(e.attackString, tl, nan);
    const double iRelease = seriesCurrent(e.releaseString, lt, nan);
    // The pair and the release from their series rows at the string's current (exact in reverse,
    // where a junction's current saturates at −IS and its inversion is ill-conditioned).
    x[F::vj] = 0.5 * (pq - 2.0 * e.pre.Rs * iPre);
    x[F::r] = lt - e.release.Rs * iRelease;
    // The attack string's two junctions: one by inversion at the current, the other by the series
    // row; of the two ways, the one whose junction currents agree better.
    const double a1ByInversion = tl == 0.0 ? 0.0 : referenceJunctionVoltage(e.attack1, iAttack, tl);
    const double a2ByInversion = tl == 0.0 ? 0.0 : referenceJunctionVoltage(e.attack2, iAttack, tl);
    const double a2FromA1 = tl - e.attackRs * iAttack - a1ByInversion;
    const double a1FromA2 = tl - e.attackRs * iAttack - a2ByInversion;
    const double mismatch1 = std::fabs(e.attack1.evaluateJunction(a1ByInversion).current - e.attack2.evaluateJunction(a2FromA1).current);
    const double mismatch2 = std::fabs(e.attack1.evaluateJunction(a1FromA2).current - e.attack2.evaluateJunction(a2ByInversion).current);
    const bool first = mismatch1 <= mismatch2 || !std::isfinite(mismatch2);
    x[F::a1] = first ? a1ByInversion : a1FromA2;
    x[F::a2] = first ? a2FromA1 : a2ByInversion;
    for (double v : x)
        if (!std::isfinite(v)) return false;
    return true;
}

// The joint rows and Jacobian at x (header): the lab's rows at the drive D(l), and the drive's slope in
// the anode rows' line column. Returns the drive sample used.
template <class DriveLaw>
DriveSample evaluateJointSystem(Workspace<DriveNode::splitter>& ws, const DetectorElements& e, const StepMode& mode,
                                DriveLaw& drive, const double* x) noexcept {
    using F = DetectorLayout<DriveNode::splitter>;
    constexpr int n = F::size;
    const DriveSample d = mode.rest ? DriveSample{0.0, 0.0} : drive(x[F::line]);
    evaluateInto<DriveNode::splitter>(ws, e, mode, d.drive, x, false);
    if (!mode.rest) {
        ws.jac[F::anode1 * n + F::line] += d.slope / mode.c09.k;
        ws.jac[F::anode2 * n + F::line] -= d.slope / mode.c08.k;
    }
    return d;
}

// The rescue (header): Newton on the full joint system from the committed reduced solution x
// (overwritten with the reduced part of the last iterate); drive(line) is the compressor's law.
template <class DriveLaw>
RealtimeNewtonOutcome realtimeJointRescue(RealtimeRescueWorkspace& w, const DetectorElements& e, const StepMode& mode,
                                          DriveLaw& drive, RealtimeUnknowns& x, double stepToleranceV,
                                          int maxIterations = kRealtimeRescueIterations) noexcept {
    using F = DetectorLayout<DriveNode::splitter>;
    using R = RealtimeLayout;
    constexpr int n = F::size;
    RealtimeNewtonOutcome out{RealtimeNewtonResult::iterationCap, 0, 0, -1, 0.0, 0};
    if (!fullUnknownsFromReduced(e, x, w.x)) {
        out.result = RealtimeNewtonResult::nonFiniteIterate;
        out.lastMaxStepV = std::numeric_limits<double>::quiet_NaN();
        return out;
    }
    const std::array<int, 7> junction{F::d1, F::d2, F::vj, F::vbe, F::a1, F::a2, F::r};
    const std::array<JunctionLimit, 7> limit{e.rectifierLimit, e.rectifierLimit, e.preLimit, e.vbeLimit,
                                             e.attack1Limit,   e.attack2Limit,   e.releaseLimit};
    auto& ws = w.ws;
    for (int it = 0; it < maxIterations; ++it) {
        out.iterations = it + 1;
        evaluateJointSystem(ws, e, mode, drive, w.x.data());
        ws.dense.a = ws.jac;
        for (int i = 0; i < n; ++i) ws.dense.b[static_cast<std::size_t>(i)] = -ws.f[static_cast<std::size_t>(i)];
        const int bad = solveDenseInPlace(ws.dense);
        if (bad >= 0) {
            out.result = RealtimeNewtonResult::singularPivot;
            out.pivotRow = bad;
            break;
        }
        double maxStep = 0.0;
        bool finite = true;
        for (int i = 0; i < n; ++i) {
            const double dx = ws.dense.x[static_cast<std::size_t>(i)];
            if (!std::isfinite(dx)) finite = false;
            maxStep = std::fabs(dx) > maxStep ? std::fabs(dx) : maxStep;
            ws.proposed[static_cast<std::size_t>(i)] = w.x[static_cast<std::size_t>(i)] + dx;
        }
        out.lastMaxStepV = finite ? maxStep : std::numeric_limits<double>::quiet_NaN();
        bool limited = false;
        for (std::size_t k = 0; k < junction.size(); ++k) {
            const auto j = static_cast<std::size_t>(junction[k]);
            const double want = ws.proposed[j];
            const double got = limitJunctionStep(want, w.x[j], limit[k]);
            if (got != want) limited = true;
            ws.proposed[j] = got;
        }
        if (limited) ++out.limitedIterations;
        w.x = ws.proposed;
        for (double v : w.x)
            if (!std::isfinite(v)) finite = false;
        if (!finite) {
            out.result = RealtimeNewtonResult::nonFiniteIterate;
            break;
        }
        if (!limited && maxStep < stepToleranceV) {
            out.result = RealtimeNewtonResult::converged;
            break;
        }
    }
    for (int i = 0; i < R::nodes; ++i) x.node[static_cast<std::size_t>(i)] = w.x[static_cast<std::size_t>(i)];
    x.junction[R::d1] = w.x[F::d1];
    x.junction[R::d2] = w.x[F::d2];
    x.junction[R::vbe] = w.x[F::vbe];
    return out;
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a

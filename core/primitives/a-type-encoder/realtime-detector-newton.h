// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// realtime-detector-newton.h: the real-time engine's Newton solve of the reduced detector system
// (plan docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 3; design
// docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md §4).
//
// Models: one joint solve per sample of the reduced system (realtime-detector-system.h), the loop's
//   line inside it:
//   - each iteration evaluates the drive law at the current line, then the rows and Jacobian, and
//     solves J·Δ = −f by Gaussian elimination in the fixed natural order (no pivot search;
//     solveDetectorJacobian6, solveFixedOrder6's operations on the Jacobian's structure only, the
//     same result: the optimisation pass, operator 2026-12-16). The order's conditioning over loud bursts is a test (Task 3's
//     conditioning test reports the growth factor, the condition estimate and the smallest pivot);
//   - the junction steps follow by substitution: Δd1 = Δanode1 − Δp − f_d1, Δd2 = Δanode2 − Δp −
//     f_d2, Δvbe = Δq − Δt − f_vbe;
//   - the trust region on the line (LineTrustRegion): when the proposed line step reverses the last
//     taken one (and exceeds kReversalFloorV, below which a sign change is ordinary convergence),
//     the allowed line step becomes half the proposed step; otherwise the allowance doubles. A
//     step over the allowance is scaled whole (nodes and junction steps) to it, and counts as
//     limited. The design adds it because the investigation's prototypes cycled without it; with
//     this implementation the fixture bursts converge without it (Task 3's report), so Task 6 runs
//     the stress set with and without it (RealtimeNewtonOptions::lineTrustRegion, a test switch);
//   - corner snapping (operator, 2026-12-16, plan Task 6 amendment): the loop law's slope jumps
//     where an attenuator FET pinches off (the caller's LineCorners, absolute lines), and Newton
//     cycled across those corners. A line step (after the trust region) that would cross a corner
//     is scaled whole to land on it (snapLineStep): when a step crosses both, on the lower (the
//     corners are kept ascending; Qn01's is the lower in every band), the rule the investigation
//     measured (0 failures over Task 6's set); landing on the nearer instead leaves 44.1 kHz band
//     4's −30 dBV 20.48 kHz burst at the cap (measured). A start already on a corner (within
//     kCornerArrivalV) may leave it. The linked control voltage's corner (LineCorners::link, the
//     kink of max(Vc_own, Vc_other); core effect design §7) is snapped the same way, after the
//     FET corners: only a step that crosses neither FET corner snaps to it. A snapped step counts
//     as limited;
//   - then each junction's proposal is limited on its own by the lab's limitJunctionStep, with the
//     lab's constants (the rectifier's for d1 and d2, Qn09's for vbe), as detector-newton.h does;
//   - before each solve the rows, the Jacobian and the junction residuals are checked finite: a
//     non-finite entry (a NaN drive, a NaN string law) is nonFiniteIterate, not a singular pivot;
//   - convergence: no step limited (trust region, corner or junction), and every |Δ| (nodes and junctions,
//     before limiting) under the step tolerance, 1e-7 V. The cap is 100 iterations. The outcome is
//     returned by value: converged, iterationCap, singularPivot or nonFiniteIterate. There is no
//     second method: a failure is reported, never retried another way (decision 7 at the caller);
//   - commitRealtimeStep: the next sample's companions from a converged solution, as the lab's
//     DetectorCircuit::accept commits them (Cn09 to D − anode 1, Cn08 to −D − anode 2, Cn06 to the
//     line, each i = (v − base)/k; Cn10's current (q − base)/(Rn37 + k) and its voltage base + k·i).
// Omits: the lab's residual check at accept; WARM and the trial memo (one solve per sample); the
//   compressor's loop law itself (the caller's DriveLaw); every rounding order the lab keeps for
//   bit-identity.
// Real-time: no allocation, no locks, no exceptions.
// Reference: detector-newton.h (newtonSolve), detector-circuit.h (prepare, accept),
//   primitives/circuit/models/junction-limit.h.

#include "primitives/a-type-encoder/realtime-detector-system.h"
#include "primitives/circuit/models/junction-limit.h"

#include <array>
#include <cmath>
#include <limits>

namespace acfx::a_type_encoder {

struct RealtimeNewtonOptions {
    double stepToleranceV = 1e-7;
    int maxIterations = 100;
    // The line's trust region. On in the engine; a test-only switch (operator, 2026-12-16) so the
    // stress set can be run with and without it (plan Task 6). Read once per solve, set at prepare.
    bool lineTrustRegion = true;
    // The rescue's own cap (realtime-joint-rescue.h; operator, 2026-12-16): the full joint system's
    // iterations on a sample at which this solve reached maxIterations. At least 1, at most the
    // default (kRealtimeRescueIterations), which bounds the stated worst case: prepare refuses others.
    int rescueMaxIterations = 200;
};

enum class RealtimeNewtonResult { converged, iterationCap, singularPivot, nonFiniteIterate };

// One solve's outcome, by value: the result; the iterations taken (the failing one included); how
// many were limited (trust region, corner snap or junction); the zero pivot's row on a singular
// pivot (−1 otherwise); the last iteration's largest |Δ| before limiting; and how many iterations
// were snapped to a corner.
struct RealtimeNewtonOutcome {
    RealtimeNewtonResult result;
    int iterations;
    int limitedIterations;
    int pivotRow;
    double lastMaxStepV;
    int snappedIterations = 0;
};

// The loop law's corners in the line (absolute volts, ascending; NaN for none, last): where the
// attenuator's slope jumps (a FET's pinch-off); and link, where max(Vc_own, Vc_other) turns
// (NaN when unlinked).
struct LineCorners {
    std::array<double, 2> line{std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    double link = std::numeric_limits<double>::quiet_NaN();
};

// Within this of a corner the line is on it, and a step may leave it.
inline constexpr double kCornerArrivalV = 1e-12;

struct LineStepScale {
    double scale;
    bool snapped;
};

// The step scale after corner snapping: the line step scale·dl from l0, if it would cross a corner
// (the start not on it), cut to land on it; of two crossed, the first in the corners' order, which
// the caller keeps ascending (header).
inline LineStepScale snapLineStep(double l0, double dl, double scale, const LineCorners& corners) noexcept {
    const double l1 = l0 + scale * dl;
    LineStepScale out{scale, false};
    for (double lk : corners.line) {
        if (!std::isfinite(lk) || !(std::fabs(l0 - lk) > kCornerArrivalV) || !((l0 - lk) * (l1 - lk) < 0.0)) continue;
        out = LineStepScale{(lk - l0) / dl, true};
        return out;
    }
    const double lk = corners.link;
    if (std::isfinite(lk) && std::fabs(l0 - lk) > kCornerArrivalV && (l0 - lk) * (l1 - lk) < 0.0) out = LineStepScale{(lk - l0) / dl, true};
    return out;
}

// Below this a reversal of the line step is ordinary Newton convergence, not a cycle.
inline constexpr double kReversalFloorV = 1e-3;

// The trust region on the line (header): one per solve, fed each proposed line step in turn.
class LineTrustRegion {
public:
    // The factor (≤ 1) the whole step is scaled by, for a proposed line step dl.
    double scaleFor(double dl) noexcept {
        if (dl * lastTaken_ < 0.0 && std::fabs(dl) > kReversalFloorV) {
            allowed_ = 0.5 * std::fabs(dl);
        } else {
            allowed_ *= 2.0;
        }
        const double scale = std::fabs(dl) > allowed_ ? allowed_ / std::fabs(dl) : 1.0;
        lastTaken_ = scale * dl;
        return scale;
    }
    double allowed() const noexcept {
        return allowed_;
    }

private:
    double allowed_ = std::numeric_limits<double>::infinity();
    double lastTaken_ = 0.0;
};

// Gaussian elimination of a (row-major 6×6, overwritten) with b, in the natural order, x = a⁻¹·b.
// Returns the row of a zero or non-finite pivot, or −1.
inline int solveFixedOrder6(std::array<double, 36>& a, std::array<double, 6>& b, std::array<double, 6>& x) noexcept {
    constexpr int n = 6;
    for (int c = 0; c < n; ++c) {
        const double pivot = a[static_cast<std::size_t>(c * n + c)];
        if (!(pivot != 0.0) || !std::isfinite(pivot)) return c;
        const double inv = 1.0 / pivot;
        for (int r = c + 1; r < n; ++r) {
            const double m = a[static_cast<std::size_t>(r * n + c)] * inv;
            for (int k = c; k < n; ++k) a[static_cast<std::size_t>(r * n + k)] -= m * a[static_cast<std::size_t>(c * n + k)];
            b[static_cast<std::size_t>(r)] -= m * b[static_cast<std::size_t>(c)];
        }
    }
    for (int r = n - 1; r >= 0; --r) {
        double s = b[static_cast<std::size_t>(r)];
        for (int k = r + 1; k < n; ++k) s -= a[static_cast<std::size_t>(r * n + k)] * x[static_cast<std::size_t>(k)];
        x[static_cast<std::size_t>(r)] = s / a[static_cast<std::size_t>(r * n + r)];
    }
    return -1;
}

// The same elimination as solveFixedOrder6, in the same order and with the same operations, on
// the detector Jacobian's structure only (header): rows anode1 {a1, p, l}, anode2 {a2, p, l}, tp67
// {a1, a2, p, q}, tp66 {p, q, t}, tp65 {q, t, l}, line {t, l}, with the fill of tp67 at l (from
// the anodes), tp66 at l and tp65 at l. The operations solveFixedOrder6 adds on structural zeros
// (x − m·0) leave every entry unchanged for finite entries, so the result is the same (to the sign
// of an exact zero); the pivot checks are the same, in the same order. Returns the bad pivot's row
// or −1.
inline int solveDetectorJacobian6(std::array<double, 36>& a, std::array<double, 6>& b, std::array<double, 6>& x) noexcept {
    const auto at = [&a](int r, int c) -> double& { return a[static_cast<std::size_t>(r * 6 + c)]; };
    const auto bad = [](double pivot) { return !(pivot != 0.0) || !std::isfinite(pivot); };
    if (bad(at(0, 0))) return 0;
    double m = at(2, 0) * (1.0 / at(0, 0));
    at(2, 2) -= m * at(0, 2);
    at(2, 5) -= m * at(0, 5);
    b[2] -= m * b[0];
    if (bad(at(1, 1))) return 1;
    m = at(2, 1) * (1.0 / at(1, 1));
    at(2, 2) -= m * at(1, 2);
    at(2, 5) -= m * at(1, 5);
    b[2] -= m * b[1];
    if (bad(at(2, 2))) return 2;
    m = at(3, 2) * (1.0 / at(2, 2));
    at(3, 3) -= m * at(2, 3);
    at(3, 5) -= m * at(2, 5);
    b[3] -= m * b[2];
    if (bad(at(3, 3))) return 3;
    m = at(4, 3) * (1.0 / at(3, 3));
    at(4, 4) -= m * at(3, 4);
    at(4, 5) -= m * at(3, 5);
    b[4] -= m * b[3];
    if (bad(at(4, 4))) return 4;
    m = at(5, 4) * (1.0 / at(4, 4));
    at(5, 5) -= m * at(4, 5);
    b[5] -= m * b[4];
    if (bad(at(5, 5))) return 5;
    x[5] = b[5] / at(5, 5);
    x[4] = (b[4] - at(4, 5) * x[5]) / at(4, 4);
    double t = b[3];
    t -= at(3, 4) * x[4];
    t -= at(3, 5) * x[5];
    x[3] = t / at(3, 3);
    t = b[2];
    t -= at(2, 3) * x[3];
    t -= at(2, 5) * x[5];
    x[2] = t / at(2, 2);
    t = b[1];
    t -= at(1, 2) * x[2];
    t -= at(1, 5) * x[5];
    x[1] = t / at(1, 1);
    t = b[0];
    t -= at(0, 2) * x[2];
    t -= at(0, 5) * x[5];
    x[0] = t / at(0, 0);
    return -1;
}

// 0 if every value is finite, NaN otherwise (v·0 is 0 for a finite v, NaN for an infinite or NaN
// one): one branch for a whole array.
// Four independent partial sums, so the additions do not form one dependent chain.
template <std::size_t N>
inline double nonFiniteProbe(const std::array<double, N>& v) noexcept {
    double p0 = 0.0, p1 = 0.0, p2 = 0.0, p3 = 0.0;
    std::size_t i = 0;
    for (; i + 4 <= N; i += 4) {
        p0 += v[i] * 0.0;
        p1 += v[i + 1] * 0.0;
        p2 += v[i + 2] * 0.0;
        p3 += v[i + 3] * 0.0;
    }
    for (; i < N; ++i) p0 += v[i] * 0.0;
    return (p0 + p1) + (p2 + p3);
}

// Newton from x (overwritten with the last iterate) under this mode; drive(line) gives the drive
// and its slope at an absolute line voltage; corners are the drive law's corners in the line
// (header).
template <class DriveLaw>
RealtimeNewtonOutcome realtimeNewtonSolve(RealtimeSystem& s, const DetectorElements& e, const StringTables& tables,
                                          StringTableStats& stats, const StepMode& mode, DriveLaw& drive,
                                          RealtimeUnknowns& x, const RealtimeNewtonOptions& options,
                                          const LineCorners& corners = LineCorners{}) noexcept {
    using L = RealtimeLayout;
    RealtimeNewtonOutcome out{RealtimeNewtonResult::iterationCap, 0, 0, -1, 0.0, 0};
    LineTrustRegion trust;
    const bool useTrustRegion = options.lineTrustRegion;
    const std::array<JunctionLimit, 3> limits{e.rectifierLimit, e.rectifierLimit, e.vbeLimit};
    std::array<double, 36> a{};
    std::array<double, 6> b{};
    std::array<double, 6> dx{};
    for (int it = 0; it < options.maxIterations; ++it) {
        out.iterations = it + 1;
        const DriveSample d = mode.rest ? DriveSample{0.0, 0.0} : drive(x.node[L::line]);
        evaluateRealtimeSystem(s, e, tables, stats, mode, d, x);
        if (nonFiniteProbe(s.f) + nonFiniteProbe(s.jac) + nonFiniteProbe(s.junctionResidual) != 0.0) {
            out.result = RealtimeNewtonResult::nonFiniteIterate;
            out.lastMaxStepV = std::numeric_limits<double>::quiet_NaN();
            return out;
        }
        a = s.jac;
        for (int i = 0; i < L::nodes; ++i) b[static_cast<std::size_t>(i)] = -s.f[static_cast<std::size_t>(i)];
        const int bad = solveDetectorJacobian6(a, b, dx);
        if (bad >= 0) {
            out.result = RealtimeNewtonResult::singularPivot;
            out.pivotRow = bad;
            return out;
        }
        std::array<double, 3> dd{dx[L::anode1] - dx[L::tp67] - s.junctionResidual[L::d1],
                                 dx[L::anode2] - dx[L::tp67] - s.junctionResidual[L::d2],
                                 dx[L::tp66] - dx[L::tp65] - s.junctionResidual[L::vbe]};
        // The largest |step|, NaN if any step is not finite.
        double maxStep = 0.0;
        for (double v : dx) maxStep = std::fabs(v) > maxStep ? std::fabs(v) : maxStep;
        for (double v : dd) maxStep = std::fabs(v) > maxStep ? std::fabs(v) : maxStep;
        if (nonFiniteProbe(dx) + nonFiniteProbe(dd) != 0.0) maxStep = std::numeric_limits<double>::quiet_NaN();
        out.lastMaxStepV = maxStep;
        const LineStepScale step = snapLineStep(x.node[L::line], dx[L::line],
                                                useTrustRegion ? trust.scaleFor(dx[L::line]) : 1.0, corners);
        const double scale = step.scale;
        if (step.snapped) ++out.snappedIterations;
        bool limited = scale < 1.0 || step.snapped;
        for (int i = 0; i < L::nodes; ++i) x.node[static_cast<std::size_t>(i)] += scale * dx[static_cast<std::size_t>(i)];
        for (int j = 0; j < L::junctions; ++j) {
            const double old = x.junction[static_cast<std::size_t>(j)];
            const double want = old + scale * dd[static_cast<std::size_t>(j)];
            const double got = limitJunctionStep(want, old, limits[static_cast<std::size_t>(j)]);
            if (got != want) limited = true;
            x.junction[static_cast<std::size_t>(j)] = got;
        }
        if (limited) ++out.limitedIterations;
        if (nonFiniteProbe(x.node) + nonFiniteProbe(x.junction) != 0.0 || std::isnan(maxStep)) {
            out.result = RealtimeNewtonResult::nonFiniteIterate;
            return out;
        }
        if (!limited && maxStep < options.stepToleranceV) {
            out.result = RealtimeNewtonResult::converged;
            return out;
        }
    }
    out.result = RealtimeNewtonResult::iterationCap;
    return out;
}

// The next sample's step mode from a converged solution x at drive D (header).
inline StepMode commitRealtimeStep(const StepMode& mode, const DetectorElements& e, const RealtimeUnknowns& x,
                                   double drive) noexcept {
    using L = RealtimeLayout;
    const auto advanced = [](const Companion& c, double v) {
        return Companion{c.k, v, (v - companionBase(c)) / c.k};
    };
    StepMode next = mode;
    next.rest = false;
    next.c09 = advanced(mode.c09, drive - x.node[L::anode1]);
    next.c08 = advanced(mode.c08, -drive - x.node[L::anode2]);
    const double base10 = companionBase(mode.c10);
    const double i10 = (x.node[L::tp66] - base10) / (e.r37 + mode.c10.k);
    next.c10 = Companion{mode.c10.k, base10 + mode.c10.k * i10, i10};
    next.c06 = advanced(mode.c06, x.node[L::line]);
    return next;
}

// The step mode at the band's rest for a sample rate, as DetectorCircuit::prepare sets it: k =
// h/(2C) per capacitor; Cn09 = −anode 1, Cn08 = −anode 2, Cn10 = tp66, Cn06 = the line, each i = 0.
inline StepMode realtimeRestStepMode(const DetectorElements& e, const DetectorRest<DriveNode::splitter>& rest,
                                     double sampleRateHz) noexcept {
    const double h = 1.0 / sampleRateHz;
    return StepMode{false, Companion{h / (2.0 * e.c08), -rest.anode2, 0.0}, Companion{h / (2.0 * e.c09), -rest.anode1, 0.0},
                    Companion{h / (2.0 * e.c10), rest.tp66, 0.0}, Companion{h / (2.0 * e.c06), rest.line, 0.0}};
}

}  // namespace acfx::a_type_encoder

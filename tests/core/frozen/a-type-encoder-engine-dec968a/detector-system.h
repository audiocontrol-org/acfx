// FROZEN COPY of core/labs/a-type-encoder/detector-system.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// detector-system.h: the A-type encoder lab's detector as one system of equations per sample:
// its rows and Jacobian, and the residual check of a solution.
//
// Models (tools/a-type-encoder-research/src/detector-elements-system.ts evaluateInto,
//   solutionResidualsInto, and detector-elements-stamp.ts; detector-elements-solve.ts
//   residualsWithin), for the adopted model (detector-elements.h) in absolute volts:
//   - rows: KCL at each node (amperes, the currents into the node); the rectifier junctions'
//     rows d − (anode − tp67) = 0; the Dn04-Dn05 row 2·vj + 2·rs·I(vj) − (tp67 − tp66) = 0;
//     Qn09's row vbe − (tp66 − tp65) = 0, its base current leaving tp66 and its emitter current
//     entering tp65; the attack rows I1(a1) − I2(a2) = 0 (amperes) and
//     a1 + a2 + (rs1 + rs2)·I1(a1) − (tp65 − line) = 0; the release row
//     r + rs·I(r) − (line − tp65) = 0. Each capacitor in "step" mode is its trapezoidal
//     companion i = (v − base)/k, k = h/(2C), base = v + k·i from its committed state; Cn10 is
//     behind Rn37 as (tp66 − base)/(Rn37 + k). In "rest" every capacitor is open;
//   - the same stamping order, so each row's sum and each Jacobian entry rounds as the
//     reference's does; the per-row sum of |branch current| (absF) for the KCL rounding floor;
//   - with atNodeVoltages, every branch at its node voltages on its own law (the rectifier at
//     anode − tp67, each junction string's common current by seriesCurrent, Qn09 at
//     tp66 − tp65): the KCL check form;
//   - checkSolution: one evaluation at node voltages with every capacitor open; KCL per node
//     under 1e-12 A + 16·ε·Σ|branch currents| (a capacitor's companion current included), and in
//     "step" each capacitor's trapezoidal identity v(n+1) − v(n) − k·(i(n+1) + i(n)) under
//     1e-12 V + 16·ε·[|v(n+1)| + |v(n)| + k·(|i(n+1)| + |i(n)|) + (R_series + k)·Σ_j |∂i/∂x_j|·|x_j|].
// The drive is the system's own: the signed splitter a, or tp66's absolute volts under the tp66
//   drive (the detector circuit adds the departure to the rest).
// Omits: the region search and the PWL branches (none in the adopted model); everything
//   detector-elements.h omits. A NaN propagates (the reference throws) into rows the solve and the
//   check refuse.
// Real-time: fixed-capacity std::array workspace; no allocation, no locks, no exceptions.

#include "core/frozen/a-type-encoder-engine-dec968a/dense-solve.h"
#include "core/frozen/a-type-encoder-engine-dec968a/detector-elements.h"

#include <array>
#include <cmath>
#include <limits>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// One capacitor's committed state (v, i) and k = h/(2C) (the reference's Companion).
struct Companion {
    double k, v, i;
};

// The companion's history term v + k·i (baseOf).
inline double companionBase(const Companion& c) noexcept {
    return c.v + c.k * c.i;
}

// "rest" (every capacitor open) or "step" with each capacitor's companion. Under the tp66 drive
// c08 and c09 are not read.
struct StepMode {
    bool rest;
    Companion c08, c09, c10, c06;
};

// The residual check's results: KCL per node in the order anode 1, anode 2, tp67, tp66, tp65,
// line, and the capacitors' identities in the order Cn08, Cn09, Cn10, Cn06, each with its limit;
// NaN where absent (a node not in the layout; every capacitor in "rest").
struct ResidualCheck {
    std::array<double, 6> kclA, kclLimitA;
    std::array<double, 4> capacitorV, capacitorLimitV;
    bool kclWithin, capacitorsWithin;
    bool within() const noexcept {
        return kclWithin && capacitorsWithin;
    }
};

// The rows, the row-major Jacobian, absF, and the Newton solve's scratch, for one layout.
template <DriveNode D>
struct Workspace {
    static constexpr int n = DetectorLayout<D>::size;
    std::array<double, n> f;
    std::array<double, n * n> jac;
    std::array<double, n> absF;
    DenseScratch<n> dense;
    std::array<double, n> proposed;
};

// The absolute part of each limit, and the rounding floor's relative unit 16·ε.
inline constexpr double kKclLimitA = 1e-12;
inline constexpr double kCapacitorLimitV = 1e-12;
inline constexpr double kRoundingUnit = 16.0 * std::numeric_limits<double>::epsilon();

namespace detector_system_detail {

template <DriveNode D>
inline void addJacobian(Workspace<D>& ws, int row, int col, double g) noexcept {
    if (col != kAbsent) {
        ws.jac[row * Workspace<D>::n + col] += g;
    }
}

// Current i from node `from` to node `to` (kAbsent: a fixed node), with dI/dx at up to two unknowns.
template <DriveNode D>
inline void branch(Workspace<D>& ws, int from, int to, double i, int c1, double g1, int c2, double g2) noexcept {
    if (from != kAbsent) {
        ws.f[from] += -i;
        ws.absF[from] += std::fabs(i);
        addJacobian(ws, from, c1, -g1);
        addJacobian(ws, from, c2, -g2);
    }
    if (to != kAbsent) {
        ws.f[to] += i;
        ws.absF[to] += std::fabs(i);
        addJacobian(ws, to, c1, g1);
        addJacobian(ws, to, c2, g2);
    }
}

// A junction row: its value and dRow/dx at up to four unknowns.
template <DriveNode D>
inline void row(Workspace<D>& ws, int r, double value, int c1, double g1, int c2, double g2, int c3, double g3, int c4,
                double g4) noexcept {
    ws.f[r] += value;
    addJacobian(ws, r, c1, g1);
    addJacobian(ws, r, c2, g2);
    addJacobian(ws, r, c3, g3);
    addJacobian(ws, r, c4, g4);
}

// One rectifier diode from its anode (an unknown) to tp67, with its bias resistor and coupling
// capacitor (stampAnode, configuration 3).
inline void stampAnode(Workspace<DriveNode::splitter>& ws, const DetectorElements& e, const StepMode& mode,
                       bool atNodeVoltages, const double* x, double p, int ai, double drive, double r,
                       const Companion& cap, int ji) noexcept {
    using L = DetectorLayout<DriveNode::splitter>;
    const double va = x[ai];
    branch(ws, kAbsent, ai, (e.rail38 - va) / r, ai, -1.0 / r, kAbsent, 0.0);
    if (!mode.rest) {
        branch(ws, kAbsent, ai, (drive - va - companionBase(cap)) / cap.k, ai, -1.0 / cap.k, kAbsent, 0.0);
    }
    const double vd = x[ji];
    const double current = e.rectifier.evaluateJunction(atNodeVoltages ? va - p : vd).current;
    branch(ws, ai, L::tp67, current, ji, e.rectifier.evaluateJunction(vd).conductance, kAbsent, 0.0);
    row(ws, ji, vd - (va - p), ji, 1.0, ai, -1.0, L::tp67, 1.0, kAbsent, 0.0);
}

// The rectifier, Rn35, Rn36, the pre-integrator pair and the Cn10 branch (stampFront).
inline void stampFront(Workspace<DriveNode::splitter>& ws, const DetectorElements& e, const StepMode& mode, double a,
                       bool atNodeVoltages, const double* x) noexcept {
    using L = DetectorLayout<DriveNode::splitter>;
    const double p = x[L::tp67];
    const double q = x[L::tp66];
    stampAnode(ws, e, mode, atNodeVoltages, x, p, L::anode1, a, e.r34, mode.c09, L::d1);
    stampAnode(ws, e, mode, atNodeVoltages, x, p, L::anode2, -a, e.r33, mode.c08, L::d2);
    branch(ws, L::tp67, kAbsent, (p - e.rail32) / e.r35, L::tp67, 1.0 / e.r35, kAbsent, 0.0);
    branch(ws, L::tp67, L::tp66, (p - q) / e.r36, L::tp67, 1.0 / e.r36, L::tp66, -1.0 / e.r36);
    const double vj = x[L::vj];
    const DiodeSample pre = e.pre.evaluateJunction(vj);
    branch(ws, L::tp67, L::tp66, atNodeVoltages ? seriesCurrent(e.preString, p - q, vj) : pre.current, L::vj,
           pre.conductance, kAbsent, 0.0);
    row(ws, L::vj, 2.0 * vj + 2.0 * e.pre.Rs * pre.current - (p - q), L::vj, 2.0 + 2.0 * e.pre.Rs * pre.conductance,
        L::tp67, -1.0, L::tp66, 1.0, kAbsent, 0.0);
    if (!mode.rest) {
        const double r = e.r37 + mode.c10.k;
        branch(ws, L::tp66, kAbsent, (q - companionBase(mode.c10)) / r, L::tp66, 1.0 / r, kAbsent, 0.0);
    }
}

}  // namespace detector_system_detail

// The rows and Jacobian into ws (header). x holds the layout's unknowns.
template <DriveNode D>
void evaluateInto(Workspace<D>& ws, const DetectorElements& e, const StepMode& mode, double drive, const double* x,
                  bool atNodeVoltages) noexcept {
    using namespace detector_system_detail;
    using L = DetectorLayout<D>;
    ws.f.fill(0.0);
    ws.jac.fill(0.0);
    ws.absF.fill(0.0);
    if constexpr (D == DriveNode::splitter) {
        stampFront(ws, e, mode, drive, atNodeVoltages, x);
    }
    const double t = x[L::tp65];
    const double l = x[L::line];
    double q = drive;
    if constexpr (D == DriveNode::splitter) {
        q = x[L::tp66];
    }
    const double vbe = x[L::vbe];
    const BjtSample qn = e.qn09.evaluate(atNodeVoltages ? q - t : vbe);
    branch(ws, L::tp66, kAbsent, qn.iB, L::vbe, qn.gB, kAbsent, 0.0);
    branch(ws, kAbsent, L::tp65, qn.iE, L::vbe, qn.gE, kAbsent, 0.0);
    row(ws, L::vbe, vbe - (q - t), L::vbe, 1.0, L::tp66, -1.0, L::tp65, 1.0, kAbsent, 0.0);
    branch(ws, L::tp65, kAbsent, (t - e.theveninEb) / e.rb, L::tp65, 1.0 / e.rb, kAbsent, 0.0);
    branch(ws, L::tp65, L::line, (t - l) / e.r40, L::tp65, 1.0 / e.r40, L::line, -1.0 / e.r40);
    const double a1 = x[L::a1];
    const double a2 = x[L::a2];
    const DiodeSample j1 = e.attack1.evaluateJunction(a1);
    const DiodeSample j2 = e.attack2.evaluateJunction(a2);
    const double rsA = e.attackRs;
    branch(ws, L::tp65, L::line, atNodeVoltages ? seriesCurrent(e.attackString, t - l, a2) : j1.current, L::a1,
           j1.conductance, kAbsent, 0.0);
    row(ws, L::a1, j1.current - j2.current, L::a1, j1.conductance, L::a2, -j2.conductance, kAbsent, 0.0, kAbsent, 0.0);
    row(ws, L::a2, a1 + a2 + rsA * j1.current - (t - l), L::a1, 1.0 + rsA * j1.conductance, L::a2, 1.0, L::tp65, -1.0,
        L::line, 1.0);
    const double r = x[L::r];
    const DiodeSample jr = e.release.evaluateJunction(r);
    branch(ws, L::line, L::tp65, atNodeVoltages ? seriesCurrent(e.releaseString, l - t, r) : jr.current, L::r,
           jr.conductance, kAbsent, 0.0);
    row(ws, L::r, r + e.release.Rs * jr.current - (l - t), L::r, 1.0 + e.release.Rs * jr.conductance, L::line, -1.0,
        L::tp65, 1.0, kAbsent, 0.0);
    branch(ws, L::line, kAbsent, l / e.leakOhm, L::line, 1.0 / e.leakOhm, kAbsent, 0.0);
    if (!mode.rest) {
        branch(ws, L::line, kAbsent, (l - companionBase(mode.c06)) / mode.c06.k, L::line, 1.0 / mode.c06.k, kAbsent,
               0.0);
    }
}

namespace detector_system_detail {

// Σ_j |J[r][j]|·|x_j| from the last evaluation's Jacobian (rowMagnitude).
template <DriveNode D>
inline double rowMagnitude(const Workspace<D>& ws, int r, const double* x) noexcept {
    double s = 0.0;
    for (int j = 0; j < Workspace<D>::n; ++j) {
        s += std::fabs(ws.jac[r * Workspace<D>::n + j]) * std::fabs(x[j]);
    }
    return s;
}

// One capacitor at node row r: KCL with its companion current ic, and its identity and limit.
template <DriveNode D>
inline void capacitorCheck(ResidualCheck& out, const Workspace<D>& ws, const double* x, int kclIndex, int capIndex,
                           int r, double vNext, double iNext, double ic, const Companion& comp,
                           double rSeries) noexcept {
    out.kclA[kclIndex] = ws.f[r] + ic;
    out.kclLimitA[kclIndex] = kKclLimitA + kRoundingUnit * (ws.absF[r] + std::fabs(ic));
    out.capacitorV[capIndex] = vNext - comp.v - comp.k * (iNext + comp.i);
    const double sum = std::fabs(vNext) + std::fabs(comp.v) + comp.k * (std::fabs(iNext) + std::fabs(comp.i)) +
                       (rSeries + comp.k) * rowMagnitude(ws, r, x);
    out.capacitorLimitV[capIndex] = kCapacitorLimitV + kRoundingUnit * sum;
}

}  // namespace detector_system_detail

// The residual check of a solution x (header): solutionResidualsInto and residualsWithin.
template <DriveNode D>
ResidualCheck checkSolution(Workspace<D>& ws, const DetectorElements& e, const StepMode& mode, double drive,
                            const double* x) noexcept {
    using namespace detector_system_detail;
    using L = DetectorLayout<D>;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    StepMode rest = mode;
    rest.rest = true;
    evaluateInto(ws, e, rest, drive, x, true);
    ResidualCheck out{};
    const std::array<int, 6> nodes{L::anode1, L::anode2, L::tp67, L::tp66, L::tp65, L::line};
    for (int k = 0; k < 6; ++k) {
        const int i = nodes[k];
        out.kclA[k] = i == kAbsent ? nan : ws.f[i];
        out.kclLimitA[k] = i == kAbsent ? nan : kKclLimitA + kRoundingUnit * ws.absF[i];
    }
    out.capacitorV.fill(nan);
    out.capacitorLimitV.fill(nan);
    if (!mode.rest) {
        if constexpr (D == DriveNode::splitter) {
            const double v09 = drive - x[L::anode1];
            const double v08 = -drive - x[L::anode2];
            const double n1 = ws.f[L::anode1];
            const double n2 = ws.f[L::anode2];
            capacitorCheck(out, ws, x, 0, 1, L::anode1, v09, -n1, (v09 - companionBase(mode.c09)) / mode.c09.k,
                           mode.c09, 0.0);
            capacitorCheck(out, ws, x, 1, 0, L::anode2, v08, -n2, (v08 - companionBase(mode.c08)) / mode.c08.k,
                           mode.c08, 0.0);
            const double q = x[L::tp66];
            const double i10 = ws.f[L::tp66];
            capacitorCheck(out, ws, x, 3, 2, L::tp66, q - e.r37 * i10, i10,
                           -(q - companionBase(mode.c10)) / (e.r37 + mode.c10.k), mode.c10, e.r37);
        }
        const double l = x[L::line];
        const double i06 = ws.f[L::line];
        capacitorCheck(out, ws, x, 5, 3, L::line, l, i06, -(l - companionBase(mode.c06)) / mode.c06.k, mode.c06, 0.0);
    }
    out.kclWithin = true;
    for (int k = 0; k < 6; ++k) {
        if (nodes[k] != kAbsent && !(std::fabs(out.kclA[k]) < out.kclLimitA[k])) {
            out.kclWithin = false;
        }
    }
    out.capacitorsWithin = true;
    if (!mode.rest) {
        const std::array<bool, 4> present{L::anode1 != kAbsent, L::anode1 != kAbsent, L::tp66 != kAbsent,
                                          L::line != kAbsent};
        for (int k = 0; k < 4; ++k) {
            if (present[k] && !(std::fabs(out.capacitorV[k]) < out.capacitorLimitV[k])) {
                out.capacitorsWithin = false;
            }
        }
    }
    return out;
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a

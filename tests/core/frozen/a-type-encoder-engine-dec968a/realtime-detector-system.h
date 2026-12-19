// FROZEN COPY of core/labs/a-type-encoder/realtime-detector-system.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// realtime-detector-system.h: the real-time engine's reduced detector system (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md, Task 3; design
// docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md §4, "R6x").
//
// Models: the lab's detector rows (detector-system.h evaluateInto, the splitter drive) reduced by
//   substitution, not re-derived:
//   - Unknowns: the six node voltages, in the lab's order: anode 1, anode 2, tp67 (p), tp66 (q),
//     tp65 (t), the line (l). The line is joint with the compressor's loop: the drive is a law of
//     the line, D(l), with slope D'(l), supplied by the caller (DriveSample), so the loop's
//     consistency equation is solved inside this system rather than by an outer bracket.
//   - Junction state, kept between iterations and limited one by one by the caller: the
//     rectifier junctions d1, d2 and Qn09's vbe. Their lab rows are the identities
//     d1 − (anode 1 − p) = 0, d2 − (anode 2 − p) = 0, vbe − (q − t) = 0 (stampAnode, evaluateInto);
//     here each identity's residual f_d is returned, and its Newton step Δd = Δ(node difference) −
//     f_d is substituted into the KCL rows. So each branch current i(d) enters a KCL row as
//     i(d) − g(d)·f_d with the node-difference Jacobian; after an unlimited step the identity holds.
//   - The strings as tabulated one-port laws of their terminal voltage (string-tables.h), which
//     replaces the lab's junction rows of the pair (vj, the Dn04-Dn05 row), the attack string (a1, a2:
//     I1(a1) − I2(a2) = 0 and a1 + a2 + rs·I1 − (t − l) = 0) and the release (r + rs·I(r) − (l − t) = 0)
//     by eliminating those junctions exactly: each string's current is I(v) at its terminal voltage.
//   - The KCL rows, currents into each node (detector-system.h branch, same branches and signs):
//       anode 1: (rail38 − a1)/Rn34 + (D − a1 − base09)/k09 − i_rect(d1) [+ g1·f_d1]
//       anode 2: (rail38 − a2)/Rn33 + (−D − a2 − base08)/k08 − i_rect(d2) [+ g2·f_d2]
//       tp67:    i_rect(d1) + i_rect(d2) − (p − rail32)/Rn35 − (p − q)/Rn36 − I_pre(p − q) [− g1·f_d1 − g2·f_d2]
//       tp66:    (p − q)/Rn36 + I_pre(p − q) − iB(vbe) − (q − base10)/(Rn37 + k10) [+ gB·f_vbe]
//       tp65:    iE(vbe) − (t − Eb)/Rb − (t − l)/Rn40 − I_att(t − l) + I_rel(l − t) [− gE·f_vbe]
//       line:    (t − l)/Rn40 + I_att(t − l) − I_rel(l − t) − l/R_leak − (l − base06)/k06
//     with the trapezoidal companions as the lab's (k = h/(2C), base = v + k·i; Cn10 behind Rn37).
//     In "rest" mode every capacitor is open, as the lab's StepMode{rest}; the drive is then not read.
//   - The Jacobian with respect to the six nodes, at fixed junction state, row-major: exactly the
//     derivative of the rows above (the tables' slopes are the interpolants' own derivatives), with
//     the drive's slope D'(l)/k09 and −D'(l)/k08 in the line column of the anode rows.
// Omits: the lab's residual check (checkSolution: the engine is compared with the lab by its
//   outputs, plan Tasks 4-6); the tp66 drive; the string internals (not kept); every ordering of
//   floating-point sums the lab keeps for bit-identity with the reference (the engine is held to a
//   tolerance, not bits).
// Real-time: no allocation, no locks, no exceptions (the tables are read unchecked: the caller
//   checks built() at prepare); out-of-table string evaluations, non-finite inputs and non-finite
//   exact laws are counted in the caller's StringTableStats.
// Reference: detector-system.h (evaluateInto, stampAnode, stampFront), detector-elements.h,
//   string-tables.h.

#include "core/frozen/a-type-encoder-engine-dec968a/detector-rest.h"
#include "core/frozen/a-type-encoder-engine-dec968a/detector-system.h"
#include "core/frozen/a-type-encoder-engine-dec968a/string-tables.h"

#include <array>
#include <cmath>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// The reduced system's node order (the lab's first six unknowns) and the junction state's order.
struct RealtimeLayout {
    static constexpr int nodes = 6;
    static constexpr int anode1 = 0, anode2 = 1, tp67 = 2, tp66 = 3, tp65 = 4, line = 5;
    static constexpr int junctions = 3;
    static constexpr int d1 = 0, d2 = 1, vbe = 2;
};

// The engine's unknowns: the nodes (absolute volts) and the junction state (volts).
struct RealtimeUnknowns {
    std::array<double, RealtimeLayout::nodes> node;
    std::array<double, RealtimeLayout::junctions> junction;
};

// The drive at the splitter for the current line, and its slope dD/dl (the loop's law).
struct DriveSample {
    double drive;
    double slope;
};

// One evaluation: the KCL rows f, the Jacobian (row-major, 6×6) and the junction identities'
// residuals f_d (d1, d2, vbe), each d − (its node difference).
struct RealtimeSystem {
    std::array<double, RealtimeLayout::nodes> f;
    std::array<double, RealtimeLayout::nodes * RealtimeLayout::nodes> jac;
    std::array<double, RealtimeLayout::junctions> junctionResidual;
};

// The lab's rest as the engine's unknowns: its six nodes and its d1, d2, vbe.
inline RealtimeUnknowns realtimeUnknownsFromRest(const DetectorRest<DriveNode::splitter>& rest) noexcept {
    using L = DetectorLayout<DriveNode::splitter>;
    return RealtimeUnknowns{{rest.x[L::anode1], rest.x[L::anode2], rest.x[L::tp67], rest.x[L::tp66], rest.x[L::tp65],
                             rest.x[L::line]},
                            {rest.x[L::d1], rest.x[L::d2], rest.x[L::vbe]}};
}

// The reduced rows and Jacobian at x under this mode and drive (header).
inline void evaluateRealtimeSystem(RealtimeSystem& s, const DetectorElements& e, const StringTables& tables,
                                   StringTableStats& stats, const StepMode& mode, const DriveSample& drive,
                                   const RealtimeUnknowns& x) noexcept {
    using L = RealtimeLayout;
    constexpr int n = L::nodes;
    const double va1 = x.node[L::anode1], va2 = x.node[L::anode2], p = x.node[L::tp67], q = x.node[L::tp66];
    const double t = x.node[L::tp65], l = x.node[L::line];
    const double d1 = x.junction[L::d1], d2 = x.junction[L::d2], vbe = x.junction[L::vbe];
    s.f.fill(0.0);
    s.jac.fill(0.0);
    const auto J = [&s](int r, int c) -> double& { return s.jac[static_cast<std::size_t>(r * n + c)]; };

    // The junction identities (stampAnode's rows for d1 and d2; evaluateInto's vbe row).
    const double fd1 = d1 - (va1 - p);
    const double fd2 = d2 - (va2 - p);
    const double fvbe = vbe - (q - t);
    s.junctionResidual = {fd1, fd2, fvbe};

    // The rectifier junctions (stampAnode) and Qn09 (evaluateInto), at the junction state.
    const DiodeSample r1 = e.rectifier.evaluateJunction(d1);
    const DiodeSample r2 = e.rectifier.evaluateJunction(d2);
    const BjtSample qn = e.qn09.evaluate(vbe);
    // The strings (string-tables.h), at their terminal voltages.
    const StringLawSample pre = tables.preTable().eval(p - q, stats);
    const StringLawSample att = tables.attackTable().eval(t - l, stats);
    const StringLawSample rel = tables.releaseTable().eval(l - t, stats);

    // Anode 1 (stampAnode with anode1, +drive through Cn09, Rn34).
    s.f[L::anode1] = (e.rail38 - va1) / e.r34 - r1.current + r1.conductance * fd1;
    J(L::anode1, L::anode1) = -1.0 / e.r34 - r1.conductance;
    J(L::anode1, L::tp67) = r1.conductance;
    // Anode 2 (stampAnode with anode2, −drive through Cn08, Rn33).
    s.f[L::anode2] = (e.rail38 - va2) / e.r33 - r2.current + r2.conductance * fd2;
    J(L::anode2, L::anode2) = -1.0 / e.r33 - r2.conductance;
    J(L::anode2, L::tp67) = r2.conductance;
    if (!mode.rest) {
        const double k09 = mode.c09.k, k08 = mode.c08.k;
        s.f[L::anode1] += (drive.drive - va1 - companionBase(mode.c09)) / k09;
        J(L::anode1, L::anode1) += -1.0 / k09;
        J(L::anode1, L::line) += drive.slope / k09;
        s.f[L::anode2] += (-drive.drive - va2 - companionBase(mode.c08)) / k08;
        J(L::anode2, L::anode2) += -1.0 / k08;
        J(L::anode2, L::line) += -drive.slope / k08;
    }
    // tp67 (stampFront: the rectifiers in, Rn35 to the 3.2 V rail, Rn36 and the pair to tp66).
    s.f[L::tp67] = r1.current + r2.current - (p - e.rail32) / e.r35 - (p - q) / e.r36 - pre.current -
                   r1.conductance * fd1 - r2.conductance * fd2;
    J(L::tp67, L::anode1) = r1.conductance;
    J(L::tp67, L::anode2) = r2.conductance;
    J(L::tp67, L::tp67) = -r1.conductance - r2.conductance - 1.0 / e.r35 - 1.0 / e.r36 - pre.conductance;
    J(L::tp67, L::tp66) = 1.0 / e.r36 + pre.conductance;
    // tp66 (stampFront: Rn36 and the pair from tp67, Cn10 behind Rn37; evaluateInto: Qn09's base).
    s.f[L::tp66] = (p - q) / e.r36 + pre.current - qn.iB + qn.gB * fvbe;
    J(L::tp66, L::tp67) = 1.0 / e.r36 + pre.conductance;
    J(L::tp66, L::tp66) = -1.0 / e.r36 - pre.conductance - qn.gB;
    J(L::tp66, L::tp65) = qn.gB;
    if (!mode.rest) {
        const double r10 = e.r37 + mode.c10.k;
        s.f[L::tp66] += -(q - companionBase(mode.c10)) / r10;
        J(L::tp66, L::tp66) += -1.0 / r10;
    }
    // tp65 (evaluateInto: Qn09's emitter in, Rb to the Thevenin source, Rn40, attack and release).
    s.f[L::tp65] = qn.iE - (t - e.theveninEb) / e.rb - (t - l) / e.r40 - att.current + rel.current - qn.gE * fvbe;
    J(L::tp65, L::tp66) = qn.gE;
    J(L::tp65, L::tp65) = -qn.gE - 1.0 / e.rb - 1.0 / e.r40 - att.conductance - rel.conductance;
    J(L::tp65, L::line) = 1.0 / e.r40 + att.conductance + rel.conductance;
    // The line (evaluateInto: Rn40, attack and release from tp65, the leak, Cn06).
    s.f[L::line] = (t - l) / e.r40 + att.current - rel.current - l / e.leakOhm;
    J(L::line, L::tp65) = 1.0 / e.r40 + att.conductance + rel.conductance;
    J(L::line, L::line) = -1.0 / e.r40 - att.conductance - rel.conductance - 1.0 / e.leakOhm;
    if (!mode.rest) {
        s.f[L::line] += -(l - companionBase(mode.c06)) / mode.c06.k;
        J(L::line, L::line) += -1.0 / mode.c06.k;
    }
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-detector-hand.h: hand-written laws and scalar bisections for the A-type encoder
// lab's detector tests (test code, not core code; doctest-free).
//
// Models: each law written out from the generated card parameters, independently of the lab's
//   headers and of core/primitives: a diode junction I = is·expm1(v/(n·V_T)) + isr·expm1(v/(nr·V_T));
//   Qn09's forward-active law I_C = IS·expm1(Vbe/(NF·V_T)), I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T)),
//   I_E = I_C + I_B, zero at Vbe ≤ 0; and each junction string's junction voltages at a branch
//   voltage by plain bisection: the Dn04-Dn05 pair (2·vj + 2·rs·I(vj) = v), the attack string
//   (I1(a1) = I2(a2), a1 + a2 + (rs1 + rs2)·I1(a1) = v, nested), the release (r + rs·I(r) = v).
// Omits: Newton, limiting, and anything the lab's solver does; speed (bisection to the last ulp).
// Reference: the laws as tools/a-type-encoder-research/src/diode.ts, qn09.ts and
//   detector-elements-system.ts state them (plan docs/superpowers/plans/
//   2026-12-16-a-type-encoder-cpp-lab.md, Tasks 6-8).

#include "primitives/a-type-encoder/a-type-encoder-card-parameters.h"

#include <cmath>
#include <stdexcept>

namespace acfx::test_support::detector_hand {

namespace gen = acfx::a_type_encoder::generated;

inline double thermalVoltage() {
    return (1.380649e-23 * 300.15) / 1.602176634e-19;
}

inline double junctionCurrent(const gen::DiodeParameters& d, double v) {
    const double vt = thermalVoltage();
    return d.is * std::expm1(v / (d.n * vt)) + d.isr * std::expm1(v / (d.nr * vt));
}

struct Qn09Currents {
    double iB, iE;
};

inline Qn09Currents qn09Currents(double vbe) {
    if (vbe <= 0.0) {
        return Qn09Currents{0.0, 0.0};
    }
    const gen::Qn09Parameters& q = gen::kQn09;
    const double vt = thermalVoltage();
    const double iC = q.is * std::expm1(vbe / (q.nf * vt));
    const double iB = iC / q.bf + q.ise * std::expm1(vbe / (q.ne * vt));
    return Qn09Currents{iB, iC + iB};
}

// The root of an increasing f on [lo, hi] (f(lo) ≤ 0 ≤ f(hi)) by bisection to the last ulp.
template <class F>
double bisectIncreasing(F f, double lo, double hi) {
    if (!(f(lo) <= 0.0 && f(hi) >= 0.0)) {
        throw std::runtime_error("detector hand solve: the bracket does not straddle the root");
    }
    for (int k = 0; k < 4000; ++k) {
        const double mid = 0.5 * (lo + hi);
        if (mid == lo || mid == hi) {
            return mid;
        }
        if (f(mid) < 0.0) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return 0.5 * (lo + hi);
}

// The Dn04-Dn05 pair's common junction voltage at branch voltage v.
inline double pairJunction(double v) {
    const gen::DiodeParameters& d = gen::kDiode1N914;
    const auto f = [&](double vj) { return 2.0 * vj + 2.0 * d.rs * junctionCurrent(d, vj) - v; };
    return bisectIncreasing(f, -std::fabs(v) - 0.1, std::fabs(v) + 0.1);
}

// The pair's current at branch voltage v.
inline double pairCurrent(double v) {
    return junctionCurrent(gen::kDiode1N914, pairJunction(v));
}

struct AttackJunctions {
    double a1, a2, current;
};

// The attack string Dn06 (1N914, a1) then Dn07 (SFD108, a2) at branch voltage v.
inline AttackJunctions attackJunctions(double v) {
    const gen::DiodeParameters& d1 = gen::kDiode1N914;
    const gen::DiodeParameters& d2 = gen::kDiodeSfd108;
    const auto a2For = [&](double current) {
        return bisectIncreasing([&](double a2) { return junctionCurrent(d2, a2) - current; }, -2.0, 60.0);
    };
    const auto f = [&](double a1) {
        const double current = junctionCurrent(d1, a1);
        return a1 + a2For(current) + (d1.rs + d2.rs) * current - v;
    };
    const double a1 = bisectIncreasing(f, -std::fabs(v) - 0.1, std::fabs(v) + 0.1);
    const double current = junctionCurrent(d1, a1);
    return AttackJunctions{a1, a2For(current), current};
}

// The release Dn08 (1N914 with its rs) junction voltage at branch voltage v.
inline double releaseJunction(double v) {
    const gen::DiodeParameters& d = gen::kDiode1N914;
    const auto f = [&](double r) { return r + d.rs * junctionCurrent(d, r) - v; };
    return bisectIncreasing(f, -std::fabs(v) - 0.1, std::fabs(v) + 0.1);
}

inline double releaseCurrent(double v) {
    return junctionCurrent(gen::kDiode1N914, releaseJunction(v));
}

// The detector's rest by nested scalar bisection, every capacitor open (plan Task 7). Laws as
// above; the element values are the raw card values, the derived ones formed here:
// Eb = rail_9v1·Rn38/(Rn38 + Rn39), rb = Rn38 ∥ Rn39, leak = Rn10 + Rn11 ∥ Rn12. Given tp65 = T:
//   the line L from the line's KCL, (T − L)/Rn40 + I_attack(T − L) − I_release(L − T) = L/leak;
//   Qn09's I_E from tp65's KCL, I_E = (T − Eb)/rb + L/leak, and Vbe from I_E (so tp66 = T + Vbe);
//   tp67 − tp66 from tp66's KCL, (tp67 − tp66)/Rn36 + I_pair(tp67 − tp66) = I_B;
//   each rectifier current I_k = Is·expm1((3.8 − Rn33·I_k − tp67)/(n·V_T)) (Rn33 = Rn34 asserted);
// and T itself from tp67's KCL, 2·I_k = (tp67 − 3.2)/Rn35 + I_B.
struct HandRest {
    double anode, tp67, tp66, tp65, line;
};

struct HandDownstream {
    double tp65, line, vbe, iE;
};

// The line at tp65 = T from the line's KCL (raw card values of `p`).
inline double lineAt(const gen::BandParameters& p, double t) {
    const double leak = p.r10 + p.r11 * p.r12 / (p.r11 + p.r12);
    const auto f = [&](double l) {
        return -((t - l) / p.r40 + attackJunctions(t - l).current - releaseCurrent(l - t) - l / leak);
    };
    return bisectIncreasing(f, 0.0, t);
}

// Vbe at emitter current iE >= 0.
inline double vbeForEmitterCurrent(double iE) {
    return bisectIncreasing([&](double vbe) { return qn09Currents(vbe).iE - iE; }, -0.1, 1.2);
}

// tp65's KCL at tp65 = T with tp66 = q imposed: Qn09's I_E(q − T) less (T − Eb)/rb and the line's current.
inline HandDownstream downstreamAt(const gen::BandParameters& p, double t, double q) {
    const double l = lineAt(p, t);
    return HandDownstream{t, l, q - t, qn09Currents(q - t).iE};
}

// tp65 and the line with tp66 held at q (absolute), every capacitor open (plan Task 8's leak divider).
inline HandDownstream downstreamWithTp66(const gen::BandParameters& p, double q) {
    const double eb = p.rail91 * p.r38 / (p.r38 + p.r39);
    const double rb = p.r38 * p.r39 / (p.r38 + p.r39);
    const double leak = p.r10 + p.r11 * p.r12 / (p.r11 + p.r12);
    const auto f = [&](double t) {
        const double l = lineAt(p, t);
        return (t - eb) / rb + l / leak - qn09Currents(q - t).iE;
    };
    const double t = bisectIncreasing(f, eb, q);
    return downstreamAt(p, t, q);
}

inline HandRest solveRestByHand(const gen::BandParameters& p) {
    if (p.r33 != p.r34) {
        throw std::runtime_error("detector hand rest: needs Rn33 = Rn34");
    }
    const gen::DiodeParameters& d = gen::kDiode1N914;
    const double vt = thermalVoltage();
    const double eb = p.rail91 * p.r38 / (p.r38 + p.r39);
    const double rb = p.r38 * p.r39 / (p.r38 + p.r39);
    const double leak = p.r10 + p.r11 * p.r12 / (p.r11 + p.r12);
    struct Front {
        double tp67, tp66, line, anode, residual;
    };
    const auto front = [&](double t) {
        const double l = lineAt(p, t);
        const double iE = (t - eb) / rb + l / leak;
        const double vbe = vbeForEmitterCurrent(iE);
        const double q = t + vbe;
        const double iB = qn09Currents(vbe).iB;
        const double v = bisectIncreasing([&](double u) { return u / p.r36 + pairCurrent(u) - iB; }, -1.0, 1.0);
        const double pp = q + v;
        const double i = bisectIncreasing(
            [&](double c) { return c - d.is * std::expm1((p.rail38 - p.r33 * c - pp) / (d.n * vt)); }, -1e-3, 1e-3);
        return Front{pp, q, l, p.rail38 - p.r33 * i, 2.0 * i - (pp - p.rail32) / p.r35 - iB};
    };
    const double t = bisectIncreasing([&](double u) { return -front(u).residual; }, eb + 0.05, 3.6);
    const Front f = front(t);
    return HandRest{f.anode, f.tp67, f.tp66, t, f.line};
}

}  // namespace acfx::test_support::detector_hand

// FROZEN COPY of core/primitives/circuit/models/forward-active-bjt.h at commit dec968a: part of the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0; frozen after review, 2026-12-17). Namespace acfx::frozen::a_type_encoder_engine_dec968a.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

#include "core/frozen/a-type-encoder-engine-dec968a/circuit-junction-limit.h"

#include <algorithm>
#include <cmath>

// forward-active-bjt.h: a bipolar transistor's forward-active DC law in its base-emitter
// junction voltage (physics only).
//
// Models: the A-type encoder reference's Qn09 law exactly (tools/a-type-encoder-research/src/
//   qn09.ts qn09Into), at a fixed thermal voltage Vt:
//     I_C = Is·expm1(Vbe/(nf·Vt));
//     I_B = I_C/bf + Ise·expm1(Vbe/(ne·Vt))   (the base-emitter recombination term);
//     I_E = I_C + I_B;
//   with gB = dI_B/dVbe and gE = dI_E/dVbe their analytic derivatives. At Vbe ≤ 0 the device is
//   cut off: every current and conductance is 0 and `active` is false. The law's own currents are
//   0 at Vbe = 0, so the currents are continuous across the boundary (the conductances are not:
//   they step from 0 to Is/(nf·Vt)·(1 + 1/bf) + Ise/(ne·Vt)). The operator chose this form over the
//   smooth Gummel-Poon one (plan docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md,
//   operator decisions). A NaN Vbe propagates into NaN currents (the reference throws; this law
//   is noexcept and its caller's residual check sees the NaN).
// Omits, as qn09.ts states: the collector side entirely (no V_CE or V_BC dependence: the Early
//   voltages VAF and VAR are not modelled); RB, RE and RC; high injection (IKF, IKR);
//   base-collector leakage (ISC, NC) and reverse operation (BR, NR); temperature (XTI, XTB, EG;
//   Vt is fixed by the caller); every charge and capacitance parameter. No netlist element and no
//   stamp: the caller writes its own rows (the shared primitives carry the laws only; design
//   docs/superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md, Correction).
// Limiting: junctionLimit() gives the base-emitter junction's constants as a diode's are built,
//   with Is + Ise and min(nf, ne) (qn09.ts qn09Limit), for limitJunctionStep (junction-limit.h).
// Header-only; no state, no heap, no I/O; standard library only.

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// evaluate()'s result: the terminal currents (A) and the two conductances (S) at one Vbe.
struct BjtSample {
    double iC;    // collector current, into the collector
    double iB;    // base current, into the base
    double iE;    // emitter current, out of the emitter (I_C + I_B)
    double gB;    // dI_B/dVbe
    double gE;    // dI_E/dVbe
    bool active;  // false when cut off (Vbe ≤ 0)
};

struct ForwardActiveBjt {
    double Is;   // transport saturation current (A)
    double nf;   // forward emission coefficient
    double bf;   // forward current gain
    double Ise;  // base-emitter recombination saturation current (A)
    double ne;   // base-emitter recombination emission coefficient
    double Vt;   // thermal voltage (V)

    BjtSample evaluate(double vbe) const noexcept {
        if (vbe <= 0.0) {
            return BjtSample{0.0, 0.0, 0.0, 0.0, 0.0, false};
        }
        const double nfvt = nf * Vt;
        const double nevt = ne * Vt;
        const double iC = Is * std::expm1(vbe / nfvt);
        const double gC = (Is / nfvt) * std::exp(vbe / nfvt);
        const double iB = iC / bf + Ise * std::expm1(vbe / nevt);
        const double gB = gC / bf + (Ise / nevt) * std::exp(vbe / nevt);
        return BjtSample{iC, iB, iC + iB, gB, gC + gB, true};
    }

    JunctionLimit junctionLimit() const noexcept {
        const double nvt = std::min(nf, ne) * Vt;
        return JunctionLimit{nvt, nvt * std::log(nvt / (std::sqrt(2.0) * (Is + Ise)))};
    }
};

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a
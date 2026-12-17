// FROZEN COPY of core/primitives/circuit/models/junction-limit.h at commit dec968a: part of the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0; frozen after review, 2026-12-17). Namespace acfx::frozen::a_type_encoder_engine_dec968a.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

#include <cmath>

// junction-limit.h: Newton step limiting for a pn junction's voltage, forward and reverse.
//
// Models: ngspice's DEVpnjlim as the A-type encoder's TypeScript reference applies it
//   (tools/a-type-encoder-research/src/detector-elements-solve.ts limitJunction, with
//   junction-newton.ts pnjlim and junctionLimit). Given a junction's limiting constants
//   {nvt, vcrit}, a Newton proposal vNew and the previous iterate vOld:
//     - forward: when vNew > vcrit and |vNew − vOld| > 2·nvt, the step is taken through the
//       junction's logarithmic response: vOld + nvt·ln(1 + (vNew − vOld)/nvt) from vOld > 0
//       (vcrit if that log argument is not positive), or nvt·ln(vNew/nvt) from vOld ≤ 0;
//     - reverse: otherwise, a proposal below 0 stops at −vOld − 1 from a forward vOld > 0, or at
//       2·vOld − 1 from vOld ≤ 0; a proposal at or above that floor is untouched;
//     - every other proposal is returned unchanged.
//   The limit never moves a fixed point: once the iterates settle, no branch fires.
// Omits: ngspice's fetlim/limvds (FET limits) and the voltage-dependent vcrit of temperature
//   scaling; the constants themselves, which each junction law builds (Diode::junctionLimit,
//   ForwardActiveBjt::junctionLimit): nvt the steeper exponential's n·Vt, and
//   vcrit = nvt·ln(nvt/(√2·I_sat)) with I_sat the sum of the law's saturation currents.
// Physics only: header-only, no state, no heap, no I/O; standard library only.

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// A junction's limiting constants: the steeper exponential's scale n·Vt (V) and the critical
// voltage vcrit (V) above which a large forward step is taken logarithmically.
struct JunctionLimit {
    double nvt;
    double vcrit;
};

// The limited junction voltage for the Newton proposal vNew from the previous iterate vOld
// (limitJunction in the reference, in its operation order).
inline double limitJunctionStep(double vNew, double vOld, const JunctionLimit& limit) noexcept {
    if (vNew > limit.vcrit && std::fabs(vNew - vOld) > 2.0 * limit.nvt) {
        if (vOld > 0.0) {
            const double arg = 1.0 + (vNew - vOld) / limit.nvt;
            return arg > 0.0 ? vOld + limit.nvt * std::log(arg) : limit.vcrit;
        }
        return limit.nvt * std::log(vNew / limit.nvt);
    }
    if (vNew < 0.0) {
        const double floor = vOld > 0.0 ? -vOld - 1.0 : 2.0 * vOld - 1.0;
        if (vNew < floor) return floor;
    }
    return vNew;
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a
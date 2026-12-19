// FROZEN COPY of core/labs/a-type-encoder/detector-elements.h at commit dec968a: the real-time engine's bit-identity
// reference for the core effect plan (docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 0). Namespace acfx::frozen::a_type_encoder_engine_dec968a, macros ACFX_FROZEN_ENGINE_DEC968A_*.
// Never edit: the tests compare the live engine with it, side by side on one machine.
#pragma once

// detector-elements.h: one band's detector circuit for the A-type encoder lab, under the adopted
// model (CARD_ELEMENTS topology, every diode exponential), and its unknowns' layout per drive.
//
// Models (tools/a-type-encoder-research/src/detector-elements-circuit.ts elementsCircuit with
//   law "exponential-all" and topology CARD_ELEMENTS; detector-elements-junctions.ts;
//   detector-elements-branch.ts; detector-elements-system.ts layoutFor):
//   - the element values the detector reads, from the generated card parameters;
//   - the junction laws (core/primitives/circuit/models): the rectifier Dn02/Dn03, one 1N914 each
//     with no series resistance in its branch; the Dn04-Dn05 pair, two identical 1N914 junctions
//     with a common junction voltage vj, each with its rs; the attack string Dn06-Dn07, 1N914 (a1)
//     then SFD108 (a2), each with its rs; the release Dn08, one 1N914 (r) with its rs; Qn09, the
//     BC169 stand-in's forward-active law; each junction's limiting constants;
//   - the unknowns' order per drive: the splitter drive's 13 (anode 1, anode 2, tp67, tp66, tp65,
//     the line, then d1, d2, vj, vbe, a1, a2, r) and the tp66 drive's 6 (tp65, the line, vbe, a1,
//     a2, r), as layoutFor orders them for CARD_ELEMENTS and for its { drive: "tp66" } form;
//   - a junction string's common current at its branch voltage (branchLawCurrent's string case,
//     seriesCurrent: rtsafe in the reference junction's voltage, in the reference's operation
//     order), for the KCL check at node voltages.
// Omits: the PWL laws, the single-source and ideal-anode rectifier configurations and downstream
//   "none" (not the adopted model; with every diode exponential the reference's region search has
//   no PWL branch, so its single region is the only one); as detector-elements-circuit.ts states,
//   the splitter's source resistance, Cn07, Cn06's return through Qn06's emitter, and Qn09's
//   collector side. Where the reference throws (a string current that does not converge or meets
//   a NaN), seriesCurrent returns quiet NaN, which the residual check then refuses.
// Real-time: everything here is a value type; seriesCurrent allocates nothing and does not throw.
// detectorElementsForBand runs at prepare time and throws for a band outside 1-4.

#include "core/frozen/a-type-encoder-engine-dec968a/a-type-encoder-card-parameters.h"
#include "core/frozen/a-type-encoder-engine-dec968a/circuit-diode.h"
#include "core/frozen/a-type-encoder-engine-dec968a/circuit-forward-active-bjt.h"
#include "core/frozen/a-type-encoder-engine-dec968a/circuit-junction-limit.h"
#include "core/frozen/a-type-encoder-engine-dec968a/circuit-node.h"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace acfx::frozen::a_type_encoder_engine_dec968a {

// Which node the detector is driven at: the splitter (the signed drive a, anode 1 taking +a
// through Cn09 and anode 2 −a through Cn08), or tp66 imposed as an ideal source (the reference's
// { node: "tp66" }: no rectifier or pre-integrator modelled).
enum class DriveNode { splitter, tp66 };

// An index that is not an unknown in this layout (the reference's null).
inline constexpr int kAbsent = -1;

template <DriveNode D>
struct DetectorLayout;

template <>
struct DetectorLayout<DriveNode::splitter> {
    static constexpr int size = 13;
    static constexpr int anode1 = 0, anode2 = 1, tp67 = 2, tp66 = 3, tp65 = 4, line = 5;
    static constexpr int d1 = 6, d2 = 7, vj = 8, vbe = 9, a1 = 10, a2 = 11, r = 12;
};

template <>
struct DetectorLayout<DriveNode::tp66> {
    static constexpr int size = 6;
    static constexpr int anode1 = kAbsent, anode2 = kAbsent, tp67 = kAbsent, tp66 = kAbsent, tp65 = 0, line = 1;
    static constexpr int d1 = kAbsent, d2 = kAbsent, vj = kAbsent, vbe = 2, a1 = 3, a2 = 4, r = 5;
};

// A string of junctions in series as branchLawCurrent solves it (detector-elements-branch.ts
// stringOf): the reference junction (the one with a recombination term, else the first), at most
// one other, the lowest −IS the others can carry (+infinity with none), and the summed rs.
struct JunctionString {
    Diode reference;
    Diode other;
    bool hasOther;
    double floor;
    double rs;
};

// One band's detector under the adopted model (header).
struct DetectorElements {
    int band;
    double rail38, rail32, theveninEb, rb;
    double r33, r34, c08, c09, r35, r36, r37, c10, r40, c06, leakOhm;
    Diode rectifier;  // Dn02, Dn03 (1N914), no rs in the branch
    Diode pre;        // each of Dn04, Dn05 (1N914), with its rs
    Diode attack1;    // Dn06 (1N914), junction a1
    Diode attack2;    // Dn07 (SFD108), junction a2
    double attackRs;  // rs of Dn06 + rs of Dn07
    Diode release;    // Dn08 (1N914), junction r
    ForwardActiveBjt qn09;
    JunctionString preString, attackString, releaseString;
    JunctionLimit rectifierLimit, preLimit, vbeLimit, attack1Limit, attack2Limit, releaseLimit;
};

namespace detector_elements_detail {

inline Diode junctionLaw(const generated::DiodeParameters& p) noexcept {
    return Diode{kGround, kGround, p.is, p.n, generated::kThermalVoltage, p.isr, p.nr, p.rs};
}

}  // namespace detector_elements_detail

// The band's detector from the generated card parameters; throws std::invalid_argument for a band
// outside 1-4.
inline DetectorElements detectorElementsForBand(int band) {
    if (band < 1 || band > 4) {
        throw std::invalid_argument("a-type encoder detector: no compressor band " + std::to_string(band) +
                                    ": bands are 1-4");
    }
    using detector_elements_detail::junctionLaw;
    const generated::BandParameters& p = generated::kBandParameters[band - 1];
    const Diode d1n914 = junctionLaw(generated::kDiode1N914);
    const Diode sfd108 = junctionLaw(generated::kDiodeSfd108);
    const generated::Qn09Parameters& q = generated::kQn09;
    const double infinity = std::numeric_limits<double>::infinity();
    DetectorElements e{};
    e.band = band;
    e.rail38 = p.rail38;
    e.rail32 = p.rail32;
    e.theveninEb = p.theveninEb;
    e.rb = p.rb;
    e.r33 = p.r33;
    e.r34 = p.r34;
    e.c08 = p.c08;
    e.c09 = p.c09;
    e.r35 = p.r35;
    e.r36 = p.r36;
    e.r37 = p.r37;
    e.c10 = p.c10;
    e.r40 = p.r40;
    e.c06 = p.c06;
    e.leakOhm = p.leakOhm;
    e.rectifier = d1n914;
    e.pre = d1n914;
    e.attack1 = d1n914;
    e.attack2 = sfd108;
    e.attackRs = d1n914.Rs + sfd108.Rs;
    e.release = d1n914;
    e.qn09 = ForwardActiveBjt{q.is, q.nf, q.bf, q.ise, q.ne, generated::kThermalVoltage};
    // stringOf: the pair's reference is its first junction; the attack's is the SFD108, the one with
    // a recombination term; the release is one junction alone. rs = (0 + rs_first) + rs_second.
    e.preString = JunctionString{d1n914, d1n914, true, d1n914.Is, (0.0 + d1n914.Rs) + d1n914.Rs};
    e.attackString = JunctionString{sfd108, d1n914, true, d1n914.Is, (0.0 + d1n914.Rs) + sfd108.Rs};
    e.releaseString = JunctionString{d1n914, d1n914, false, infinity, 0.0 + d1n914.Rs};
    e.rectifierLimit = d1n914.junctionLimit();
    e.preLimit = d1n914.junctionLimit();
    e.vbeLimit = e.qn09.junctionLimit();
    e.attack1Limit = d1n914.junctionLimit();
    e.attack2Limit = sfd108.junctionLimit();
    e.releaseLimit = d1n914.junctionLimit();
    return e;
}

// The string's common current at branch voltage v (detector-elements-branch.ts seriesCurrent, in
// its operation order); quiet NaN where the reference throws (header). start is a first guess for
// the reference junction's voltage, taken when strictly inside the bracket (between 0 and v); any
// other value, NaN included, starts from the bracket's midpoint as the reference does. The guess
// moves only where rtsafe begins (the operator's FAST_CHECK, plan A after Task 9): the checks pass
// the converged junction voltage, so the iteration starts at its answer.
inline double seriesCurrent(const JunctionString& s, double v, double start) noexcept {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    if (!std::isfinite(v)) {
        return nan;
    }
    if (v == 0.0) {
        return 0.0;
    }
    const double vt = generated::kThermalVoltage;
    double lo = v < 0.0 ? v : 0.0;
    double hi = v > 0.0 ? v : 0.0;
    double u = start > lo && start < hi ? start : 0.5 * (lo + hi);
    double dxOld = hi - lo;
    double dx = dxOld;
    for (int it = 0; it < 500; ++it) {
        const DiodeSample at = s.reference.evaluateJunction(u);
        const double i = at.current;
        double f = -std::numeric_limits<double>::infinity();
        double d = std::numeric_limits<double>::infinity();
        if (i > -s.floor) {
            double sum = u + s.rs * i - v;
            double slope = s.rs;
            if (s.hasOther) {
                const Diode& m = s.other;
                sum += m.n * vt * std::log1p(i / m.Is);
                slope += (m.n * vt) / (m.Is + i);
            }
            f = sum;
            d = 1.0 + slope * at.conductance;
        }
        if (std::isnan(f)) {
            return nan;
        }
        if (f == 0.0) {
            return i;
        }
        if (f < 0.0) {
            lo = u;
        } else {
            hi = u;
        }
        const double newton = u - f / d;
        const bool usable = std::isfinite(newton) && newton > lo && newton < hi &&
                            std::fabs(2.0 * f) <= std::fabs(dxOld * d);
        dxOld = dx;
        const double next = usable ? newton : 0.5 * (lo + hi);
        if (next == lo || next == hi || next == u) {
            return s.reference.evaluateJunction(u).current;
        }
        dx = next - u;
        u = next;
        if (std::fabs(dx) * d < 1e-16) {
            return s.reference.evaluateJunction(u).current;
        }
    }
    return nan;
}

}  // namespace acfx::frozen::a_type_encoder_engine_dec968a

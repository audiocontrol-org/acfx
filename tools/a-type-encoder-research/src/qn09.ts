// Sensitivity only: not scored, not adopted, not used to tune. Qn09, the detector's emitter
// follower (tp66 into tp65), on the BC169 stand-in's forward-active law, for the detector
// elements variants (design §3.2, as amended by decision 2(b) of the elements plan).
//
// Modelled, in the junction voltage Vbe at the nominal THERMAL_VOLTAGE (300.15 K):
//   I_C = IS·expm1(Vbe/(NF·V_T));
//   I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T))   (the stand-in's base-emitter recombination term);
//   I_E = I_C + I_B.
// For Vbe <= 0 the follower is cut off: every current is 0. The law's own currents are 0 at
// Vbe = 0, so the currents are continuous across the boundary.
//
// Parameters: BC169.IS, BC169.NF, BC169.BF, BC169.ISE and BC169.NE, vendored from audio-circuits
// lib/sim/models/BC169.spice (card-values.json, Estimated). The stand-in is Zetex's BC414B
// parameter set; the drawing prints BC169C. No claim rests on the absolute Vbe.
//
// Omitted stand-in parameters, and stated:
//   - RB, RE and RC (each under 1 ohm);
//   - VAF = 80 V and VAR = 12.5 V (Early effect: in Gummel-Poon the forward current scales by about
//     1 + |V_bc|/VAF - Vbe/VAR, so VAR's term offsets part of VAF's);
//   - IKF and IKR (high injection);
//   - ISC and NC (base-collector leakage), BR and NR (reverse operation);
//   - XTI, XTB and EG (temperature; the model runs at the nominal 300.15 K);
//   - the charge and capacitance parameters.
import { cardValue } from "@/card-values";
import { THERMAL_VOLTAGE } from "@/diode";
import { solveIncreasing, type JunctionLimit, type Point } from "@/junction-newton";

export interface Qn09Model {
  is: number;
  nf: number;
  bf: number;
  ise: number;
  ne: number;
}

/** The BC169 stand-in's parameters from the card values (cardValue throws on a missing one). */
export function qn09Model(): Qn09Model {
  return {
    is: cardValue("BC169.IS"),
    nf: cardValue("BC169.NF"),
    bf: cardValue("BC169.BF"),
    ise: cardValue("BC169.ISE"),
    ne: cardValue("BC169.NE"),
  };
}

/** Qn09's currents at one junction voltage; gE and gB are dI_E/dVbe and dI_B/dVbe. */
export interface Qn09Point {
  vbe: number;
  iC: number;
  iE: number;
  iB: number;
  gE: number;
  gB: number;
  active: boolean;
}

export function qn09AtVbe(m: Qn09Model, vbe: number): Qn09Point {
  const out: Qn09Point = { vbe, iC: 0, iE: 0, iB: 0, gE: 0, gB: 0, active: false };
  qn09Into(m, vbe, out);
  return out;
}

/** qn09AtVbe into a caller's point, with no allocation (the elements' Newton rows). */
export function qn09Into(m: Qn09Model, vbe: number, out: Qn09Point): void {
  if (Number.isNaN(vbe)) throw new Error(`Qn09: Vbe is NaN`);
  out.vbe = vbe;
  if (vbe <= 0) {
    out.iC = 0;
    out.iE = 0;
    out.iB = 0;
    out.gE = 0;
    out.gB = 0;
    out.active = false;
    return;
  }
  const nfvt = m.nf * THERMAL_VOLTAGE;
  const nevt = m.ne * THERMAL_VOLTAGE;
  const iC = m.is * Math.expm1(vbe / nfvt);
  const gC = (m.is / nfvt) * Math.exp(vbe / nfvt);
  const iB = iC / m.bf + m.ise * Math.expm1(vbe / nevt);
  const gB = gC / m.bf + (m.ise / nevt) * Math.exp(vbe / nevt);
  out.iC = iC;
  out.iE = iC + iB;
  out.iB = iB;
  out.gE = gC + gB;
  out.gB = gB;
  out.active = true;
}

/**
 * The junction voltage at emitter current iE >= 0. The root of iE(Vbe) − iE lies in
 * [0, NF·V_T·log1p(BF/(BF + 1)·iE/IS)]: iE(0) = 0, and at the upper end the IS/NF/BF terms alone
 * already carry iE, to which the recombination term only adds.
 */
export function qn09Vbe(m: Qn09Model, iE: number): number {
  if (!(iE >= 0)) throw new Error(`Qn09: no Vbe for emitter current ${iE} A (needs iE >= 0)`);
  if (iE === 0) return 0;
  const hi = m.nf * THERMAL_VOLTAGE * Math.log1p(((m.bf / (m.bf + 1)) * iE) / m.is);
  const f = (vbe: number): Point => {
    const p = qn09AtVbe(m, vbe);
    return { v: p.iE - iE, d: p.gE };
  };
  return solveIncreasing(f, 0, hi, hi, 1e-15, 0, `Qn09 Vbe at ${iE} A`);
}

/** Limiting constants for Vbe, as junctionLimit builds a diode's, with is + ise and min(NF, NE). */
export function qn09Limit(m: Qn09Model): JunctionLimit {
  const nvt = Math.min(m.nf, m.ne) * THERMAL_VOLTAGE;
  return { nvt, vcrit: nvt * Math.log(nvt / (Math.SQRT2 * (m.is + m.ise))) };
}

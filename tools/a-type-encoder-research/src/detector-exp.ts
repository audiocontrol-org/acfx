// Sensitivity only (not scored, not adopted): the detector's rectifier with exponential diodes
// in place of the PWL tangent at 0.1 mA (final review I2; Task 4 review Minor 3).
//
// At rest the rectifier current through Rn35 is sub-µA, far below the 0.1 mA tangent, so the
// PWL rectifier hides the exponential knee exactly where the compression onset sits. Here Dn02
// and Dn03 follow the 1N914 model's junction law I = IS·(e^(V/(N·VT)) − 1), with their anodes
// at 3.8 V ± a (a = amplifierGain·v_mix, ideal sources, as the PWL model takes them) and the
// common cathode tp67 pulled toward 3.2 V by Rn35.
//
// Omitted, and stated: the diodes' RS (0.65 ohm: under 1 mV at 1 mA) and the anode bias
// resistors Rn33/Rn34 (6.8K: about 2 mV at the rest current). Everything after tp67 (the
// pre-integrator's PWL Dn04-Dn05, Qn09 and the integrator) is the block model's, unchanged.
//
// Voltages are relative to this model's own rest cathode, so the zero-signal state is 0 and
// the control-voltage mapping (gain-law.md, "Composition") takes only the rise, as before.
import { cardValue } from "@/card-values";
import type { Band } from "@/detector";
import { THERMAL_VOLTAGE, diodeCurrent, diodeModel, type DiodeModel } from "@/diode";
import type { DetectorCircuit, DetectorState, PreIntegratorResult } from "@/detector-step";
import { preAtJunction, type PreNetwork } from "@/detector-exp-network";
import { solveIncreasing, type Point } from "@/junction-newton";

export interface ExponentialRectifier {
  diode: DiodeModel;
  /** Absolute rest cathode (tp67) with exponential diodes, volts. */
  restCathodeV: number;
  /** Rest current through Rn35, amperes. */
  restCurrentA: number;
  /** Anode rest bias above the rest cathode: 3.8 V less restCathodeV. */
  anodeBiasV: number;
  /** 3.2 V less restCathodeV: Rn35's pull, relative to the rest cathode. */
  e35: number;
}

function junction(m: DiodeModel, v: number): { i: number; g: number } {
  const nvt = m.n * THERMAL_VOLTAGE;
  const e = Math.exp(v / nvt);
  return { i: m.is * (e - 1), g: (m.is / nvt) * e };
}

/** The self-consistent rest point: 2·I(3.8 − p) = (p − 3.2)/Rn35, by bisection. */
export function exponentialRectifier(band: Band): ExponentialRectifier {
  const m = diodeModel("1N914");
  const hi = cardValue("rail_3v8");
  const lo = cardValue("rail_3v2");
  const r35 = cardValue(`R${band}35`);
  let a = lo;
  let b = hi;
  for (let k = 0; k < 200; k++) {
    const p = 0.5 * (a + b);
    if (2 * diodeCurrent(m, hi - p) > (p - lo) / r35) a = p;
    else b = p;
  }
  const p = 0.5 * (a + b);
  return { diode: m, restCathodeV: p, restCurrentA: (p - lo) / r35, anodeBiasV: hi - p, e35: lo - p };
}

/** The circuit with Rn35's pull taken relative to the exponential rest cathode. */
export function exponentialCircuit(c: DetectorCircuit, r: ExponentialRectifier): DetectorCircuit {
  return { ...c, e35: r.e35 };
}

export function exponentialRestState(): DetectorState {
  return { v10: 0, i10: 0, line: 0, i06: 0, tp66: 0 };
}

/**
 * Current into the pre-integrator for cathode p (relative), with Cn10 stepped by the
 * trapezoidal rule: base is Cn10's history term and k = h/(2·Cn10). Dn04-Dn05 are the block
 * model's PWL pair across Rn36. Returns the current and its derivative in p. The default
 * pre-integrator network; detector-exp-network.ts gives the exponential alternative.
 */
export const pwlPreNetwork: PreNetwork = (c, p, base, k) => {
  const off = 1 / (c.r36 + k + c.r37);
  const iOff = (p - base) * off;
  const x = p - base - (k + c.r37) * iOff;
  if (x <= c.preThreshold) return { i: iOff, di: off };
  // i = x/R36 + (x − thr)/ron with x = p − base − (k + R37)·i.
  const g = 1 / c.r36 + 1 / c.preOhm;
  const den = 1 + g * (k + c.r37);
  return { i: (g * (p - base) - c.preThreshold / c.preOhm) / den, di: g / den };
};

/**
 * Pre-integrator step with the exponential rectifier, for rectifier drive s = |a| (V). pre is
 * the pre-integrator network: the PWL Dn04-Dn05 by default. Returns Cn10's voltage and current,
 * tp66, and the solved cathode tp67 (relative to this model's rest cathode).
 */
export function exponentialPreIntegratorStep(
  c: DetectorCircuit, r: ExponentialRectifier, prev: DetectorState, s: number, h: number,
  pre: PreNetwork = pwlPreNetwork,
): PreIntegratorResult {
  const k = h / (2 * c.c10);
  const base = prev.v10 + k * prev.i10;
  const u = r.anodeBiasV;
  // KCL at tp67: f(p) = I(u + s − p) + I(u − s − p) − (p − E35)/Rn35 − i_pre(p), decreasing in p.
  const f = (p: number): { v: number; d: number } => {
    const d1 = junction(r.diode, u + s - p);
    const d2 = junction(r.diode, u - s - p);
    const q = pre(c, p, base, k);
    return { v: d1.i + d2.i - (p - c.e35) / c.r35 - q.i, d: -d1.g - d2.g - 1 / c.r35 - q.di };
  };
  let lo = Math.min(c.e35, base) - 1;
  let hi = Math.max(u + s, base, c.e35) + 1;
  if (pre.junction !== undefined) return junctionPreStep(c, r, pre.junction, base, k, s, lo, hi, prev.tp66);
  if (!(f(lo).v > 0) || !(f(hi).v < 0)) throw new Error(`exponential rectifier: tp67 not bracketed for drive ${s} V`);
  // Newton safeguarded by the bracket (rtsafe): bisect when Newton leaves the bracket or does
  // not halve the step. To 1e-13 V.
  let p = Math.min(Math.max(prev.tp66, lo), hi);
  let dxOld = hi - lo;
  let dx = dxOld;
  let converged = false;
  for (let it = 0; it < 300 && !converged; it++) {
    const y = f(p);
    if (y.v > 0) lo = p;
    else hi = p;
    const newton = p - y.v / y.d;
    const usable = Number.isFinite(newton) && newton > lo && newton < hi && Math.abs(2 * y.v) <= Math.abs(dxOld * y.d);
    dxOld = dx;
    const next = usable ? newton : 0.5 * (lo + hi);
    dx = next - p;
    converged = Math.abs(dx) < 1e-13 || hi - lo < 1e-13;
    p = next;
  }
  if (!converged) throw new Error(`exponential rectifier: tp67 did not converge for drive ${s} V (bracket ${lo}..${hi})`);
  const i = pre(c, p, base, k).i;
  const v = base + k * i;
  return { v10: v, i10: i, tp66: v + c.r37 * i, tp67: p };
}

/**
 * The step for a pre-integrator network of two identical junctions m (exponentialPreNetwork):
 * solved in their junction voltage vj, of which tp67 and the network current are explicit
 * (preAtJunction), so no solve is nested. KCL at tp67 as above, as an increasing function of vj
 * (p and the network current both rise with vj); converged when the step in p is under 1e-13 V.
 * The p bracket [pLo, pHi] maps to vj in [min(0, (pLo − base)/2), max(0, (pHi − base)/2)],
 * because |p − base| >= 2·|vj| with the same sign.
 */
function junctionPreStep(
  c: DetectorCircuit, r: ExponentialRectifier, m: DiodeModel, base: number, k: number, s: number, pLo: number, pHi: number, pGuess: number,
): PreIntegratorResult {
  const u = r.anodeBiasV;
  const g = (vj: number): Point => {
    const q = preAtJunction(c, m, vj, base, k);
    const d1 = junction(r.diode, u + s - q.p);
    const d2 = junction(r.diode, u - s - q.p);
    return { v: q.i + (q.p - c.e35) / c.r35 - d1.i - d2.i, d: q.di + (1 / c.r35 + d1.g + d2.g) * q.dp, scale: q.dp };
  };
  const lo = Math.min(0, 0.5 * (pLo - base));
  const hi = Math.max(0, 0.5 * (pHi - base));
  const label = `exponential rectifier and pre-integrator: tp67 for drive ${s} V, Cn10 history ${base} V`;
  if (!(g(lo).v < 0) || !(g(hi).v > 0)) throw new Error(`${label}: not bracketed in vj ${lo}..${hi}`);
  const guess = (0.5 * (Math.min(Math.max(pGuess, pLo), pHi) - base)) / (1 + (k + c.r37) / c.r36);
  const vj = solveIncreasing(g, lo, hi, guess, 1e-13, 0, label);
  const q = preAtJunction(c, m, vj, base, k);
  const i = q.i;
  const v = base + k * i;
  return { v10: v, i10: i, tp66: v + c.r37 * i, tp67: q.p };
}

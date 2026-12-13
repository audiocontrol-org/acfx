// Sensitivity only (not scored, not adopted, not used to tune): the detector's pre-integrator
// and integrator with exponential diodes in place of the block model's PWL tangents.
//
// detector-exp.ts gives the rectifier (Dn02, Dn03) the 1N914 junction law; here the remaining
// detector diodes get theirs too, so the share of the compression-onset offset that the PWL
// thresholds account for can be measured. Modelled:
//   - Dn04-Dn05 (two 1N914 in series) across Rn36, into Rn37 and Cn10 (pre-integrator);
//   - Dn06-Dn07 (1N914 then SFD108, attack, tp65 to the line) and Dn08 (one 1N914, release,
//     line to tp65) across Rn40, into Cn06 (integrator);
//   - Qn09 as in detector-step.ts: a follower that holds tp65 = tp66 while it sources current,
//     and cuts off otherwise, leaving tp65 to Rn38 ∥ Rn39 (Thevenin eb, rb) and the integrator.
// Each diode follows its model's junction law (diodeModel, card values, at THERMAL_VOLTAGE)
// with its series resistance RS. Each capacitor steps by the trapezoidal rule.
//
// Omitted, as detector-step.ts omits them: the coupling capacitors Cn07-Cn09, the control-line
// leak through R110 and the gate divider, and the splitter's source resistance.
//
// SFD108 restriction: Dn07's SFD108 law is a stand-in model. No claim about the detector's
// absolute threshold may rest on it.
//
// Solving (ruling R5): the per-sample path never nests a root solve. The pre-integrator is
// solved in the Dn04-Dn05 junction voltage (both junctions are identical, so every network
// quantity is explicit in it; detector-exp.ts solves tp67 the same way when the network carries
// its junction), and the integrator is one Newton system in the line, tp65 and the junction
// voltages (detector-exp-integrator.ts). DiodePair's voltage/current/conductance remain for
// tests and inspection; they solve per call and are not on the per-sample path.
//
// Numerical note: a diode pair's current is a double, and in deep reverse bias it sits within
// one ulp of minus the saturation current; there the current is returned to double resolution,
// and the voltage it maps back to is bounded (about −3.6 V for a 1N914 pair).
import { THERMAL_VOLTAGE, diodeCurrent, diodeModel, type DiodeModel, type DiodeType } from "@/diode";
import type { DetectorCircuit, DetectorState } from "@/detector-step";
import { exponentialIntegratorStepJunctions } from "@/detector-exp-integrator";
import { junctionIV, solveIncreasing, type Point } from "@/junction-newton";

export interface DiodePair {
  /** The junctions in series, forward from the first to the last; each with its RS. */
  readonly junctions: readonly DiodeModel[];
  /** Voltage across the pair at current i (forward from the first diode to the second). */
  voltage(i: number): number;
  /** Current through the pair at voltage v. */
  current(v: number): number;
  /** dI/dV at voltage v. */
  conductance(v: number): number;
}

/**
 * Current into Rn37 and Cn10 for relative tp67 voltage p, and its derivative in p. When
 * junction is set, the network is Rn36 ∥ two identical such junctions in series, and
 * exponentialPreIntegratorStep solves tp67 in that junction voltage instead of calling it.
 */
export interface PreNetwork {
  (c: DetectorCircuit, p: number, base: number, k: number): { i: number; di: number };
  readonly junction?: DiodeModel;
}

export interface IntegratorDiodes {
  attack: DiodePair;
  release: DiodePair;
}

/** Junction voltage at current i, for i above −(IS + ISR). Used by DiodePair only. */
function junctionVoltage(m: DiodeModel, i: number): number {
  const floor = m.is + m.isr;
  if (!(i > -floor)) throw new Error(`${m.type}: current ${i} A is at or below the saturation current −${floor} A`);
  const vt = THERMAL_VOLTAGE;
  if (m.isr === 0) return m.n * vt * Math.log1p(i / m.is);
  if (i === 0) return 0;
  // Each term alone bounds the root: on the side of zero the root lies on, the sum exceeds
  // either term in magnitude, so the single-term solutions bound it from outside.
  const single = [m.n * vt * Math.log1p(i / m.is), m.nr * vt * Math.log1p(i / m.isr)].filter(Number.isFinite);
  let lo: number;
  let hi: number;
  if (i > 0) {
    lo = 0;
    hi = Math.min(...single);
  } else {
    hi = 0;
    lo = single.length > 0 ? Math.max(...single) : -1;
    for (let n = 0; diodeCurrent(m, lo) > i; n++) {
      if (n > 60) throw new Error(`${m.type}: junction voltage for ${i} A not bracketed (down to ${lo} V)`);
      lo *= 2;
    }
  }
  const f = (vj: number): Point => {
    const j = junctionIV(m, vj);
    return { v: j.i - i, d: j.g };
  };
  return solveIncreasing(f, lo, hi, 0.5 * (lo + hi), 1e-16, 0, `${m.type} junction voltage at ${i} A`);
}

function seriesDiodes(models: readonly DiodeModel[], name: string): DiodePair {
  const floor = Math.min(...models.map((m) => m.is + m.isr));
  const rs = models.reduce((s, m) => s + m.rs, 0);
  const voltage = (i: number): number => {
    if (!(i > -floor)) throw new Error(`${name}: current ${i} A is at or below −${floor} A`);
    return models.reduce((s, m) => s + junctionVoltage(m, i), rs * i);
  };
  const slope = (i: number): number => models.reduce((s, m) => s + 1 / junctionIV(m, junctionVoltage(m, i)).g, rs);
  // One-entry memo: conductance(v) straight after current(v) reuses that solve. The pair is
  // otherwise stateless; the memo cannot return a value for a different v.
  let lastV = NaN;
  let lastI = NaN;
  const current = (v: number): number => {
    if (v === lastV) return lastI;
    if (!Number.isFinite(v)) throw new Error(`${name}: non-finite voltage ${v}`);
    let i = 0;
    if (v !== 0) {
      let lo = -floor;
      let hi = 0;
      if (v > 0) {
        lo = 0;
        hi = 1e-12;
        for (let n = 0; voltage(hi) < v; n++) {
          if (n > 60) throw new Error(`${name}: current at ${v} V not bracketed (up to ${hi} A)`);
          hi *= 4;
        }
      }
      // f(i) = V(i) − v is increasing; at lo = −floor it is −∞ and is never evaluated there.
      const f = (x: number): Point => ({ v: voltage(x) - v, d: slope(x) });
      i = solveIncreasing(f, lo, hi, v > 0 ? 0.5 * hi : -0.5 * floor, 0, 1e-13, `${name} current at ${v} V`);
    }
    lastV = v;
    lastI = i;
    return i;
  };
  return { junctions: models, voltage, current, conductance: (v: number): number => 1 / slope(current(v)) };
}

/** Two diodes in series, forward from a to b, each with its RS. */
export function diodePair(a: DiodeType, b: DiodeType): DiodePair {
  return seriesDiodes([diodeModel(a), diodeModel(b)], `${a}-${b} pair`);
}

/** One diode with its RS, under the DiodePair interface. */
export function singleDiode(a: DiodeType): DiodePair {
  return seriesDiodes([diodeModel(a)], a);
}

/** The pre-integrator network at junction voltage vj of each of its two identical diodes. */
export interface PreAtJunction {
  /** tp67, relative, and its derivative in vj. */
  p: number;
  dp: number;
  /** Current into Rn37 and Cn10, and its derivative in vj. */
  i: number;
  di: number;
}

/**
 * Rn36 ∥ (two junctions m in series, with their RS), into Rn37 and Cn10 (trapezoidal: history
 * base, k = h/(2·Cn10)). Every quantity is explicit in the junction voltage vj.
 */
export function preAtJunction(c: DetectorCircuit, m: DiodeModel, vj: number, base: number, k: number): PreAtJunction {
  const j = junctionIV(m, vj);
  const x = 2 * vj + 2 * m.rs * j.i;
  const dx = 2 + 2 * m.rs * j.g;
  const i = x / c.r36 + j.i;
  const di = dx / c.r36 + j.g;
  const r = k + c.r37;
  return { p: base + x + r * i, dp: dx + r * di, i, di };
}

/**
 * Rn36 ∥ the pair, in series with Rn37 and Cn10. The pair's two junctions must be identical
 * (Dn04-Dn05 are both 1N914): then p is explicit in their junction voltage, and i(p) is one
 * bracketed scalar solve in it. For p − base = u the root lies between 0 and u/2, since
 * |p − base| >= 2·|vj| with the same sign.
 */
export function exponentialPreNetwork(pair: DiodePair): PreNetwork {
  const [m, other, ...rest] = pair.junctions;
  if (m === undefined || other === undefined || rest.length > 0 || other.type !== m.type) {
    throw new Error(`exponential pre-integrator: needs two identical junctions, got ${pair.junctions.map((j) => j.type).join("-")}`);
  }
  const evaluate = (c: DetectorCircuit, p: number, base: number, k: number): { i: number; di: number } => {
    const half = 0.5 * (p - base);
    const f = (vj: number): Point => {
      const q = preAtJunction(c, m, vj, base, k);
      return { v: q.p - p, d: q.dp, scale: q.dp };
    };
    const vj = solveIncreasing(f, Math.min(0, half), Math.max(0, half), half / (1 + (k + c.r37) / c.r36), 1e-15, 0, `exponential pre-integrator at p ${p} V, base ${base} V`);
    const q = preAtJunction(c, m, vj, base, k);
    return { i: q.i, di: q.di / q.dp };
  };
  return Object.assign(evaluate, { junction: m });
}

export function integratorDiodes(): IntegratorDiodes {
  return { attack: diodePair("1N914", "SFD108"), release: singleDiode("1N914") };
}

/**
 * Integrator step with exponential bypass diodes; Qn09 active (tp65 = tp66) or cut off. One
 * Newton system in the line, tp65 and the junction voltages (detector-exp-integrator.ts).
 */
export function exponentialIntegratorStep(
  c: DetectorCircuit, dio: IntegratorDiodes, prev: DetectorState, tp66: number, h: number,
): { line: number; i06: number; tp65: number; qn09Active: boolean } {
  const [a1, a2, ...more] = dio.attack.junctions;
  const [r, ...moreR] = dio.release.junctions;
  if (a1 === undefined || a2 === undefined || more.length > 0) throw new Error(`exponential integrator: the attack string needs two junctions, got ${dio.attack.junctions.length}`);
  if (r === undefined || moreR.length > 0) throw new Error(`exponential integrator: the release needs one junction, got ${dio.release.junctions.length}`);
  return exponentialIntegratorStepJunctions(c, { attack: [a1, a2], release: r }, prev, tp66, h);
}

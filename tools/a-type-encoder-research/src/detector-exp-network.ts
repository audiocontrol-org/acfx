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
// Numerical note: a diode pair's current is a double, and in deep reverse bias it sits within
// one ulp of minus the saturation current; there the current is returned to double resolution,
// and the voltage it maps back to is bounded (about −3.6 V for a 1N914 pair).
import { THERMAL_VOLTAGE, diodeCurrent, diodeModel, type DiodeModel, type DiodeType } from "@/diode";
import type { DetectorCircuit, DetectorState } from "@/detector-step";

export interface DiodePair {
  /** Voltage across the pair at current i (forward from the first diode to the second). */
  voltage(i: number): number;
  /** Current through the pair at voltage v. */
  current(v: number): number;
  /** dI/dV at voltage v. */
  conductance(v: number): number;
}

/** Current into Rn37 and Cn10 for relative tp67 voltage p, and its derivative in p. */
export type PreNetwork = (c: DetectorCircuit, p: number, base: number, k: number) => { i: number; di: number };

export interface IntegratorDiodes {
  attack: DiodePair;
  release: DiodePair;
}

interface Point {
  v: number;
  d: number;
}

/**
 * Root of an increasing function on [lo, hi] (f(lo) <= 0 <= f(hi)): Newton safeguarded by the
 * bracket (rtsafe). Converged when the step is under xTol, the residual under fTol, or the
 * bracket cannot be split any further in doubles.
 */
function solveIncreasing(f: (x: number) => Point, lo0: number, hi0: number, x0: number, xTol: number, fTol: number, label: string): number {
  let lo = lo0;
  let hi = hi0;
  if (!(lo <= hi)) throw new Error(`${label}: empty bracket ${lo0}..${hi0}`);
  if (lo === hi) return lo;
  let x = x0 > lo && x0 < hi ? x0 : 0.5 * (lo + hi);
  let dxOld = hi - lo;
  let dx = dxOld;
  for (let it = 0; it < 500; it++) {
    const y = f(x);
    if (!Number.isFinite(y.v)) throw new Error(`${label}: non-finite residual at ${x} (bracket ${lo}..${hi})`);
    if (Math.abs(y.v) <= fTol) return x;
    if (y.v < 0) lo = x;
    else hi = x;
    const newton = x - y.v / y.d;
    const usable = Number.isFinite(newton) && newton > lo && newton < hi && Math.abs(2 * y.v) <= Math.abs(dxOld * y.d);
    dxOld = dx;
    const next = usable ? newton : 0.5 * (lo + hi);
    if (next === lo || next === hi || next === x) return x;
    dx = next - x;
    x = next;
    if (Math.abs(dx) < xTol) return x;
  }
  throw new Error(`${label}: did not converge (bracket ${lo}..${hi})`);
}

const vt = THERMAL_VOLTAGE;

function junctionConductance(m: DiodeModel, vj: number): number {
  return (m.is / (m.n * vt)) * Math.exp(vj / (m.n * vt)) + (m.isr / (m.nr * vt)) * Math.exp(vj / (m.nr * vt));
}

/** Junction voltage at current i, for i above −(IS + ISR). */
function junctionVoltage(m: DiodeModel, i: number): number {
  const floor = m.is + m.isr;
  if (!(i > -floor)) throw new Error(`${m.type}: current ${i} A is at or below the saturation current −${floor} A`);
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
  const f = (vj: number): Point => ({ v: diodeCurrent(m, vj) - i, d: junctionConductance(m, vj) });
  return solveIncreasing(f, lo, hi, 0.5 * (lo + hi), 1e-16, 0, `${m.type} junction voltage at ${i} A`);
}

function seriesDiodes(models: readonly DiodeModel[], name: string): DiodePair {
  const floor = Math.min(...models.map((m) => m.is + m.isr));
  const rs = models.reduce((s, m) => s + m.rs, 0);
  const voltage = (i: number): number => {
    if (!(i > -floor)) throw new Error(`${name}: current ${i} A is at or below −${floor} A`);
    return models.reduce((s, m) => s + junctionVoltage(m, i), rs * i);
  };
  const slope = (i: number): number => models.reduce((s, m) => s + 1 / junctionConductance(m, junctionVoltage(m, i)), rs);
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
  return { voltage, current, conductance: (v: number): number => 1 / slope(current(v)) };
}

/** Two diodes in series, forward from a to b, each with its RS. */
export function diodePair(a: DiodeType, b: DiodeType): DiodePair {
  return seriesDiodes([diodeModel(a), diodeModel(b)], `${a}-${b} pair`);
}

/** One diode with its RS, under the DiodePair interface. */
export function singleDiode(a: DiodeType): DiodePair {
  return seriesDiodes([diodeModel(a)], a);
}

/** Rn36 ∥ the pair, in series with Rn37 and Cn10 (trapezoidal: history base, k = h/(2·Cn10)). */
export function exponentialPreNetwork(pair: DiodePair): PreNetwork {
  return (c, p, base, k) => {
    const r = k + c.r37;
    const u = p - base;
    const gx = (x: number): number => 1 / c.r36 + pair.conductance(x);
    // F(i) = i − x/Rn36 − pair(x), x = u − r·i; increasing in i. F(0) has the sign of −u and
    // F(u/r) = u/r, so the root lies between 0 and u/r.
    const f = (i: number): Point => {
      const x = u - r * i;
      return { v: i - x / c.r36 - pair.current(x), d: 1 + gx(x) * r };
    };
    const i0 = u / r;
    const i = solveIncreasing(f, Math.min(0, i0), Math.max(0, i0), u / (c.r36 + r), 1e-13, 0, `exponential pre-integrator at p ${p} V, base ${base} V`);
    const g = gx(u - r * i);
    return { i, di: g / (1 + g * r) };
  };
}

export function integratorDiodes(): IntegratorDiodes {
  return { attack: diodePair("1N914", "SFD108"), release: singleDiode("1N914") };
}

const EPS = 1e-12;

/** Integrator step with exponential bypass diodes; Qn09 active (tp65 = tp66) or cut off. */
export function exponentialIntegratorStep(
  c: DetectorCircuit, dio: IntegratorDiodes, prev: DetectorState, tp66: number, h: number,
): { line: number; i06: number; tp65: number; qn09Active: boolean } {
  const k = h / (2 * c.c06);
  const base = prev.line + k * prev.i06;
  // Cn06's current for d = tp65 − line, and its derivative in d.
  const branch = (d: number): Point => ({
    v: d / c.r40 + dio.attack.current(d) - dio.release.current(-d),
    d: 1 / c.r40 + dio.attack.conductance(d) + dio.release.conductance(-d),
  });
  // Qn09 active: tp65 = tp66. G(line) = line − base − k·i(tp66 − line), increasing; the root
  // lies between base (G has the sign of base − tp66) and tp66 (G = tp66 − base).
  {
    const t = tp66;
    const g = (line: number): Point => {
      const b = branch(t - line);
      return { v: line - base - k * b.v, d: 1 + k * b.d };
    };
    const line = solveIncreasing(g, Math.min(base, t), Math.max(base, t), base, 1e-14, 0, `exponential integrator (Qn09 active) at tp66 ${t} V`);
    const i = branch(t - line).v;
    if ((t - c.eb) / c.rb + i >= -EPS) return { line, i06: i, tp65: t, qn09Active: true };
  }
  // Qn09 cut off: tp65 solves (eb − tp65)/rb = i(tp65 − line), between line and eb.
  const tp65For = (line: number): number => {
    const f = (t: number): Point => {
      const b = branch(t - line);
      return { v: b.v - (c.eb - t) / c.rb, d: b.d + 1 / c.rb };
    };
    return solveIncreasing(f, Math.min(line, c.eb), Math.max(line, c.eb), line, 1e-14, 0, `exponential integrator tp65 at line ${line} V`);
  };
  // G(line) = line − base − k·(eb − tp65(line))/rb, increasing; the root lies between base and eb.
  const g = (line: number): Point => {
    const t = tp65For(line);
    const gd = branch(t - line).d;
    return { v: line - base - (k * (c.eb - t)) / c.rb, d: 1 + (k * gd) / (1 + c.rb * gd) };
  };
  const line = solveIncreasing(g, Math.min(base, c.eb), Math.max(base, c.eb), base, 1e-14, 0, `exponential integrator (Qn09 cut off) at tp66 ${tp66} V`);
  const tp65 = tp65For(line);
  if (tp65 >= tp66 - EPS) return { line, i06: (c.eb - tp65) / c.rb, tp65, qn09Active: false };
  throw new Error(`exponential integrator: no consistent Qn09 region for tp66 ${tp66} V, line at ${prev.line} V`);
}

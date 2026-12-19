// A frozen snapshot of the detector's step functions at 41bb7ca, before they returned tp67 and
// tp65, kept only as the reference for test/detector-step.test.ts's bit-identity diff. Not model
// code: nothing in src/ imports it. The function bodies are verbatim copies (git show
// 41bb7ca:tools/a-type-encoder-research/src/detector-step.ts and src/detector-exp.ts); helpers
// that did not change are imported from @/.
import type { DetectorCircuit, DetectorState } from "@/detector-step";
import { THERMAL_VOLTAGE, type DiodeModel } from "@/diode";
import { pwlPreNetwork, type ExponentialRectifier } from "@/detector-exp";
import { preAtJunction, type PreNetwork } from "@/detector-exp-network";
import { solveIncreasing, type Point } from "@/junction-newton";

// From src/detector-step.ts at 41bb7ca.
const EPS = 1e-12;

/** Pre-integrator step: the new Cn10 voltage, its current and tp66, for rectifier drive s >= 0. */
export function preIntegratorStep(c: DetectorCircuit, prev: DetectorState, s: number, h: number): { v10: number; i10: number; tp66: number } {
  const k = h / (2 * c.c10);
  const base = prev.v10 + k * prev.i10;
  const r3637 = c.r36 + c.r37;
  const gp = 1 / c.r02 + 1 / c.r35;
  // Region 1: rectifier on, Dn04-Dn05 off. p = (s/r02 + E35/R35 + v/(R36+R37)) / (gp + 1/(R36+R37)).
  {
    const den = gp + 1 / r3637;
    const pa = (s / c.r02 + c.e35 / c.r35) / den;
    const pb = 1 / r3637 / den;
    // i = (p - v)/r3637 = alpha + beta v
    const alpha = pa / r3637;
    const beta = (pb - 1) / r3637;
    const v = (base + k * alpha) / (1 - k * beta);
    const i = alpha + beta * v;
    const p = pa + pb * v;
    if (s - p >= -EPS && i * c.r36 <= c.preThreshold + EPS) return { v10: v, i10: i, tp66: v + i * c.r37 };
  }
  // Region 2: rectifier on, Dn04-Dn05 on. d = p - q.
  {
    const gx = 1 / c.r36 + 1 / c.preOhm;
    const jt = c.preThreshold / c.preOhm;
    const dd = gp * (1 + c.r37 * gx) + gx;
    // d = (s/r02 + E35/R35 - gp·(v - R37·jt) + jt) / dd = da + db·v
    const da = (s / c.r02 + c.e35 / c.r35 + gp * c.r37 * jt + jt) / dd;
    const db = -gp / dd;
    const alpha = gx * da - jt;
    const beta = gx * db;
    const v = (base + k * alpha) / (1 - k * beta);
    const d = da + db * v;
    const i = alpha + beta * v;
    const q = v + c.r37 * i;
    const p = q + d;
    if (s - p >= -EPS && d >= c.preThreshold - EPS) return { v10: v, i10: i, tp66: q };
  }
  // Region 3: rectifier off: Cn10 discharges through Rn37, Rn36 and Rn35 toward E35.
  {
    const rs = c.r35 + c.r36 + c.r37;
    const alpha = c.e35 / rs;
    const beta = -1 / rs;
    const v = (base + k * alpha) / (1 - k * beta);
    const i = alpha + beta * v;
    const p = c.e35 - i * c.r35;
    if (s - p <= EPS) return { v10: v, i10: i, tp66: v + i * c.r37 };
  }
  throw new Error(`pre-integrator: no consistent region for drive ${s} V, Cn10 at ${prev.v10} V`);
}

/** Integrator step: the new control line (relative) and Cn06's current, with Qn09 following tp66. */
export function integratorStep(c: DetectorCircuit, prev: DetectorState, tp66: number, h: number): { line: number; i06: number } {
  const k = h / (2 * c.c06);
  const base = prev.line + k * prev.i06;
  const solve = (alpha: number, beta: number): { line: number; i: number } => {
    const line = (base + k * alpha) / (1 - k * beta);
    return { line, i: alpha + beta * line };
  };
  const t = tp66;
  const active = (line: number, i: number): boolean => (t - c.eb) / c.rb + i >= -EPS;
  // Active, no bypass diode.
  {
    const r = solve(t / c.r40, -1 / c.r40);
    const d = t - r.line;
    if (d <= c.attackThreshold + EPS && -d <= c.releaseThreshold + EPS && active(r.line, r.i)) return { line: r.line, i06: r.i };
  }
  // Active, Dn06-Dn07 (attack) on.
  {
    const r = solve(t / c.r40 + (t - c.attackThreshold) / c.attackOhm, -1 / c.r40 - 1 / c.attackOhm);
    if (t - r.line >= c.attackThreshold - EPS && active(r.line, r.i)) return { line: r.line, i06: r.i };
  }
  // Active, Dn08 (release) on.
  {
    const r = solve(t / c.r40 + (t + c.releaseThreshold) / c.releaseOhm, -1 / c.r40 - 1 / c.releaseOhm);
    if (r.line - t >= c.releaseThreshold - EPS && active(r.line, r.i)) return { line: r.line, i06: r.i };
  }
  // Qn09 cut off, Dn08 off: tp65 = (Eb/Rb + line/R40) / (1/Rb + 1/R40); i = (tp65 - line)/R40.
  {
    const g = 1 / c.rb + 1 / c.r40;
    const ta = c.eb / c.rb / g;
    const tb = 1 / c.r40 / g;
    const r = solve(ta / c.r40, (tb - 1) / c.r40);
    const t65 = ta + tb * r.line;
    if (t65 >= t - EPS && r.line - t65 <= c.releaseThreshold + EPS) return { line: r.line, i06: r.i };
  }
  // Qn09 cut off, Dn08 on.
  {
    const g = 1 / c.rb + 1 / c.r40 + 1 / c.releaseOhm;
    const ta = (c.eb / c.rb - c.releaseThreshold / c.releaseOhm) / g;
    const tb = (1 / c.r40 + 1 / c.releaseOhm) / g;
    // i = (t65 - line)/R40 + (t65 - line + thr)/rr
    const ga = 1 / c.r40 + 1 / c.releaseOhm;
    const alpha = ga * ta + c.releaseThreshold / c.releaseOhm;
    const beta = ga * (tb - 1);
    const r = solve(alpha, beta);
    const t65 = ta + tb * r.line;
    if (t65 >= t - EPS && r.line - t65 >= c.releaseThreshold - EPS) return { line: r.line, i06: r.i };
  }
  throw new Error(`integrator: no consistent region for tp66 ${tp66} V, line at ${prev.line} V`);
}

// From src/detector-exp.ts at 41bb7ca.
function junction(m: DiodeModel, v: number): { i: number; g: number } {
  const nvt = m.n * THERMAL_VOLTAGE;
  const e = Math.exp(v / nvt);
  return { i: m.is * (e - 1), g: (m.is / nvt) * e };
}

/**
 * Pre-integrator step with the exponential rectifier, for rectifier drive s = |a| (V). pre is
 * the pre-integrator network: the PWL Dn04-Dn05 by default.
 */
export function exponentialPreIntegratorStep(
  c: DetectorCircuit, r: ExponentialRectifier, prev: DetectorState, s: number, h: number,
  pre: PreNetwork = pwlPreNetwork,
): { v10: number; i10: number; tp66: number } {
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
  return { v10: v, i10: i, tp66: v + c.r37 * i };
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
): { v10: number; i10: number; tp66: number } {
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
  const i = preAtJunction(c, m, vj, base, k).i;
  const v = base + k * i;
  return { v10: v, i10: i, tp66: v + c.r37 * i };
}

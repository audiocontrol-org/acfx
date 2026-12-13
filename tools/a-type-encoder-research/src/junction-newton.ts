// Numerics shared by the exponential-diode detector sensitivity (detector-exp.ts,
// detector-exp-network.ts, detector-exp-integrator.ts): the junction law as an explicit function
// of junction voltage, SPICE's junction-voltage limiting, a bracketed scalar Newton (rtsafe) and
// a small dense linear solve. None of these nest a root solve inside another.
import { THERMAL_VOLTAGE, diodeCurrent, type DiodeModel } from "@/diode";

export interface Point {
  /** Residual. */
  v: number;
  /** Its derivative in the unknown. */
  d: number;
  /** Optional scale on the step for the convergence test (e.g. d(node)/d(unknown)). */
  scale?: number;
}

/**
 * Root of an increasing function on [lo, hi] (f(lo) <= 0 <= f(hi)): Newton safeguarded by the
 * bracket (rtsafe). Converged when the scaled step is under xTol, the residual under fTol, or
 * the bracket cannot be split any further in doubles. Throws on a NaN residual or after 500
 * iterations, with the bracket.
 */
export function solveIncreasing(f: (x: number) => Point, lo0: number, hi0: number, x0: number, xTol: number, fTol: number, label: string): number {
  let lo = lo0;
  let hi = hi0;
  if (!(lo <= hi)) throw new Error(`${label}: empty bracket ${lo0}..${hi0}`);
  if (lo === hi) return lo;
  let x = x0 > lo && x0 < hi ? x0 : 0.5 * (lo + hi);
  let dxOld = hi - lo;
  let dx = dxOld;
  for (let it = 0; it < 500; it++) {
    const y = f(x);
    if (Number.isNaN(y.v)) throw new Error(`${label}: NaN residual at ${x} (bracket ${lo}..${hi})`);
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
    if (Math.abs(dx) * (y.scale ?? 1) < xTol) return x;
  }
  throw new Error(`${label}: did not converge (bracket ${lo}..${hi})`);
}

/** Junction current and conductance at junction voltage vj (series resistance excluded). */
export function junctionIV(m: DiodeModel, vj: number): { i: number; g: number } {
  const vt = THERMAL_VOLTAGE;
  const g = (m.is / (m.n * vt)) * Math.exp(vj / (m.n * vt)) + (m.isr / (m.nr * vt)) * Math.exp(vj / (m.nr * vt));
  return { i: diodeCurrent(m, vj), g };
}

export interface JunctionLimit {
  nvt: number;
  vcrit: number;
}

/** SPICE's limiting constants for a junction: the steeper exponential and its critical voltage. */
export function junctionLimit(m: DiodeModel): JunctionLimit {
  const nvt = Math.min(m.n, m.isr > 0 ? m.nr : m.n) * THERMAL_VOLTAGE;
  return { nvt, vcrit: nvt * Math.log(nvt / (Math.SQRT2 * (m.is + m.isr))) };
}

/** SPICE pnjlim: limit a forward Newton update of a junction voltage to a logarithmic step. */
export function pnjlim(vnew: number, vold: number, lim: JunctionLimit): number {
  if (vnew > lim.vcrit && Math.abs(vnew - vold) > 2 * lim.nvt) {
    if (vold > 0) {
      const arg = 1 + (vnew - vold) / lim.nvt;
      return arg > 0 ? vold + lim.nvt * Math.log(arg) : lim.vcrit;
    }
    return lim.nvt * Math.log(vnew / lim.nvt);
  }
  return vnew;
}

/**
 * Solve a·x = b in place (n×n, row-major arrays of rows) by Gaussian elimination with scaled
 * partial pivoting. Throws on a singular matrix.
 */
export function solveLinear(a: number[][], b: number[], label: string): number[] {
  const n = b.length;
  const row = (r: number): number[] => {
    const v = a[r];
    if (v === undefined) throw new Error(`${label}: matrix has no row ${r}`);
    return v;
  };
  const at = (v: number[], j: number): number => {
    const x = v[j];
    if (x === undefined) throw new Error(`${label}: index ${j} out of range`);
    return x;
  };
  const scale = Array.from({ length: n }, (_, r) => Math.max(...row(r).map(Math.abs)));
  for (let col = 0; col < n; col++) {
    let piv = col;
    let best = -1;
    for (let r = col; r < n; r++) {
      const s = Math.abs(at(row(r), col)) / at(scale, r);
      if (s > best) {
        best = s;
        piv = r;
      }
    }
    if (!(best > 0)) throw new Error(`${label}: singular Jacobian at column ${col}`);
    if (piv !== col) {
      [a[col], a[piv]] = [row(piv), row(col)];
      [b[col], b[piv]] = [at(b, piv), at(b, col)];
      [scale[col], scale[piv]] = [at(scale, piv), at(scale, col)];
    }
    const pr = row(col);
    const p = at(pr, col);
    for (let r = col + 1; r < n; r++) {
      const rr = row(r);
      const f = at(rr, col) / p;
      if (f === 0) continue;
      for (let j = col; j < n; j++) rr[j] = at(rr, j) - f * at(pr, j);
      b[r] = at(b, r) - f * at(b, col);
    }
  }
  const x = new Array<number>(n).fill(0);
  for (let r = n - 1; r >= 0; r--) {
    const rr = row(r);
    let s = at(b, r);
    for (let j = r + 1; j < n; j++) s -= at(rr, j) * at(x, j);
    x[r] = s / at(rr, r);
  }
  return x;
}

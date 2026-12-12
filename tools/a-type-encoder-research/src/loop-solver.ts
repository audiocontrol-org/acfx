// The instantaneous (zero-latency) solve of the detector loop, run sample by sample.
//
// The chain H_d (bilinear, transposed direct form II) gives c[n] = b0·e[n] + z1[n], where
// z1 holds the past; the loop closes with e[n] = u[n] - T0·c[n]. Each sample's equation
// f(c) = c - b0·(u - T0·c) - z1 = 0 is solved by solveIncreasing, a bracketed Newton solve
// that needs only f to be increasing in c. For the linearised loop f is linear and the
// first Newton step is exact. This solver serves the Task 4 loop-resolution measurement on the
// linearised loop only. The block model's non-linear loop (Task 9) is solved by a different
// search: a bracketed secant (Illinois) on g(c) = c − c'(c) in src/compressor-sim.ts.
import type { DigitalFilter } from "@/digital";
import { polyAdd, polyScale } from "@/analog";

export interface SolveResult {
  value: number;
  iterations: number;
}

export const SOLVE_TOLERANCE = 1e-12;
const MAX_ITERATIONS = 200;
const MAX_BRACKET_DOUBLINGS = 200;

/**
 * Root of an increasing f, starting from `start`. Newton steps are kept inside a bracket
 * [lo, hi] with f(lo) < 0 < f(hi); a step that leaves it is replaced by bisection. Stops when
 * |f| <= tol·(1 + |c|) or the bracket is narrower than tol·(1 + |c|). Throws when f is not
 * increasing, when no bracket is found, or when the iteration limit is reached.
 */
export function solveIncreasing(
  f: (c: number) => { value: number; slope: number },
  start: number,
  tol: number,
): SolveResult {
  const f0 = f(start);
  if (f0.value === 0) return { value: start, iterations: 0 };
  let step = Math.max(1, Math.abs(start));
  let lo = start;
  let hi = start;
  let flo = f0.value;
  let fhi = f0.value;
  for (let k = 0; flo > 0 || fhi < 0; k++) {
    if (k >= MAX_BRACKET_DOUBLINGS) throw new Error("solveIncreasing: no root found (no sign change within the search)");
    if (flo > 0) {
      lo -= step;
      const v = f(lo).value;
      if (v > flo) throw new Error("solveIncreasing: f is not increasing");
      flo = v;
    }
    if (fhi < 0) {
      hi += step;
      const v = f(hi).value;
      if (v < fhi) throw new Error("solveIncreasing: f is not increasing");
      fhi = v;
    }
    step *= 2;
  }
  if (flo === 0) return { value: lo, iterations: 0 };
  if (fhi === 0) return { value: hi, iterations: 0 };
  let c = start;
  for (let it = 1; it <= MAX_ITERATIONS; it++) {
    const { value, slope } = f(c);
    const scale = tol * (1 + Math.abs(c));
    if (Math.abs(value) <= scale) return { value: c, iterations: it };
    if (value < 0) {
      lo = c;
      flo = value;
    } else {
      hi = c;
      fhi = value;
    }
    let next = slope > 0 ? c - value / slope : Number.NaN;
    if (!(next > lo && next < hi)) {
      // Newton left the bracket: take the secant of the bracket ends, else bisect.
      const secant = lo - (flo * (hi - lo)) / (fhi - flo);
      next = secant > lo && secant < hi ? secant : 0.5 * (lo + hi);
    }
    if (hi - lo <= scale) return { value: next, iterations: it };
    c = next;
  }
  throw new Error(`solveIncreasing: no convergence in ${MAX_ITERATIONS} iterations`);
}

/** A deterministic drive: a unit step plus a pseudo-random component (LCG), for loop runs. */
export function testSignal(length: number): number[] {
  let state = 12345;
  const out: number[] = [];
  for (let n = 0; n < length; n++) {
    state = (Math.imul(state, 1103515245) + 12345) >>> 0;
    out.push(1 + 0.5 * (state / 2 ** 32 - 0.5));
  }
  return out;
}

function coefficients(filter: DigitalFilter): { b: number[]; a: number[] } {
  const n = Math.max(filter.a.length, filter.b.length);
  const pad = (p: readonly number[]): number[] => Array.from({ length: n }, (_, i) => p[i] ?? 0);
  const a = pad(filter.a);
  if (a[0] !== 1) throw new Error("filter must be normalised with a[0] = 1");
  return { b: pad(filter.b), a };
}

/** Transposed direct form II, one sample: returns the output and updates z in place. */
function tdf2Step(b: readonly number[], a: readonly number[], z: number[], x: number, y: number): void {
  const n = b.length - 1;
  for (let i = 0; i < n; i++) z[i] = (b[i + 1] ?? 0) * x - (a[i + 1] ?? 0) * y + (i + 1 < n ? (z[i + 1] ?? 0) : 0);
}

export interface LoopRun {
  output: number[];
  maxIterations: number;
}

/** The detector loop solved within each sample: c[n] from u[n] with no delay in the loop. */
export function runInstantaneousLoop(chain: DigitalFilter, t0: number, u: readonly number[]): LoopRun {
  const { b, a } = coefficients(chain);
  const b0 = b[0] ?? 0;
  const z: number[] = new Array<number>(b.length - 1).fill(0);
  const output: number[] = [];
  let maxIterations = 0;
  let last = 0;
  for (const un of u) {
    const z1 = z[0] ?? 0;
    const r = solveIncreasing((c) => ({ value: c - b0 * (un - t0 * c) - z1, slope: 1 + b0 * t0 }), last, SOLVE_TOLERANCE);
    maxIterations = Math.max(maxIterations, r.iterations);
    last = r.value;
    tdf2Step(b, a, z, un - t0 * r.value, r.value);
    output.push(r.value);
  }
  return { output, maxIterations };
}

/** The same loop as one filter, bilinear(C) = H_d/(1 + T0·H_d), run directly: the reference. */
export function runExactClosedLoop(chain: DigitalFilter, t0: number, u: readonly number[]): number[] {
  const den = polyAdd(chain.a, polyScale(chain.b, t0));
  const a0 = den[0];
  if (a0 === undefined || a0 === 0) throw new Error("closed loop has a degenerate denominator");
  const { b, a } = coefficients({ b: chain.b.map((x) => x / a0), a: den.map((x) => x / a0) });
  const z: number[] = new Array<number>(b.length - 1).fill(0);
  return u.map((x) => {
    const y = (b[0] ?? 0) * x + (z[0] ?? 0);
    tdf2Step(b, a, z, x, y);
    return y;
  });
}

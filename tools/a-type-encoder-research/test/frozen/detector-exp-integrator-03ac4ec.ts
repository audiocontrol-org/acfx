// A frozen snapshot of the exponential integrator's Newton solve at 03ac4ec, before the detector
// elements, kept only as the reference for test/detector-step.test.ts's and
// test/compressor-sim.test.ts's bit-identity diffs, called by the frozen exponentialIntegratorStep
// in test/frozen/detector-steps-03ac4ec.ts. Not model code: nothing in src/ imports it.
// Everything below the imports is a verbatim copy (git show 03ac4ec:tools/a-type-encoder-research/
// src/detector-exp-integrator.ts, from IntegratorJunctions on).
// It is a file of its own, not part of detector-steps-03ac4ec.ts, because its module-level
// `const EPS` would collide with detector-step.ts's there, and either copy would then have to be
// edited. The helpers that did not change are imported from @/.
import type { DetectorCircuit, DetectorState } from "@/detector-step";
import type { DiodeModel } from "@/diode";
import { junctionIV, junctionLimit, pnjlim, solveLinear, type JunctionLimit } from "@/junction-newton";

export interface IntegratorJunctions {
  attack: readonly [DiodeModel, DiodeModel];
  release: DiodeModel;
}

interface Solution {
  line: number;
  tp65: number;
  i: number;
}

const EPS = 1e-12;
const STEP_TOL = 1e-14;
const MAX_ITERATIONS = 100;

interface Limits {
  a1: JunctionLimit;
  a2: JunctionLimit;
  r: JunctionLimit;
}

function solveRegion(c: DetectorCircuit, j: IntegratorJunctions, lim: Limits, base: number, k: number, tp66: number, active: boolean): Solution {
  const [m1, m2] = j.attack;
  const rsA = m1.rs + m2.rs;
  const rsR = j.release.rs;
  const target = active ? tp66 : c.eb;
  const lineLo = Math.min(base, target);
  const lineHi = Math.max(base, target);
  let L = base;
  let T = active ? tp66 : Math.max(tp66, Math.min(L, c.eb));
  // Initial junctions from the branch voltage: reverse bias on the first diode of a string,
  // forward bias split below the knees; Newton with limiting does the rest.
  const d0 = T - L;
  let a1 = d0 <= 0 ? d0 : Math.min(0.65 * d0, 0.55);
  let a2 = d0 <= 0 ? 0 : Math.min(0.35 * d0, 0.25);
  let r = -d0 <= 0 ? -d0 : Math.min(-d0, 0.55);
  for (let it = 0; it < MAX_ITERATIONS; it++) {
    const j1 = junctionIV(m1, a1);
    const j2 = junctionIV(m2, a2);
    const jr = junctionIV(j.release, r);
    const iC = (T - L) / c.r40 + j1.i - jr.i;
    const g40 = 1 / c.r40;
    const f = [
      L - base - k * iC,
      active ? T - tp66 : T - c.eb + c.rb * iC,
      j1.i - j2.i,
      a1 + a2 + rsA * j1.i - (T - L),
      r + rsR * jr.i - (L - T),
    ];
    const jac = [
      [1 + k * g40, -k * g40, -k * j1.g, 0, k * jr.g],
      active ? [0, 1, 0, 0, 0] : [-c.rb * g40, 1 + c.rb * g40, c.rb * j1.g, 0, -c.rb * jr.g],
      [0, 0, j1.g, -j2.g, 0],
      [1, -1, 1 + rsA * j1.g, 1, 0],
      [-1, 1, 0, 0, 1 + rsR * jr.g],
    ];
    const step = solveLinear(jac, f.map((v) => -v), "exponential integrator Newton");
    const [dL = NaN, dT = NaN, d1 = NaN, d2 = NaN, dr = NaN] = step;
    const nextL = Math.min(Math.max(L + dL, lineLo), lineHi);
    const n1 = pnjlim(a1 + d1, a1, lim.a1);
    const n2 = pnjlim(a2 + d2, a2, lim.a2);
    const nr = pnjlim(r + dr, r, lim.r);
    const limited = n1 !== a1 + d1 || n2 !== a2 + d2 || nr !== r + dr || nextL !== L + dL;
    const done = !limited && Math.max(Math.abs(dL), Math.abs(dT), Math.abs(d1), Math.abs(d2), Math.abs(dr)) < STEP_TOL;
    L = nextL;
    T = T + dT;
    a1 = n1;
    a2 = n2;
    r = nr;
    if (![L, T, a1, a2, r].every(Number.isFinite)) break;
    if (done) {
      const i = (T - L) / c.r40 + junctionIV(m1, a1).i - junctionIV(j.release, r).i;
      return { line: L, tp65: T, i };
    }
  }
  const region = active ? "Qn09 active" : "Qn09 cut off";
  throw new Error(`exponential integrator (${region}): Newton did not converge for tp66 ${tp66} V, base ${base} V (line ${L}, tp65 ${T}, junctions ${a1}, ${a2}, ${r})`);
}

/** The integrator step: Qn09 active first, then cut off; throws if neither is consistent. */
export function exponentialIntegratorStepJunctions(
  c: DetectorCircuit, j: IntegratorJunctions, prev: DetectorState, tp66: number, h: number,
): { line: number; i06: number; tp65: number; qn09Active: boolean } {
  const k = h / (2 * c.c06);
  const base = prev.line + k * prev.i06;
  const lim: Limits = { a1: junctionLimit(j.attack[0]), a2: junctionLimit(j.attack[1]), r: junctionLimit(j.release) };
  const act = solveRegion(c, j, lim, base, k, tp66, true);
  if ((tp66 - c.eb) / c.rb + act.i >= -EPS) return { line: act.line, i06: act.i, tp65: tp66, qn09Active: true };
  // In cut off the returned i06 is the integrator branch current; it equals (eb − tp65)/rb to
  // the Newton tolerance.
  const cut = solveRegion(c, j, lim, base, k, tp66, false);
  if (cut.tp65 >= tp66 - EPS) return { line: cut.line, i06: cut.i, tp65: cut.tp65, qn09Active: false };
  throw new Error(`exponential integrator: no consistent Qn09 region for tp66 ${tp66} V, line at ${prev.line} V`);
}

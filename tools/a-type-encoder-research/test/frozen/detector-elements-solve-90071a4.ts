// A frozen snapshot of the detector elements' solve at 90071a4, before the Task 4 review's
// performance pass, kept only as the reference for test/detector-elements-frozen.test.ts's
// side-by-side diffs. Not model code: nothing in src/ imports it. Everything below the imports is
// a verbatim copy (git show 90071a4:tools/a-type-encoder-research/src/detector-elements-solve.ts,
// from ELEMENTS_MAX_ITERATIONS on); the frozen test checks that. The system it solves is the
// frozen copy beside it.
import type { ElementsCircuit } from "@/detector-elements-circuit";
import {
  capacitorResidualsV, kclResidualsA, layoutFor, pwlMargins, residuals, type Drive, type JunctionName, type Layout, type Mode, type Region,
} from "./detector-elements-system-90071a4";
import type { DiodeModel } from "@/diode";
import { junctionLimit, pnjlim, solveLinear, type JunctionLimit } from "@/junction-newton";
import { qn09Limit } from "@/qn09";

export const ELEMENTS_MAX_ITERATIONS = 200;
const STEP_TOL_V = 1e-14;
const MARGIN_V = 1e-12;
const KCL_LIMIT_A = 1e-12;
const CAPACITOR_LIMIT_V = 1e-12;

export interface Solution {
  x: Float64Array;
  region: Region;
  /** Newton iterations of the accepted region. */
  iterations: number;
}

export type RegionOutcome =
  | { kind: "converged"; x: Float64Array; iterations: number }
  /** x is the last iterate. */
  | { kind: "not-converged"; x: Float64Array; iterations: number };

interface Prepared {
  layout: Layout;
  limits: readonly { index: number; lim: JunctionLimit }[];
}

const prepared = new WeakMap<ElementsCircuit, Prepared>();

function firstModel(models: readonly DiodeModel[], name: string): DiodeModel {
  const m = models[0];
  if (m === undefined) throw new Error(`detector elements: ${name} has no junction`);
  return m;
}

/** The layout and each junction unknown's limiting constants, once per circuit. */
function prepare(c: ElementsCircuit): Prepared {
  const known = prepared.get(c);
  if (known !== undefined) return known;
  const layout = layoutFor(c);
  const modelOf = (name: JunctionName): JunctionLimit => {
    if (name === "vbe") return qn09Limit(c.qn09);
    if (name === "d1" || name === "d2") {
      if (c.rectifierDiode.kind !== "junction") throw new Error(`detector elements: rectifier junction without a junction law`);
      return junctionLimit(c.rectifierDiode.model);
    }
    const law = name === "vj" ? c.pre : name === "r" ? c.release : c.attack;
    if (law.kind !== "junctions") throw new Error(`detector elements: junction ${name} without a junction law`);
    const m = name === "a2" ? law.models[1] : firstModel(law.models, name);
    if (m === undefined) throw new Error(`detector elements: junction ${name} has no model`);
    return junctionLimit(m);
  };
  const limits: { index: number; lim: JunctionLimit }[] = [];
  for (const [name, index] of Object.entries(layout.junction)) {
    if (index === null) continue;
    if (!isJunctionName(name)) throw new Error(`detector elements: unknown junction ${name}`);
    limits.push({ index, lim: modelOf(name) });
  }
  const p = { layout, limits };
  prepared.set(c, p);
  return p;
}

function isJunctionName(s: string): s is JunctionName {
  return s === "d1" || s === "d2" || s === "vj" || s === "vbe" || s === "a1" || s === "a2" || s === "r";
}

function newton(c: ElementsCircuit, p: Prepared, mode: Mode, drive: Drive, region: Region, x0: Float64Array, maxIterations: number): RegionOutcome {
  const x = Float64Array.from(x0);
  const n = x.length;
  const proposed = new Float64Array(n);
  for (let it = 0; it < maxIterations; it++) {
    const { f, jac } = residuals(c, p.layout, mode, drive, region, x);
    const step = solveLinear(jac, f.map((v) => -v), `detector elements Newton (band ${c.band}, law ${c.law}, region ${region})`);
    let maxStep = 0;
    for (let i = 0; i < n; i++) {
      const d = step[i] ?? NaN;
      maxStep = Math.max(maxStep, Math.abs(d));
      proposed[i] = (x[i] ?? NaN) + d;
    }
    let limited = false;
    for (const { index, lim } of p.limits) {
      const want = proposed[index] ?? NaN;
      const got = pnjlim(want, x[index] ?? NaN, lim);
      if (got !== want) {
        limited = true;
        proposed[index] = got;
      }
    }
    x.set(proposed);
    if (!x.every(Number.isFinite)) return { kind: "not-converged", x, iterations: it + 1 };
    if (!limited && maxStep < STEP_TOL_V) return { kind: "converged", x, iterations: it + 1 };
  }
  return { kind: "not-converged", x, iterations: maxIterations };
}

/** Newton in one region from x0, at most maxIterations iterations. */
export function solveRegion(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, region: Region, x0: Float64Array, maxIterations: number): RegionOutcome {
  const p = prepare(c);
  if (layout.size !== p.layout.size) throw new Error(`detector elements: the layout given does not match the circuit's`);
  return newton(c, p, mode, drive, region, x0, maxIterations);
}

/** Every PWL branch on its region's side of its threshold, within 1e-12 V. */
export function regionConsistent(c: ElementsCircuit, layout: Layout, drive: Drive, region: Region, x: Float64Array): boolean {
  const margins = pwlMargins(c, layout, drive, x);
  return margins.every((m, b) => ((region & (1 << b)) !== 0 ? m >= -MARGIN_V : m <= MARGIN_V));
}

/** The start region, its single-bit flips in ascending bit order, then every other region ascending. */
export function searchOrder(start: Region, bits: number): Region[] {
  const order = [start];
  for (let b = 0; b < bits; b++) order.push(start ^ (1 << b));
  for (let r = 0; r < 2 ** bits; r++) if (!order.includes(r)) order.push(r);
  return order;
}

function describe(c: ElementsCircuit, drive: Drive, start: { x: Float64Array; region: Region }, label: string): string {
  const t = c.topology;
  const d = drive.node === "splitter" ? `splitter a = ${drive.a} V` : `tp66 at ${drive.volts} V`;
  return `${label}: detector elements, band ${c.band}, law ${c.law}, topology ${t.rectifier}/${t.downstream}/${t.drive}, drive ${d}, start region ${start.region}, start x [${Array.from(start.x).join(", ")}]`;
}

function maxAbs(r: Partial<Record<string, number>>): number {
  return Math.max(0, ...Object.values(r).map((v) => Math.abs(v ?? NaN)));
}

/** The step (or rest) solve: the region search above, from the committed start only. */
export function solveElements(
  c: ElementsCircuit, mode: Mode, drive: Drive, start: { x: Float64Array; region: Region }, label: string, maxIterations: number,
): Solution {
  const p = prepare(c);
  const { layout } = p;
  if (!(Number.isInteger(maxIterations) && maxIterations > 0)) throw new Error(`${describe(c, drive, start, label)}: iteration cap ${maxIterations} is not a positive integer`);
  if (start.x.length !== layout.size) throw new Error(`${describe(c, drive, start, label)}: start has ${start.x.length} unknowns, the layout ${layout.size}`);
  if (!(Number.isInteger(start.region) && start.region >= 0 && start.region < 2 ** layout.bits)) {
    throw new Error(`${describe(c, drive, start, label)}: start region out of range (${layout.bits} PWL bits)`);
  }
  const outcomes: string[] = [];
  for (const region of searchOrder(start.region, layout.bits)) {
    const out = newton(c, p, mode, drive, region, start.x, maxIterations);
    const its = `${out.iterations} iteration${out.iterations === 1 ? "" : "s"}`;
    if (out.kind === "not-converged") {
      outcomes.push(`region ${region}: not converged after ${its}, last iterate [${Array.from(out.x).join(", ")}]`);
      continue;
    }
    if (!regionConsistent(c, layout, drive, region, out.x)) {
      outcomes.push(`region ${region}: inconsistent (converged in ${its}; branch margins [${pwlMargins(c, layout, drive, out.x).join(", ")}] V)`);
      continue;
    }
    const kcl = kclResidualsA(c, layout, mode, drive, out.x);
    const cap = capacitorResidualsV(c, layout, mode, drive, out.x);
    if (!(maxAbs(kcl) < KCL_LIMIT_A) || !(maxAbs(cap) < CAPACITOR_LIMIT_V)) {
      throw new Error(`${describe(c, drive, start, label)}: region ${region}'s residuals exceed their limits (KCL ${JSON.stringify(kcl)} A, capacitors ${JSON.stringify(cap)} V)`);
    }
    return { x: out.x, region, iterations: out.iterations };
  }
  throw new Error(`${describe(c, drive, start, label)}: no consistent region:\n  ${outcomes.join("\n  ")}`);
}

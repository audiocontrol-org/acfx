// Sensitivity only: not scored, not adopted, not used to tune. The joint solve of the detector
// elements system (detector-elements-system.ts), per the elements plan's decision 7.
//
// One Newton system per sample over every node voltage and every exponential junction voltage
// (dense, solved in place by solveDenseInPlace: solveLinear's scaled partial pivoting, the same
// operations in the same order), with each junction's step limited as ngspice's DEVpnjlim does
// (limitJunction: pnjlim forward, and the reverse limit; junctionLimit per diode model, qn09Limit
// for Qn09's vbe). A region converges when no step is
// limited and every |Δx| < 1e-14 V, within the iteration cap the caller passes (the module's call
// sites pass ELEMENTS_MAX_ITERATIONS). A singular or non-finite Jacobian (a failing pivot) and a
// non-finite iterate each end the region with their own outcome.
//
// The PWL branches are handled by region search: the start's region first, then its single-bit
// flips in ascending bit order, then every other region in ascending order. Every region's Newton
// starts from the same start x (the committed state), never from an earlier trial or region. A
// region whose Newton does not converge, or whose solution is not consistent (an "on" branch at
// or above its threshold less 1e-12 V, an "off" branch at or below it plus 1e-12 V), is recorded
// and the search goes on. The first consistent region is accepted; its KCL residuals (every
// branch on its own law at its node voltages) must be under 1e-12 A and its capacitors'
// trapezoidal residuals under 1e-12 V, each plus the rounding floor of its own sum (16·ε times
// the sum of the magnitudes it adds; solutionResidualsInto states them), from one evaluation.
// Otherwise, or
// when no region is consistent, the solve throws, naming the label, band, law, topology, drive and
// start, and listing each region's outcome. No root solve is nested.
// solveElementsUnchecked is the region search alone, for trials that may be rejected; its caller
// runs checkSolution (the same check) on the solution it accepts, before committing it.
//
// Every buffer is preallocated once per circuit; after a circuit's first call, solveElements
// allocates only its returned solution (the Solution and its x) unless it throws. solveRegion and
// regionConsistent, for tests, allocate their results. The region outcomes are recorded as codes, and their text (with each failed region's
// last iterate, recomputed: Newton from the same start is deterministic) is built only to throw.
//
// Omitted: as detector-elements-circuit.ts states.
import type { ElementsCircuit } from "@/detector-elements-circuit";
import {
  CAPACITORS, ELEMENTS_NODES, evaluateInto, layoutFor, pwlMarginsInto, solutionResiduals, solutionResidualsInto, workspaceFor,
  type Drive, type JunctionName, type Layout, type Mode, type Region, type Workspace,
} from "@/detector-elements-system";
import type { DiodeModel } from "@/diode";
import { junctionLimit, pnjlim, type JunctionLimit } from "@/junction-newton";
import { qn09Limit } from "@/qn09";

export const ELEMENTS_MAX_ITERATIONS = 200;
const STEP_TOL_V = 1e-14;
const MARGIN_V = 1e-12;

export interface Solution {
  x: Float64Array;
  region: Region;
  /** Newton iterations of the accepted region. */
  iterations: number;
}

/**
 * One region's Newton: converged; not converged within the cap; a singular or non-finite
 * Jacobian (its pivot failing at column `column`); or a non-finite iterate. x is the last
 * iterate; iterations counts the iterations, the failing one included.
 */
export type RegionOutcome =
  | { kind: "converged"; x: Float64Array; iterations: number }
  | { kind: "not-converged"; x: Float64Array; iterations: number }
  | { kind: "singular"; column: number; x: Float64Array; iterations: number }
  | { kind: "non-finite"; x: Float64Array; iterations: number };

const CONVERGED = 0;
const NOT_CONVERGED = 1;
const SINGULAR = 2;
const NON_FINITE = 3;
const INCONSISTENT = 4;

/** Scratch for solveDenseInPlace: a (n × n, row-major) and b are overwritten; the solution is x. */
export interface DenseScratch {
  readonly n: number;
  readonly a: Float64Array;
  readonly b: Float64Array;
  readonly x: Float64Array;
  readonly scale: Float64Array;
  readonly perm: Int32Array;
}

export function denseScratch(n: number): DenseScratch {
  return { n, a: new Float64Array(n * n), b: new Float64Array(n), x: new Float64Array(n), scale: new Float64Array(n), perm: new Int32Array(n) };
}

function get(a: Float64Array, i: number): number {
  const v = a[i];
  if (v === undefined) throw new Error(`detector elements: index ${i} out of range`);
  return v;
}

function geti(a: Int32Array | Uint8Array, i: number): number {
  const v = a[i];
  if (v === undefined) throw new Error(`detector elements: index ${i} out of range`);
  return v;
}

/**
 * Solve a·x = b by Gaussian elimination with scaled partial pivoting, exactly as solveLinear
 * (junction-newton.ts) does, with the row swaps kept as a permutation. Returns −1 when solved, or,
 * in place of solveLinear's throw, the column whose pivot is zero or not finite.
 */
export function solveDenseInPlace(s: DenseScratch): number {
  const { n, a, b, x, scale, perm } = s;
  for (let r = 0; r < n; r++) {
    perm[r] = r;
    let m = -Infinity;
    for (let j = 0; j < n; j++) m = Math.max(m, Math.abs(get(a, r * n + j)));
    scale[r] = m;
  }
  for (let col = 0; col < n; col++) {
    let piv = col;
    let best = -1;
    for (let r = col; r < n; r++) {
      const v = Math.abs(get(a, geti(perm, r) * n + col)) / get(scale, r);
      if (v > best) {
        best = v;
        piv = r;
      }
    }
    if (!(best > 0)) return col;
    if (piv !== col) {
      const pr = geti(perm, col);
      perm[col] = geti(perm, piv);
      perm[piv] = pr;
      const pb = get(b, col);
      b[col] = get(b, piv);
      b[piv] = pb;
      const ps = get(scale, col);
      scale[col] = get(scale, piv);
      scale[piv] = ps;
    }
    const pRow = geti(perm, col) * n;
    const p = get(a, pRow + col);
    for (let r = col + 1; r < n; r++) {
      const rRow = geti(perm, r) * n;
      const f = get(a, rRow + col) / p;
      if (f === 0) continue;
      for (let j = col; j < n; j++) a[rRow + j] = get(a, rRow + j) - f * get(a, pRow + j);
      b[r] = get(b, r) - f * get(b, col);
    }
  }
  x.fill(0);
  for (let r = n - 1; r >= 0; r--) {
    const rRow = geti(perm, r) * n;
    let sum = get(b, r);
    for (let j = r + 1; j < n; j++) sum -= get(a, rRow + j) * get(x, j);
    x[r] = sum / get(a, rRow + r);
  }
  return -1;
}

/**
 * A junction's Newton step, limited as ngspice's DEVpnjlim: a large forward step above vcrit is
 * pnjlim's logarithmic step; otherwise a step to a negative voltage stops at −vold − 1 from a
 * forward vold, or at 2·vold − 1 from a reverse one.
 */
export function limitJunction(vnew: number, vold: number, lim: JunctionLimit): number {
  if (vnew > lim.vcrit && Math.abs(vnew - vold) > 2 * lim.nvt) return pnjlim(vnew, vold, lim);
  if (vnew < 0) {
    const floor = vold > 0 ? -vold - 1 : 2 * vold - 1;
    if (vnew < floor) return floor;
  }
  return vnew;
}

interface Prepared {
  layout: Layout;
  ws: Workspace;
  dense: DenseScratch;
  limitIndex: Int32Array;
  limits: readonly JunctionLimit[];
  x: Float64Array;
  proposed: Float64Array;
  /** Row s·R holds the search order from start region s (R regions). */
  order: Int32Array;
  /** Per search position: whether tried, its outcome code, iterations and singular column. */
  tried: Uint8Array;
  outcome: Uint8Array;
  outcomeIterations: Int32Array;
  outcomeColumn: Int32Array;
  /** The last Newton's iteration count, failing pivot column, and reverse-limited junction steps. */
  iterations: number;
  column: number;
  reverseSteps: number;
  /** Reverse-limited junction steps in Newtons whose region solveElements accepted, and in the rest. */
  reverseAccepted: number;
  reverseRejected: number;
  /** Whether every KCL and capacitor residual present is under its limit (false on NaN). */
  kclWithin: boolean;
  capWithin: boolean;
}

const prepared = new WeakMap<ElementsCircuit, Prepared>();

function isJunctionName(s: string): s is JunctionName {
  return s === "d1" || s === "d2" || s === "vj" || s === "vbe" || s === "a1" || s === "a2" || s === "r";
}

function limitFor(c: ElementsCircuit, name: JunctionName): JunctionLimit {
  if (name === "vbe") return qn09Limit(c.qn09);
  if (name === "d1" || name === "d2") {
    if (c.rectifierDiode.kind !== "junction") throw new Error(`detector elements: rectifier junction without a junction law`);
    return junctionLimit(c.rectifierDiode.model);
  }
  const law = name === "vj" ? c.pre : name === "r" ? c.release : c.attack;
  if (law.kind !== "junctions") throw new Error(`detector elements: junction ${name} without a junction law`);
  const m: DiodeModel | undefined = name === "a2" ? law.models[1] : law.models[0];
  if (m === undefined) throw new Error(`detector elements: junction ${name} has no model`);
  return junctionLimit(m);
}

/** The layout, workspaces, junction limits and search orders, once per circuit. */
function prepare(c: ElementsCircuit): Prepared {
  const known = prepared.get(c);
  if (known !== undefined) return known;
  const layout = layoutFor(c);
  const index: number[] = [];
  const limits: JunctionLimit[] = [];
  for (const [name, i] of Object.entries(layout.junction)) {
    if (i === null) continue;
    if (!isJunctionName(name)) throw new Error(`detector elements: unknown junction ${name}`);
    index.push(i);
    limits.push(limitFor(c, name));
  }
  const regions = 2 ** layout.bits;
  const order = new Int32Array(regions * regions);
  for (let s = 0; s < regions; s++) order.set(searchOrder(s, layout.bits), s * regions);
  const n = layout.size;
  const p: Prepared = {
    layout, ws: workspaceFor(layout), dense: denseScratch(n), limitIndex: Int32Array.from(index), limits,
    x: new Float64Array(n), proposed: new Float64Array(n), order,
    tried: new Uint8Array(regions), outcome: new Uint8Array(regions), outcomeIterations: new Int32Array(regions),
    outcomeColumn: new Int32Array(regions), iterations: 0, column: -1, reverseSteps: 0, reverseAccepted: 0, reverseRejected: 0, kclWithin: false, capWithin: false,
  };
  prepared.set(c, p);
  return p;
}

/** Every entry finite (x.every(Number.isFinite), without the callback). */
function allFinite(x: Float64Array): boolean {
  for (let i = 0; i < x.length; i++) if (!Number.isFinite(get(x, i))) return false;
  return true;
}

/**
 * Newton in one region from x0 into p.x; returns its outcome code. p.iterations counts the
 * iterations, p.column is a singular pivot's column, p.reverseSteps the reverse-limited steps.
 */
function newton(c: ElementsCircuit, p: Prepared, mode: Mode, drive: Drive, region: Region, x0: Float64Array, maxIterations: number): number {
  const { ws, dense, x, proposed, limitIndex, limits } = p;
  const n = x.length;
  x.set(x0);
  p.column = -1;
  p.reverseSteps = 0;
  for (let it = 0; it < maxIterations; it++) {
    p.iterations = it + 1;
    evaluateInto(ws, c, p.layout, mode, drive, region, x);
    dense.a.set(ws.jac);
    for (let i = 0; i < n; i++) dense.b[i] = -get(ws.f, i);
    const column = solveDenseInPlace(dense);
    if (column >= 0) {
      p.column = column;
      return SINGULAR;
    }
    let maxStep = 0;
    for (let i = 0; i < n; i++) {
      const d = get(dense.x, i);
      maxStep = Math.max(maxStep, Math.abs(d));
      proposed[i] = get(x, i) + d;
    }
    let limited = false;
    for (let k = 0; k < limitIndex.length; k++) {
      const index = geti(limitIndex, k);
      const lim = limits[k];
      if (lim === undefined) throw new Error(`detector elements: no limit ${k}`);
      const want = get(proposed, index);
      const old = get(x, index);
      const got = limitJunction(want, old, lim);
      if (got !== want) {
        limited = true;
        proposed[index] = got;
        if (!(want > lim.vcrit && Math.abs(want - old) > 2 * lim.nvt)) p.reverseSteps++;
      }
    }
    x.set(proposed);
    if (!allFinite(x)) return NON_FINITE;
    if (!limited && maxStep < STEP_TOL_V) return CONVERGED;
  }
  p.iterations = maxIterations;
  return NOT_CONVERGED;
}

/**
 * Reverse-limited junction steps (limitJunction's DEVpnjlim reverse limit) counted by
 * solveElements for this circuit: in Newtons whose region it accepted, and in every other Newton
 * it ran. A diagnostic only; it changes nothing.
 */
export function reverseLimitCounts(c: ElementsCircuit): { accepted: number; rejected: number } {
  const p = prepare(c);
  return { accepted: p.reverseAccepted, rejected: p.reverseRejected };
}

/** Newton in one region from x0, at most maxIterations iterations. */
export function solveRegion(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, region: Region, x0: Float64Array, maxIterations: number): RegionOutcome {
  const p = prepare(c);
  if (layout.size !== p.layout.size) throw new Error(`detector elements: the layout given does not match the circuit's`);
  const code = newton(c, p, mode, drive, region, x0, maxIterations);
  const x = Float64Array.from(p.x);
  const iterations = p.iterations;
  if (code === CONVERGED) return { kind: "converged", x, iterations };
  if (code === SINGULAR) return { kind: "singular", column: p.column, x, iterations };
  if (code === NON_FINITE) return { kind: "non-finite", x, iterations };
  return { kind: "not-converged", x, iterations };
}

function consistentIn(margins: Float64Array, region: Region): boolean {
  for (let b = 0; b < margins.length; b++) {
    const m = get(margins, b);
    if ((region & (1 << b)) !== 0 ? !(m >= -MARGIN_V) : !(m <= MARGIN_V)) return false;
  }
  return true;
}

/** Every PWL branch on its region's side of its threshold, within 1e-12 V. */
export function regionConsistent(c: ElementsCircuit, layout: Layout, drive: Drive, region: Region, x: Float64Array): boolean {
  const margins = new Float64Array(layout.bits);
  pwlMarginsInto(margins, c, layout, drive, x);
  return consistentIn(margins, region);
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

/** Whether each residual present is under its own limit, into p.kclWithin and p.capWithin (false if any is NaN). */
function residualsWithin(p: Prepared, mode: Mode): void {
  const { node } = p.layout;
  let kcl = true;
  for (let k = 0; k < ELEMENTS_NODES.length; k++) {
    const name = ELEMENTS_NODES[k];
    if (name !== undefined && node[name] !== null && !(Math.abs(get(p.ws.kcl, k)) < get(p.ws.kclLimit, k))) kcl = false;
  }
  let cap = true;
  if (mode.kind === "step") {
    for (let k = 0; k < CAPACITORS.length; k++) {
      const name = CAPACITORS[k];
      const present = name === "c10" ? node.tp66 !== null : name === "c06" ? node.line !== null : node.anode1 !== null;
      if (present && !(Math.abs(get(p.ws.cap, k)) < get(p.ws.capLimit, k))) cap = false;
    }
  }
  p.kclWithin = kcl;
  p.capWithin = cap;
}

/** The text of each region outcome recorded, recomputing each failed region's last iterate. */
function outcomeText(c: ElementsCircuit, p: Prepared, mode: Mode, drive: Drive, start: { x: Float64Array; region: Region }, maxIterations: number): string[] {
  const regions = 2 ** p.layout.bits;
  const lines: string[] = [];
  for (let k = 0; k < regions; k++) {
    if (geti(p.tried, k) === 0) continue;
    const kind = geti(p.outcome, k);
    const region = geti(p.order, start.region * regions + k);
    newton(c, p, mode, drive, region, start.x, maxIterations);
    const n = geti(p.outcomeIterations, k);
    const its = `${n} iteration${n === 1 ? "" : "s"}`;
    const last = `last iterate [${Array.from(p.x).join(", ")}]`;
    if (kind === NOT_CONVERGED) lines.push(`region ${region}: not converged after ${its}, ${last}`);
    else if (kind === SINGULAR) lines.push(`region ${region}: singular Jacobian at column ${geti(p.outcomeColumn, k)} in iteration ${n}, ${last}`);
    else if (kind === NON_FINITE) lines.push(`region ${region}: non-finite iterate in iteration ${n}, ${last}`);
    else {
      pwlMarginsInto(p.ws.margins, c, p.layout, drive, p.x);
      lines.push(`region ${region}: inconsistent (converged in ${its}; branch margins [${Array.from(p.ws.margins).join(", ")}] V)`);
    }
  }
  return lines;
}

/** The step (or rest) solve: the region search above, from the committed start only. */
export function solveElements(
  c: ElementsCircuit, mode: Mode, drive: Drive, start: { x: Float64Array; region: Region }, label: string, maxIterations: number,
): Solution {
  const s = searchRegions(c, mode, drive, start, label, maxIterations);
  checkSolution(c, mode, drive, start, label, s);
  return s;
}

/**
 * The region search of solveElements without its on-return residual check, for a trial that may
 * be rejected (the elements detector): the caller runs checkSolution on the solution it accepts,
 * before committing it. The solution is solveElements' own, bit for bit, whenever solveElements
 * would not throw.
 */
export function solveElementsUnchecked(
  c: ElementsCircuit, mode: Mode, drive: Drive, start: { x: Float64Array; region: Region }, label: string, maxIterations: number,
): Solution {
  return searchRegions(c, mode, drive, start, label, maxIterations);
}

/** solveElements' on-return check of a solution: every residual under its limit, or a throw naming them. */
export function checkSolution(c: ElementsCircuit, mode: Mode, drive: Drive, start: { x: Float64Array; region: Region }, label: string, s: Solution): void {
  const p = prepare(c);
  const { layout, ws } = p;
  solutionResidualsInto(ws, c, layout, mode, drive, s.x);
  residualsWithin(p, mode);
  if (!p.kclWithin || !p.capWithin) {
    const kclLimits = Array.from(ws.kclLimit).join(", ");
    const capLimits = Array.from(ws.capLimit).join(", ");
    const r = solutionResiduals(c, layout, mode, drive, s.x);
    throw new Error(`${describe(c, drive, start, label)}: region ${s.region}'s residuals exceed their limits (KCL ${JSON.stringify(r.kclA)} A against [${kclLimits}] A, capacitors ${JSON.stringify(r.capacitorsV)} V against [${capLimits}] V)`);
  }
}

/** The region search: the first consistent region's solution, or a throw listing every region's outcome. */
function searchRegions(c: ElementsCircuit, mode: Mode, drive: Drive, start: { x: Float64Array; region: Region }, label: string, maxIterations: number): Solution {
  const p = prepare(c);
  const { layout, ws } = p;
  if (!(Number.isInteger(maxIterations) && maxIterations > 0)) throw new Error(`${describe(c, drive, start, label)}: iteration cap ${maxIterations} is not a positive integer`);
  if (start.x.length !== layout.size) throw new Error(`${describe(c, drive, start, label)}: start has ${start.x.length} unknowns, the layout ${layout.size}`);
  const regions = 2 ** layout.bits;
  if (!(Number.isInteger(start.region) && start.region >= 0 && start.region < regions)) {
    throw new Error(`${describe(c, drive, start, label)}: start region out of range (${layout.bits} PWL bits)`);
  }
  p.tried.fill(0);
  for (let k = 0; k < regions; k++) {
    const region = geti(p.order, start.region * regions + k);
    const code = newton(c, p, mode, drive, region, start.x, maxIterations);
    p.tried[k] = 1;
    p.outcome[k] = code;
    p.outcomeIterations[k] = p.iterations;
    p.outcomeColumn[k] = p.column;
    if (code !== CONVERGED) {
      p.reverseRejected += p.reverseSteps;
      continue;
    }
    pwlMarginsInto(ws.margins, c, layout, drive, p.x);
    if (!consistentIn(ws.margins, region)) {
      p.outcome[k] = INCONSISTENT;
      p.reverseRejected += p.reverseSteps;
      continue;
    }
    p.reverseAccepted += p.reverseSteps;
    return { x: Float64Array.from(p.x), region, iterations: p.iterations };
  }
  throw new Error(`${describe(c, drive, start, label)}: no consistent region:\n  ${outcomeText(c, p, mode, drive, start, maxIterations).join("\n  ")}`);
}

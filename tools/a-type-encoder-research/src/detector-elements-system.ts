// Sensitivity only: not scored, not adopted, not used to tune. The detector elements circuit
// (detector-elements-circuit.ts) as one system of equations per sample, for the joint Newton
// solve of detector-elements-solve.ts (the elements plan's decision 7).
//
// Unknowns, in absolute volts: the node voltages present for the topology (anode 1 and anode 2
// under the bias path; tp67 and tp66 under the splitter drive; tp65 and the line under the
// elements downstream), then the exponential junction voltages (the rectifier's d1 and d2 under
// an exponential rectifier law; the Dn04-Dn05 pair's common junction vj and the attack a1, a2 and
// release r junctions under exponential-all; Qn09's vbe under the elements downstream).
//
// Rows: KCL at each node (amperes, the currents into the node), and one row per junction (volts,
// the junction against its branch voltage, with RS where the law has it, as
// detector-exp-integrator.ts writes them; the attack string adds its current-equality row, in
// amperes). Anode 1 is Dn03's (driven by +a through Cn09, biased by Rn34); anode 2 is Dn02's
// (−a through Cn08, Rn33). Each capacitor is its trapezoidal companion i = (v − base)/k, with
// base = v(n) + k·i(n) from its committed state (baseOf); Rn37 is
// in series with Cn10, so the Cn10 branch is (tp66 − base)/(Rn37 + k). In "rest" every capacitor
// is open. Each PWL branch (the rectifier diodes or the single source, Dn04-Dn05, the attack and
// release strings) is fixed on or off by a bit of the region.
//
// What is shared with branchLawCurrent (a branch's current at its branch voltage), exactly:
//   - kclResidualsA evaluates every branch at its node voltages alone: each PWL branch, the
//     rectifier's junction and each junction string (Dn04-Dn05 at tp67 − tp66, the attack at
//     tp65 − line, the release at line − tp65) through branchLawCurrent, and Qn09 at
//     tp66 − tp65. The solver's 1e-12 A check on return therefore ties Newton's solution to
//     branchLawCurrent, the function the counterpart-law tests evaluate.
//   - The Newton rows (residuals) share it only for the rectifier's single junction, at its
//     junction unknown (no RS, so at a solution that is its branch voltage). Inside a region a
//     PWL branch is its on or off line; a string is its junctions' own currents at their
//     unknown voltages, and Qn09 is at its vbe unknown: a string's series current
//     (branchLawCurrent solves it by rtsafe in one junction voltage) would nest a root solve in
//     Newton.
//
// Rows and Jacobian are written into a workspace preallocated once per layout (workspaceFor,
// detector-elements-stamp.ts), with no allocation in the Newton rows.
//
// Omitted: as detector-elements-circuit.ts states. Nothing here solves; the solver is
// detector-elements-solve.ts.
import type { BranchLaw, ElementsCircuit } from "@/detector-elements-circuit";
import { branchLawCurrent } from "@/detector-elements-branch";
import { at, branch, row, type Workspace } from "@/detector-elements-stamp";
import { diodeConductance, diodeCurrent, type DiodeModel } from "@/diode";
import { qn09AtVbe } from "@/qn09";

export type ElementsNode = "anode1" | "anode2" | "tp67" | "tp66" | "tp65" | "line";
export const ELEMENTS_NODES: readonly ElementsNode[] = ["anode1", "anode2", "tp67", "tp66", "tp65", "line"];
export type JunctionName = "d1" | "d2" | "vj" | "vbe" | "a1" | "a2" | "r";
export const JUNCTION_NAMES: readonly JunctionName[] = ["d1", "d2", "vj", "vbe", "a1", "a2", "r"];
/** The PWL branches, in bit order: the single source or the rectifier diodes, then pre, attack, release. */
export type PwlBranch = "single" | "d1" | "d2" | "pre" | "attack" | "release";
export const PWL_BRANCHES: readonly PwlBranch[] = ["single", "d1", "d2", "pre", "attack", "release"];

/**
 * One capacitor's committed state (v, i) and k = h/(2C). Its trapezoidal companion for the step is
 * i' = (v' − base)/k with base = v + k·i (baseOf).
 */
export interface Companion {
  k: number;
  v: number;
  i: number;
}

/** The companion's history term: v + k·i. */
export function baseOf(comp: Companion): number {
  return comp.v + comp.k * comp.i;
}

export type Mode = { kind: "rest" } | { kind: "step"; c08: Companion | null; c09: Companion | null; c10: Companion; c06: Companion | null };

/** The splitter drive a is signed (anode 1 takes +a, anode 2 −a); tp66's volts are absolute. */
export type Drive = { node: "splitter"; a: number } | { node: "tp66"; volts: number };

/** A bit per PWL branch present (Layout.bit), set when the branch is on. */
export type Region = number;

export type Capacitor = "c08" | "c09" | "c10" | "c06";

export interface Layout {
  size: number;
  node: Record<ElementsNode, number | null>;
  junction: Record<JunctionName, number | null>;
  bit: Record<PwlBranch, number | null>;
  bits: number;
}

/** Index of each unknown present for the circuit's topology and law, and each PWL branch's bit. */
export function layoutFor(c: ElementsCircuit): Layout {
  const t = c.topology;
  const splitter = t.drive === "splitter";
  const elements = t.downstream === "elements";
  if (!splitter && !elements) throw new Error(`detector elements: drive "tp66" with downstream "none" leaves no unknowns (band ${c.band}, law ${c.law})`);
  const bias = splitter && t.rectifier === "two-diodes-bias-path";
  let n = 0;
  const next = (present: boolean): number | null => (present ? n++ : null);
  const node: Record<ElementsNode, number | null> = {
    anode1: next(bias), anode2: next(bias), tp67: next(splitter), tp66: next(splitter), tp65: next(elements), line: next(elements),
  };
  const rect = c.rectifierDiode.kind;
  if (rect === "junctions") throw new Error(`detector elements: a rectifier string of junctions is not modelled (band ${c.band}, law ${c.law})`);
  if (splitter && rect === "junction" && t.rectifier === "single-source") throw new Error(`detector elements: the single source is PWL only (band ${c.band}, law ${c.law})`);
  const rectJ = splitter && rect === "junction";
  const preJ = splitter && c.pre.kind !== "pwl";
  if (preJ) identicalPair(c.pre);
  const intJ = elements && c.attack.kind !== "pwl";
  if (elements) checkIntegratorLaws(c.attack, c.release);
  const junction: Record<JunctionName, number | null> = {
    d1: next(rectJ), d2: next(rectJ), vj: next(preJ), vbe: next(elements), a1: next(intJ), a2: next(intJ), r: next(intJ),
  };
  let b = 0;
  const bit = (present: boolean): number | null => (present ? b++ : null);
  const rectPwl = splitter && rect === "pwl";
  const single = rectPwl && t.rectifier === "single-source";
  const bits: Record<PwlBranch, number | null> = {
    single: bit(single), d1: bit(rectPwl && !single), d2: bit(rectPwl && !single),
    pre: bit(splitter && c.pre.kind === "pwl"), attack: bit(elements && c.attack.kind === "pwl"), release: bit(elements && c.release.kind === "pwl"),
  };
  return { size: n, node, junction, bit: bits, bits: b };
}

function identicalPair(law: BranchLaw): DiodeModel {
  if (law.kind !== "junctions") throw new Error(`detector elements: the pre-integrator pair must be PWL or a string of junctions, got ${law.kind}`);
  const [m, other, ...rest] = law.models;
  if (m === undefined || other === undefined || rest.length > 0 || other.type !== m.type) {
    throw new Error(`detector elements: the pre-integrator needs two identical junctions, got ${law.models.map((j) => j.type).join("-")}`);
  }
  return m;
}

function checkIntegratorLaws(attack: BranchLaw, release: BranchLaw): void {
  if (attack.kind === "pwl" && release.kind === "pwl") return;
  if (attack.kind !== "junctions" || attack.models.length !== 2) throw new Error(`detector elements: the attack string must be PWL or two junctions`);
  if (release.kind !== "junctions" || release.models.length !== 1) throw new Error(`detector elements: the release must be PWL or one junction`);
}

function attackModels(law: BranchLaw): readonly [DiodeModel, DiodeModel] {
  if (law.kind !== "junctions") throw new Error(`detector elements: the attack string is not junctions`);
  const [m1, m2] = law.models;
  if (m1 === undefined || m2 === undefined) throw new Error(`detector elements: the attack string needs two junctions`);
  return [m1, m2];
}

function releaseModel(law: BranchLaw): DiodeModel {
  if (law.kind !== "junctions") throw new Error(`detector elements: the release is not a junction`);
  const [m] = law.models;
  if (m === undefined) throw new Error(`detector elements: the release needs one junction`);
  return m;
}

function rectifierModel(law: BranchLaw): DiodeModel {
  if (law.kind !== "junction") throw new Error(`detector elements: the rectifier diode is not a junction`);
  return law.model;
}

function pwlOf(law: BranchLaw): { thresholdV: number; onOhm: number } {
  if (law.kind !== "pwl") throw new Error(`detector elements: expected a PWL branch, got ${law.kind}`);
  return law;
}

export { branchLawCurrent };
export type { Workspace };

export interface System {
  f: number[];
  jac: number[][];
}

export const CAPACITORS: readonly Capacitor[] = ["c08", "c09", "c10", "c06"];
const workspaces = new WeakMap<Layout, Workspace>();

/** The layout's workspace, made once. Not reentrant: one evaluation at a time per layout. */
export function workspaceFor(layout: Layout): Workspace {
  const known = workspaces.get(layout);
  if (known !== undefined) return known;
  const n = layout.size;
  const ws = {
    n, f: new Float64Array(n), jac: new Float64Array(n * n), kcl: new Float64Array(ELEMENTS_NODES.length),
    cap: new Float64Array(CAPACITORS.length), margins: new Float64Array(layout.bits),
  };
  workspaces.set(layout, ws);
  return ws;
}

/** A PWL branch's state: fixed by its region bit, or (region null) on its own law. */
function pwlOn(law: { thresholdV: number }, region: Region | null, bit: number | null, v: number): boolean {
  if (bit === null) throw new Error(`detector elements: a PWL branch with no region bit`);
  return region === null ? v > law.thresholdV : (region & (1 << bit)) !== 0;
}

/** A PWL branch's current: its on line in the region, or (region null) branchLawCurrent. */
function pwlI(law: { thresholdV: number; onOhm: number }, region: Region | null, on: boolean, v: number): number {
  if (region === null) return branchLawCurrent({ kind: "pwl", thresholdV: law.thresholdV, onOhm: law.onOhm }, v);
  return on ? (v - law.thresholdV) / law.onOhm : 0;
}

function need(comp: Companion | null, name: string, c: ElementsCircuit): Companion {
  if (comp === null) throw new Error(`detector elements: "step" mode needs ${name}'s companion (band ${c.band}, law ${c.law}, ${c.topology.rectifier}/${c.topology.downstream})`);
  return comp;
}

const REST: Mode = { kind: "rest" };

/** The rows and Jacobian into ws. With region null every branch is on its own law at its node voltages (the KCL check). */
export function evaluateInto(ws: Workspace, c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, region: Region | null, x: Float64Array): void {
  if (drive.node !== c.topology.drive) throw new Error(`detector elements: drive "${drive.node}" given to a "${c.topology.drive}"-driven circuit (band ${c.band}, law ${c.law})`);
  if (x.length !== layout.size || ws.n !== layout.size) throw new Error(`detector elements: ${x.length} unknowns given, the layout has ${layout.size}`);
  ws.f.fill(0);
  ws.jac.fill(0);
  const { node, junction: jn, bit } = layout;
  if (drive.node === "splitter") stampFront(ws, c, layout, mode, drive.a, region, x);
  if (c.topology.downstream !== "elements") return;
  const Ti = node.tp65;
  const Li = node.line;
  const T = at(x, Ti);
  const L = at(x, Li);
  const Qi = node.tp66;
  const Q = drive.node === "tp66" ? drive.volts : at(x, Qi);
  const vbeI = jn.vbe;
  if (vbeI === null) throw new Error(`detector elements: Qn09's vbe is not an unknown`);
  const vbe = at(x, vbeI);
  // Free (no region, the KCL check): Qn09 at its node voltages, not at the vbe unknown.
  const q = qn09AtVbe(c.qn09, region === null ? Q - T : vbe);
  branch(ws, Qi, null, q.iB, vbeI, q.gB, null, 0);
  branch(ws, null, Ti, q.iE, vbeI, q.gE, null, 0);
  row(ws, vbeI, vbe - (Q - T), vbeI, 1, Qi, -1, Ti, 1, null, 0);
  branch(ws, Ti, null, (T - c.theveninEb) / c.rb, Ti, 1 / c.rb, null, 0);
  branch(ws, Ti, Li, (T - L) / c.r40, Ti, 1 / c.r40, Li, -1 / c.r40);
  if (c.attack.kind === "pwl") {
    const att = pwlOf(c.attack);
    const onA = pwlOn(att, region, bit.attack, T - L);
    const gA = onA ? 1 / att.onOhm : 0;
    branch(ws, Ti, Li, pwlI(att, region, onA, T - L), Ti, gA, Li, -gA);
    const rel = pwlOf(c.release);
    const onR = pwlOn(rel, region, bit.release, L - T);
    const gR = onR ? 1 / rel.onOhm : 0;
    branch(ws, Li, Ti, pwlI(rel, region, onR, L - T), Li, gR, Ti, -gR);
  } else {
    const [m1, m2] = attackModels(c.attack);
    const a1I = jn.a1;
    const a2I = jn.a2;
    const rI = jn.r;
    if (a1I === null || a2I === null || rI === null) throw new Error(`detector elements: the integrator junctions are not unknowns`);
    const a1 = at(x, a1I);
    const a2 = at(x, a2I);
    const i1 = diodeCurrent(m1, a1);
    const g1 = diodeConductance(m1, a1);
    const g2 = diodeConductance(m2, a2);
    const rsA = m1.rs + m2.rs;
    branch(ws, Ti, Li, region === null ? branchLawCurrent(c.attack, T - L) : i1, a1I, g1, null, 0);
    row(ws, a1I, i1 - diodeCurrent(m2, a2), a1I, g1, a2I, -g2, null, 0, null, 0);
    row(ws, a2I, a1 + a2 + rsA * i1 - (T - L), a1I, 1 + rsA * g1, a2I, 1, Ti, -1, Li, 1);
    const mr = releaseModel(c.release);
    const r = at(x, rI);
    const ir = diodeCurrent(mr, r);
    const gr = diodeConductance(mr, r);
    branch(ws, Li, Ti, region === null ? branchLawCurrent(c.release, L - T) : ir, rI, gr, null, 0);
    row(ws, rI, r + mr.rs * ir - (L - T), rI, 1 + mr.rs * gr, Li, -1, Ti, 1, null, 0);
  }
  branch(ws, Li, null, L / c.leakOhm, Li, 1 / c.leakOhm, null, 0);
  if (mode.kind === "step") {
    const c06 = need(mode.c06, "Cn06", c);
    branch(ws, Li, null, (L - baseOf(c06)) / c06.k, Li, 1 / c06.k, null, 0);
  }
}

/** One rectifier diode from its anode (an unknown, or the ideal source at va) to tp67, with its bias path. */
function stampAnode(
  ws: Workspace, c: ElementsCircuit, mode: Mode, region: Region | null, x: Float64Array, Pi: number | null, P: number,
  ai: number | null, drive: number, r: number, cap: Companion | null, capName: string, ji: number | null, bi: number | null,
): void {
  const va = ai !== null ? at(x, ai) : c.rail38 + drive;
  if (ai !== null) {
    branch(ws, null, ai, (c.rail38 - va) / r, ai, -1 / r, null, 0);
    if (mode.kind === "step") {
      const comp = need(cap, capName, c);
      branch(ws, null, ai, (drive - va - baseOf(comp)) / comp.k, ai, -1 / comp.k, null, 0);
    }
  }
  if (c.rectifierDiode.kind === "pwl") {
    const on = pwlOn(c.rectifierDiode, region, bi, va - P);
    const g = on ? 1 / c.rectifierDiode.onOhm : 0;
    branch(ws, ai, Pi, pwlI(c.rectifierDiode, region, on, va - P), ai, g, Pi, -g);
  } else {
    const m = rectifierModel(c.rectifierDiode);
    if (ji === null) throw new Error(`detector elements: the rectifier junction is not an unknown`);
    const vd = at(x, ji);
    branch(ws, ai, Pi, branchLawCurrent(c.rectifierDiode, region === null ? va - P : vd), ji, diodeConductance(m, vd), null, 0);
    row(ws, ji, vd - (va - P), ji, 1, ai, -1, Pi, 1, null, 0);
  }
}

/** The rectifier, Rn35, the pre-integrator and the Cn10 branch (splitter drive only). */
function stampFront(ws: Workspace, c: ElementsCircuit, layout: Layout, mode: Mode, a: number, region: Region | null, x: Float64Array): void {
  const { node, junction: jn, bit } = layout;
  const Pi = node.tp67;
  const Qi = node.tp66;
  const P = at(x, Pi);
  const Q = at(x, Qi);
  if (c.topology.rectifier === "single-source") {
    const src = c.singleSource.restCathodeV + Math.abs(a);
    const law = { thresholdV: 0, onOhm: c.singleSource.r02 };
    const on = pwlOn(law, region, bit.single, src - P);
    branch(ws, null, Pi, pwlI(law, region, on, src - P), Pi, -(on ? 1 / law.onOhm : 0), null, 0);
  } else {
    const bias = c.topology.rectifier === "two-diodes-bias-path";
    const step = mode.kind === "step";
    stampAnode(ws, c, mode, region, x, Pi, P, bias ? node.anode1 : null, a, c.r34, step ? mode.c09 : null, "Cn09", jn.d1, bit.d1);
    stampAnode(ws, c, mode, region, x, Pi, P, bias ? node.anode2 : null, -a, c.r33, step ? mode.c08 : null, "Cn08", jn.d2, bit.d2);
  }
  branch(ws, Pi, null, (P - c.rail32) / c.r35, Pi, 1 / c.r35, null, 0);
  branch(ws, Pi, Qi, (P - Q) / c.r36, Pi, 1 / c.r36, Qi, -1 / c.r36);
  if (c.pre.kind === "pwl") {
    const on = pwlOn(c.pre, region, bit.pre, P - Q);
    const g = on ? 1 / c.pre.onOhm : 0;
    branch(ws, Pi, Qi, pwlI(c.pre, region, on, P - Q), Pi, g, Qi, -g);
  } else {
    const m = identicalPair(c.pre);
    const ji = jn.vj;
    if (ji === null) throw new Error(`detector elements: the pre-integrator junction is not an unknown`);
    const vj = at(x, ji);
    const i = diodeCurrent(m, vj);
    const g = diodeConductance(m, vj);
    branch(ws, Pi, Qi, region === null ? branchLawCurrent(c.pre, P - Q) : i, ji, g, null, 0);
    row(ws, ji, 2 * vj + 2 * m.rs * i - (P - Q), ji, 2 + 2 * m.rs * g, Pi, -1, Qi, 1, null, 0);
  }
  if (mode.kind === "step") {
    const r = c.r37 + mode.c10.k;
    branch(ws, Qi, null, (Q - baseOf(mode.c10)) / r, Qi, 1 / r, null, 0);
  }
}

function checkRegion(layout: Layout, region: Region): void {
  if (!(Number.isInteger(region) && region >= 0 && region < 2 ** layout.bits)) throw new Error(`detector elements: region ${region} out of range (${layout.bits} PWL bits)`);
}

/** The residuals and their Jacobian in the region (each PWL branch fixed by its bit), as fresh arrays. */
export function residuals(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, region: Region, x: Float64Array): System {
  checkRegion(layout, region);
  const ws = workspaceFor(layout);
  evaluateInto(ws, c, layout, mode, drive, region, x);
  const n = layout.size;
  return { f: Array.from(ws.f), jac: Array.from({ length: n }, (_, r) => Array.from(ws.jac.subarray(r * n, (r + 1) * n))) };
}

export interface SolutionResiduals {
  /** KCL at each node present, in amperes. */
  kclA: Partial<Record<ElementsNode, number>>;
  /** Each capacitor's trapezoidal identity in "step" mode, in volts; empty in "rest". */
  capacitorsV: Partial<Record<Capacitor, number>>;
}

/**
 * The residuals at a solution into ws.kcl and ws.cap (NaN where absent), from one evaluation of
 * the network with every capacitor open and every branch on its own law at its node voltages (no
 * region). KCL at a capacitor's node adds the capacitor's companion current. Each capacitor's
 * residual is its trapezoidal identity against its committed state,
 * v(n+1) − v(n) − k·(i(n+1) + i(n)), with i(n+1) the current the network gives it and v(n+1) its
 * voltage (drive side less anode for Cn08/Cn09, tp66 less Rn37·i for Cn10, the line for Cn06), so
 * a wrong companion base shows in it.
 */
export function solutionResidualsInto(ws: Workspace, c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, x: Float64Array): void {
  evaluateInto(ws, c, layout, REST, drive, null, x);
  const { node } = layout;
  const net = (i: number | null): number => {
    const v = i === null ? undefined : ws.f[i];
    if (v === undefined) throw new Error(`detector elements: no row ${i}`);
    return v;
  };
  ELEMENTS_NODES.forEach((name, k) => {
    const i = node[name];
    ws.kcl[k] = i === null ? NaN : net(i);
  });
  ws.cap.fill(NaN);
  if (mode.kind === "rest") return;
  const trap = (vNext: number, iNext: number, comp: Companion): number => vNext - comp.v - comp.k * (iNext + comp.i);
  if (drive.node === "splitter" && node.anode1 !== null && node.anode2 !== null) {
    const a = drive.a;
    const c09 = need(mode.c09, "Cn09", c);
    const c08 = need(mode.c08, "Cn08", c);
    const v09 = a - at(x, node.anode1);
    const v08 = -a - at(x, node.anode2);
    ws.kcl[0] = net(node.anode1) + (v09 - baseOf(c09)) / c09.k;
    ws.kcl[1] = net(node.anode2) + (v08 - baseOf(c08)) / c08.k;
    ws.cap[1] = trap(v09, -net(node.anode1), c09);
    ws.cap[0] = trap(v08, -net(node.anode2), c08);
  }
  if (node.tp66 !== null) {
    const q = at(x, node.tp66);
    const i10 = net(node.tp66);
    ws.kcl[3] = i10 - (q - baseOf(mode.c10)) / (c.r37 + mode.c10.k);
    ws.cap[2] = trap(q - c.r37 * i10, i10, mode.c10);
  }
  if (node.line !== null) {
    const c06 = need(mode.c06, "Cn06", c);
    const l = at(x, node.line);
    const i06 = net(node.line);
    ws.kcl[5] = i06 - (l - baseOf(c06)) / c06.k;
    ws.cap[3] = trap(l, i06, c06);
  }
}

/** solutionResidualsInto, as records of the nodes and capacitors present. */
export function solutionResiduals(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, x: Float64Array): SolutionResiduals {
  const ws = workspaceFor(layout);
  solutionResidualsInto(ws, c, layout, mode, drive, x);
  const kclA: Partial<Record<ElementsNode, number>> = {};
  const capacitorsV: Partial<Record<Capacitor, number>> = {};
  ELEMENTS_NODES.forEach((name, k) => {
    const v = ws.kcl[k];
    if (v !== undefined && !Number.isNaN(v)) kclA[name] = v;
  });
  CAPACITORS.forEach((name, k) => {
    const v = ws.cap[k];
    if (v !== undefined && !Number.isNaN(v)) capacitorsV[name] = v;
  });
  return { kclA, capacitorsV };
}

/** KCL at each node present, in amperes, from the node voltages alone (solutionResiduals). */
export function kclResidualsA(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, x: Float64Array): Partial<Record<ElementsNode, number>> {
  return solutionResiduals(c, layout, mode, drive, x).kclA;
}

/** Each capacitor's trapezoidal identity against its committed state, in volts (solutionResiduals). */
export function capacitorResidualsV(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, x: Float64Array): Partial<Record<Capacitor, number>> {
  return solutionResiduals(c, layout, mode, drive, x).capacitorsV;
}

/**
 * Each PWL branch's voltage less its threshold into out, indexed by bit: the single source's
 * voltage less tp67, a rectifier diode's anode less tp67, tp67 less tp66 (pre), tp65 less the
 * line (attack), the line less tp65 (release), each less its threshold.
 */
export function pwlMarginsInto(out: Float64Array, c: ElementsCircuit, layout: Layout, drive: Drive, x: Float64Array): void {
  const { node, bit } = layout;
  const set = (b: number | null, m: number): void => {
    if (b !== null) out[b] = m;
  };
  if (drive.node === "splitter") {
    const P = at(x, node.tp67);
    const a = drive.a;
    set(bit.single, c.singleSource.restCathodeV + Math.abs(a) - P);
    if (bit.d1 !== null || bit.d2 !== null) {
      const thr = pwlOf(c.rectifierDiode).thresholdV;
      const bias = c.topology.rectifier === "two-diodes-bias-path";
      set(bit.d1, (bias ? at(x, node.anode1) : c.rail38 + a) - P - thr);
      set(bit.d2, (bias ? at(x, node.anode2) : c.rail38 - a) - P - thr);
    }
    if (bit.pre !== null) set(bit.pre, P - at(x, node.tp66) - pwlOf(c.pre).thresholdV);
  }
  if (bit.attack !== null) set(bit.attack, at(x, node.tp65) - at(x, node.line) - pwlOf(c.attack).thresholdV);
  if (bit.release !== null) set(bit.release, at(x, node.line) - at(x, node.tp65) - pwlOf(c.release).thresholdV);
}

/** pwlMarginsInto, as a fresh array. */
export function pwlMargins(c: ElementsCircuit, layout: Layout, drive: Drive, x: Float64Array): number[] {
  const out = new Float64Array(layout.bits);
  pwlMarginsInto(out, c, layout, drive, x);
  return Array.from(out);
}

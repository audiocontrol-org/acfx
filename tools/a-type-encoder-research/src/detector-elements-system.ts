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
// Omitted: as detector-elements-circuit.ts states. Nothing here solves; the solver is
// detector-elements-solve.ts.
import type { BranchLaw, ElementsCircuit } from "@/detector-elements-circuit";
import { THERMAL_VOLTAGE, diodeConductance, diodeCurrent, type DiodeModel } from "@/diode";
import { solveIncreasing, type Point } from "@/junction-newton";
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

/**
 * A branch's current at branch voltage v: PWL max(0, (v − threshold)/on-resistance); one
 * junction's law (no RS); or a string of junctions, each with its RS, solved for the common
 * current by bisection.
 */
export function branchLawCurrent(law: BranchLaw, v: number): number {
  if (!Number.isFinite(v)) throw new Error(`branch law (${law.kind}): non-finite voltage ${v}`);
  if (law.kind === "pwl") return Math.max(0, (v - law.thresholdV) / law.onOhm);
  if (law.kind === "junction") return diodeCurrent(law.model, v);
  return seriesCurrent(law.models, v);
}

/**
 * The common current of junctions in series, each with its RS, at voltage v. At most one junction
 * may carry a recombination term (ISR); it is the reference (else the first junction). The
 * string is solved in the reference's junction voltage u, of which the current I_ref(u) is
 * explicit and every other junction's voltage is closed form (n·V_T·log1p(i/IS)):
 * F(u) = u + Σ others + RS·I_ref(u) − v rises with u, and lies in [0, v] for v > 0 and [v, 0]
 * for v < 0. Where I_ref(u) is at or below another junction's −IS the string cannot carry it,
 * and F is −∞. rtsafe, to 1e-16 V in F.
 */
function seriesCurrent(models: readonly DiodeModel[], v: number): number {
  const withIsr = models.filter((m) => m.isr > 0);
  if (models.length === 0 || withIsr.length > 1) throw new Error(`branch law: a string of ${models.length} junctions, ${withIsr.length} with ISR, is not modelled`);
  if (v === 0) return 0;
  const ref = withIsr[0] ?? models[0];
  if (ref === undefined) throw new Error(`branch law: a string with no junctions`);
  const others = models.filter((m) => m !== ref);
  const floor = Math.min(Infinity, ...others.map((m) => m.is));
  const rs = models.reduce((s, m) => s + m.rs, 0);
  const vt = THERMAL_VOLTAGE;
  const f = (u: number): Point => {
    const i = diodeCurrent(ref, u);
    if (!(i > -floor)) return { v: -Infinity, d: Infinity };
    const g = diodeConductance(ref, u);
    let sum = u + rs * i - v;
    let slope = rs;
    for (const m of others) {
      sum += m.n * vt * Math.log1p(i / m.is);
      slope += (m.n * vt) / (m.is + i);
    }
    const d = 1 + slope * g;
    return { v: sum, d, scale: d };
  };
  const lo = Math.min(0, v);
  const hi = Math.max(0, v);
  return diodeCurrent(ref, solveIncreasing(f, lo, hi, 0.5 * (lo + hi), 1e-16, 0, `branch law: string current at ${v} V`));
}

export interface System {
  f: number[];
  jac: number[][];
}

function at(x: Float64Array, i: number): number {
  const v = x[i];
  if (v === undefined) throw new Error(`detector elements: no unknown ${i} (size ${x.length})`);
  return v;
}

type Grad = readonly [number | null, number];

class Stamper {
  readonly f: number[];
  readonly jac: number[][];
  constructor(n: number) {
    this.f = new Array<number>(n).fill(0);
    this.jac = Array.from({ length: n }, () => new Array<number>(n).fill(0));
  }
  addJ(row: number, col: number | null, g: number): void {
    if (col === null) return;
    const r = this.jac[row];
    const v = r?.[col];
    if (r === undefined || v === undefined) throw new Error(`detector elements: no Jacobian entry ${row},${col}`);
    r[col] = v + g;
  }
  addF(row: number, v: number): void {
    const f = this.f[row];
    if (f === undefined) throw new Error(`detector elements: no row ${row}`);
    this.f[row] = f + v;
  }
  /** Current i from node `from` to node `to` (null: a fixed node), with dI/dx per unknown. */
  branch(from: number | null, to: number | null, i: number, grads: readonly Grad[]): void {
    if (from !== null) {
      this.addF(from, -i);
      for (const [c, g] of grads) this.addJ(from, c, -g);
    }
    if (to !== null) {
      this.addF(to, i);
      for (const [c, g] of grads) this.addJ(to, c, g);
    }
  }
  /** A junction row: its value and dRow/dx per unknown. */
  row(r: number, value: number, grads: readonly Grad[]): void {
    this.addF(r, value);
    for (const [c, g] of grads) this.addJ(r, c, g);
  }
}

/** A PWL branch: fixed on/off by its region bit, or (region null) its own law, branchLawCurrent. */
function pwlBranch(law: { thresholdV: number; onOhm: number }, region: Region | null, bit: number | null, v: number): { i: number; g: number } {
  if (bit === null) throw new Error(`detector elements: a PWL branch with no region bit`);
  if (region === null) {
    const i = branchLawCurrent({ kind: "pwl", thresholdV: law.thresholdV, onOhm: law.onOhm }, v);
    return { i, g: i > 0 ? 1 / law.onOhm : 0 };
  }
  return (region & (1 << bit)) !== 0 ? { i: (v - law.thresholdV) / law.onOhm, g: 1 / law.onOhm } : { i: 0, g: 0 };
}

function evaluate(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, region: Region | null, x: Float64Array): Stamper {
  if (drive.node !== c.topology.drive) throw new Error(`detector elements: drive "${drive.node}" given to a "${c.topology.drive}"-driven circuit (band ${c.band}, law ${c.law})`);
  if (x.length !== layout.size) throw new Error(`detector elements: ${x.length} unknowns given, the layout has ${layout.size}`);
  const s = new Stamper(layout.size);
  const val = (i: number | null, name: string): number => {
    if (i === null) throw new Error(`detector elements: ${name} is not an unknown here`);
    return at(x, i);
  };
  const { node, junction: jn, bit } = layout;
  if (drive.node === "splitter") stampFront(c, layout, mode, drive.a, region, x, s, val);
  if (c.topology.downstream === "elements") {
    const Ti = node.tp65;
    const Li = node.line;
    const T = val(Ti, "tp65");
    const L = val(Li, "line");
    const Qi = node.tp66;
    const Q = drive.node === "tp66" ? drive.volts : val(Qi, "tp66");
    const vbeI = jn.vbe;
    if (vbeI === null) throw new Error(`detector elements: Qn09's vbe is not an unknown`);
    const vbe = at(x, vbeI);
    // Free (no region, the KCL check): Qn09 at its node voltages, not at the vbe unknown.
    const q = qn09AtVbe(c.qn09, region === null ? Q - T : vbe);
    s.branch(Qi, null, q.iB, [[vbeI, q.gB]]);
    s.branch(null, Ti, q.iE, [[vbeI, q.gE]]);
    s.row(vbeI, vbe - (Q - T), [[vbeI, 1], [Qi, -1], [Ti, 1]]);
    s.branch(Ti, null, (T - c.theveninEb) / c.rb, [[Ti, 1 / c.rb]]);
    s.branch(Ti, Li, (T - L) / c.r40, [[Ti, 1 / c.r40], [Li, -1 / c.r40]]);
    if (c.attack.kind === "pwl") {
      const a = pwlBranch(pwlOf(c.attack), region, bit.attack, T - L);
      s.branch(Ti, Li, a.i, [[Ti, a.g], [Li, -a.g]]);
      const r = pwlBranch(pwlOf(c.release), region, bit.release, L - T);
      s.branch(Li, Ti, r.i, [[Li, r.g], [Ti, -r.g]]);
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
      s.branch(Ti, Li, region === null ? branchLawCurrent(c.attack, T - L) : i1, [[a1I, g1]]);
      s.row(a1I, i1 - diodeCurrent(m2, a2), [[a1I, g1], [a2I, -g2]]);
      s.row(a2I, a1 + a2 + rsA * i1 - (T - L), [[a1I, 1 + rsA * g1], [a2I, 1], [Ti, -1], [Li, 1]]);
      const mr = releaseModel(c.release);
      const r = at(x, rI);
      const ir = diodeCurrent(mr, r);
      const gr = diodeConductance(mr, r);
      s.branch(Li, Ti, region === null ? branchLawCurrent(c.release, L - T) : ir, [[rI, gr]]);
      s.row(rI, r + mr.rs * ir - (L - T), [[rI, 1 + mr.rs * gr], [Li, -1], [Ti, 1]]);
    }
    s.branch(Li, null, L / c.leakOhm, [[Li, 1 / c.leakOhm]]);
    if (mode.kind === "step") {
      const c06 = need(mode.c06, "Cn06", c);
      s.branch(Li, null, (L - baseOf(c06)) / c06.k, [[Li, 1 / c06.k]]);
    }
  }
  return s;
}

function need(comp: Companion | null, name: string, c: ElementsCircuit): Companion {
  if (comp === null) throw new Error(`detector elements: "step" mode needs ${name}'s companion (band ${c.band}, law ${c.law}, ${c.topology.rectifier}/${c.topology.downstream})`);
  return comp;
}

/** The rectifier, Rn35, the pre-integrator and the Cn10 branch (splitter drive only). */
function stampFront(
  c: ElementsCircuit, layout: Layout, mode: Mode, a: number, region: Region | null, x: Float64Array, s: Stamper,
  val: (i: number | null, name: string) => number,
): void {
  const { node, junction: jn, bit } = layout;
  const Pi = node.tp67;
  const Qi = node.tp66;
  const P = val(Pi, "tp67");
  const Q = val(Qi, "tp66");
  if (c.topology.rectifier === "single-source") {
    const src = c.singleSource.restCathodeV + Math.abs(a);
    const d = pwlBranch({ thresholdV: 0, onOhm: c.singleSource.r02 }, region, bit.single, src - P);
    s.branch(null, Pi, d.i, [[Pi, -d.g]]);
  } else {
    const bias = c.topology.rectifier === "two-diodes-bias-path";
    const anodes = [
      { ai: node.anode1, drive: a, r: c.r34, cap: mode.kind === "step" ? mode.c09 : null, name: "Cn09", ji: jn.d1, bi: bit.d1 },
      { ai: node.anode2, drive: -a, r: c.r33, cap: mode.kind === "step" ? mode.c08 : null, name: "Cn08", ji: jn.d2, bi: bit.d2 },
    ];
    for (const an of anodes) {
      const ai = bias ? an.ai : null;
      const va = bias ? val(ai, "an anode") : c.rail38 + an.drive;
      if (bias) {
        s.branch(null, ai, (c.rail38 - va) / an.r, [[ai, -1 / an.r]]);
        if (mode.kind === "step") {
          const cap = need(an.cap, an.name, c);
          s.branch(null, ai, (an.drive - va - baseOf(cap)) / cap.k, [[ai, -1 / cap.k]]);
        }
      }
      if (c.rectifierDiode.kind === "pwl") {
        const d = pwlBranch(c.rectifierDiode, region, an.bi, va - P);
        s.branch(ai, Pi, d.i, [[ai, d.g], [Pi, -d.g]]);
      } else {
        const m = rectifierModel(c.rectifierDiode);
        const ji = an.ji;
        if (ji === null) throw new Error(`detector elements: the rectifier junction is not an unknown`);
        const vd = at(x, ji);
        s.branch(ai, Pi, branchLawCurrent(c.rectifierDiode, region === null ? va - P : vd), [[ji, diodeConductance(m, vd)]]);
        s.row(ji, vd - (va - P), [[ji, 1], [ai, -1], [Pi, 1]]);
      }
    }
  }
  s.branch(Pi, null, (P - c.rail32) / c.r35, [[Pi, 1 / c.r35]]);
  s.branch(Pi, Qi, (P - Q) / c.r36, [[Pi, 1 / c.r36], [Qi, -1 / c.r36]]);
  if (c.pre.kind === "pwl") {
    const d = pwlBranch(c.pre, region, bit.pre, P - Q);
    s.branch(Pi, Qi, d.i, [[Pi, d.g], [Qi, -d.g]]);
  } else {
    const m = identicalPair(c.pre);
    const ji = jn.vj;
    if (ji === null) throw new Error(`detector elements: the pre-integrator junction is not an unknown`);
    const vj = at(x, ji);
    const i = diodeCurrent(m, vj);
    const g = diodeConductance(m, vj);
    s.branch(Pi, Qi, region === null ? branchLawCurrent(c.pre, P - Q) : i, [[ji, g]]);
    s.row(ji, 2 * vj + 2 * m.rs * i - (P - Q), [[ji, 2 + 2 * m.rs * g], [Pi, -1], [Qi, 1]]);
  }
  if (mode.kind === "step") {
    const r = c.r37 + mode.c10.k;
    s.branch(Qi, null, (Q - baseOf(mode.c10)) / r, [[Qi, 1 / r]]);
  }
}

/** The residuals and their Jacobian in the region (each PWL branch fixed by its bit). */
export function residuals(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, region: Region, x: Float64Array): System {
  if (!(Number.isInteger(region) && region >= 0 && region < 2 ** layout.bits)) throw new Error(`detector elements: region ${region} out of range (${layout.bits} PWL bits)`);
  const s = evaluate(c, layout, mode, drive, region, x);
  return { f: s.f, jac: s.jac };
}

export interface SolutionResiduals {
  /** KCL at each node present, in amperes. */
  kclA: Partial<Record<ElementsNode, number>>;
  /** Each capacitor's trapezoidal identity in "step" mode, in volts; empty in "rest". */
  capacitorsV: Partial<Record<Capacitor, number>>;
}

/**
 * The residuals at a solution, from one evaluation of the network with every capacitor open and
 * every branch on its own law at its node voltages (no region). KCL at a capacitor's node adds
 * the capacitor's companion current. Each capacitor's residual is its trapezoidal identity
 * against its committed state, v(n+1) − v(n) − k·(i(n+1) + i(n)), with i(n+1) the current the
 * network gives it and v(n+1) its voltage (drive side less anode for Cn08/Cn09, tp66 less
 * Rn37·i for Cn10, the line for Cn06), so a wrong companion base shows in it.
 */
export function solutionResiduals(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, x: Float64Array): SolutionResiduals {
  const net = evaluate(c, layout, { kind: "rest" }, drive, null, x).f;
  const kclA: Partial<Record<ElementsNode, number>> = {};
  const capacitorsV: Partial<Record<Capacitor, number>> = {};
  const { node } = layout;
  const netAt = (i: number): number => {
    const v = net[i];
    if (v === undefined) throw new Error(`detector elements: no row ${i}`);
    return v;
  };
  for (const name of ELEMENTS_NODES) {
    const i = layout.node[name];
    if (i !== null) kclA[name] = netAt(i);
  }
  if (mode.kind === "rest") return { kclA, capacitorsV };
  const trap = (vNext: number, iNext: number, comp: Companion): number => vNext - comp.v - comp.k * (iNext + comp.i);
  if (drive.node === "splitter" && node.anode1 !== null && node.anode2 !== null) {
    const a = drive.a;
    const c09 = need(mode.c09, "Cn09", c);
    const c08 = need(mode.c08, "Cn08", c);
    const v09 = a - at(x, node.anode1);
    const v08 = -a - at(x, node.anode2);
    kclA.anode1 = netAt(node.anode1) + (v09 - baseOf(c09)) / c09.k;
    kclA.anode2 = netAt(node.anode2) + (v08 - baseOf(c08)) / c08.k;
    capacitorsV.c09 = trap(v09, -netAt(node.anode1), c09);
    capacitorsV.c08 = trap(v08, -netAt(node.anode2), c08);
  }
  if (node.tp66 !== null) {
    const q = at(x, node.tp66);
    const i10 = netAt(node.tp66);
    kclA.tp66 = i10 - (q - baseOf(mode.c10)) / (c.r37 + mode.c10.k);
    capacitorsV.c10 = trap(q - c.r37 * i10, i10, mode.c10);
  }
  if (node.line !== null) {
    const c06 = need(mode.c06, "Cn06", c);
    const l = at(x, node.line);
    const i06 = netAt(node.line);
    kclA.line = i06 - (l - baseOf(c06)) / c06.k;
    capacitorsV.c06 = trap(l, i06, c06);
  }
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
 * Each PWL branch's voltage less its threshold, indexed by bit: the single source's voltage less
 * tp67, a rectifier diode's anode less tp67, tp67 less tp66 (pre), tp65 less the line (attack),
 * the line less tp65 (release), each less its threshold.
 */
export function pwlMargins(c: ElementsCircuit, layout: Layout, drive: Drive, x: Float64Array): number[] {
  const out = new Array<number>(layout.bits).fill(NaN);
  const { node, bit } = layout;
  const v = (i: number | null): number => (i === null ? NaN : at(x, i));
  const set = (b: number | null, m: number): void => {
    if (b !== null) out[b] = m;
  };
  if (drive.node === "splitter") {
    const P = v(node.tp67);
    const a = drive.a;
    set(bit.single, c.singleSource.restCathodeV + Math.abs(a) - P);
    if (bit.d1 !== null || bit.d2 !== null) {
      const thr = pwlOf(c.rectifierDiode).thresholdV;
      const bias = c.topology.rectifier === "two-diodes-bias-path";
      set(bit.d1, (bias ? v(node.anode1) : c.rail38 + a) - P - thr);
      set(bit.d2, (bias ? v(node.anode2) : c.rail38 - a) - P - thr);
    }
    if (bit.pre !== null) set(bit.pre, P - v(node.tp66) - pwlOf(c.pre).thresholdV);
  }
  if (bit.attack !== null) set(bit.attack, v(node.tp65) - v(node.line) - pwlOf(c.attack).thresholdV);
  if (bit.release !== null) set(bit.release, v(node.line) - v(node.tp65) - pwlOf(c.release).thresholdV);
  return out;
}

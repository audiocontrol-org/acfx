// Test-only helpers for the detector elements' system and solver: a fixed start built from the
// rails, the capacitor bookkeeping of a trapezoidal run, and KCL written out independently of
// the module (node voltages only, through the base model's own diode laws and the Qn09 law
// written out here).
import type { DiodeLaw } from "@/compressor-sim";
import { elementsCircuit, type BranchLaw, type ElementsCircuit, type ElementsTopology } from "@/detector-elements-circuit";
import { diodePair, integratorDiodes } from "@/detector-exp-network";
import { ELEMENTS_MAX_ITERATIONS, solveElements, type Solution } from "@/detector-elements-solve";
import type { Drive, ElementsNode, Layout, Mode } from "@/detector-elements-system";
import { THERMAL_VOLTAGE, diodeCurrent } from "@/diode";

export const LAWS: readonly DiodeLaw[] = ["pwl", "exponential-rectifier", "exponential-all"];
export const H = 1 / 48000;
export const baseline = (band: number): number => (band <= 2 ? 2.981 : 2.954);
export const BAND = 2;

export function circuitFor(law: DiodeLaw, topology: ElementsTopology): ElementsCircuit {
  return elementsCircuit(BAND, law, topology, baseline(BAND));
}

/** Zero splitter drive, or tp66 held at 3.3 V. */
export function zeroDrive(c: ElementsCircuit): Drive {
  return c.topology.drive === "splitter" ? { node: "splitter", a: 0 } : { node: "tp66", volts: 3.3 };
}

export const TOPOLOGIES: readonly ElementsTopology[] = [
  { rectifier: "single-source", downstream: "none", drive: "splitter" },
  { rectifier: "two-diodes", downstream: "none", drive: "splitter" },
  { rectifier: "two-diodes-bias-path", downstream: "none", drive: "splitter" },
  { rectifier: "single-source", downstream: "elements", drive: "splitter" },
  { rectifier: "two-diodes", downstream: "elements", drive: "splitter" },
  { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "splitter" },
  { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" },
];

/** mulberry32: a small seeded generator in [0, 1). */
export function rng(seed: number): () => number {
  let s = seed >>> 0;
  return () => {
    s = (s + 0x6d2b79f5) >>> 0;
    let t = s;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

export function get(x: Float64Array, i: number | null, name: string): number {
  if (i === null) throw new Error(`test: ${name} is not an unknown`);
  const v = x[i];
  if (v === undefined) throw new Error(`test: no unknown ${i}`);
  return v;
}

function put(x: Float64Array, i: number | null, v: number): void {
  if (i !== null) x[i] = v;
}

/** Anodes 3.8 V, tp67 = tp66 = 3.4 V, tp65 = tp66 − 0.55 V, line = tp65 − 0.05 V; junctions at their branch voltages. */
export function railStart(c: ElementsCircuit, layout: Layout, drive: Drive): Float64Array {
  const x = new Float64Array(layout.size);
  const { node, junction: j } = layout;
  const p = 3.4;
  const q = drive.node === "tp66" ? drive.volts : p;
  const t = q - 0.55;
  const l = t - 0.05;
  put(x, node.anode1, 3.8);
  put(x, node.anode2, 3.8);
  put(x, node.tp67, p);
  put(x, node.tp66, q);
  put(x, node.tp65, t);
  put(x, node.line, l);
  const a = drive.node === "splitter" ? drive.a : 0;
  put(x, j.d1, c.rail38 + (node.anode1 === null ? a : 0) - p);
  put(x, j.d2, c.rail38 - (node.anode2 === null ? a : 0) - p);
  put(x, j.vj, 0);
  put(x, j.vbe, q - t);
  put(x, j.a1, 0.65 * (t - l));
  put(x, j.a2, 0.35 * (t - l));
  put(x, j.r, l - t);
  return x;
}

export interface CapState {
  c08: { v: number; i: number } | null;
  c09: { v: number; i: number } | null;
  c10: { v: number; i: number };
  c06: { v: number; i: number } | null;
}

/** Each capacitor at its voltage in a zero-drive solution x, with zero current. */
export function capsAtRest(layout: Layout, x: Float64Array): CapState {
  const { node } = layout;
  return {
    c09: node.anode1 === null ? null : { v: -get(x, node.anode1, "anode1"), i: 0 },
    c08: node.anode2 === null ? null : { v: -get(x, node.anode2, "anode2"), i: 0 },
    c10: { v: node.tp66 === null ? 0 : get(x, node.tp66, "tp66"), i: 0 },
    c06: node.line === null ? null : { v: get(x, node.line, "line"), i: 0 },
  };
}

/** The trapezoidal history of a companion, written out here: base = v + k·i. */
export function baseOf(comp: { k: number; v: number; i: number }): number {
  return comp.v + comp.k * comp.i;
}

/** The companions for the next step: each capacitor's committed v and i, with k = h/(2C). */
export function stepMode(c: ElementsCircuit, s: CapState, h: number): Mode {
  const comp = (st: { v: number; i: number }, cap: number): { k: number; v: number; i: number } => ({ k: h / (2 * cap), v: st.v, i: st.i });
  return {
    kind: "step",
    c09: s.c09 === null ? null : comp(s.c09, c.c09),
    c08: s.c08 === null ? null : comp(s.c08, c.c08),
    c10: comp(s.c10, c.c10),
    c06: s.c06 === null ? null : comp(s.c06, c.c06),
  };
}

/** The capacitor states after a step solved at x (each from its own companion). */
export function advanceCaps(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, x: Float64Array): CapState {
  if (mode.kind !== "step") throw new Error("test: advanceCaps needs a step mode");
  const { node } = layout;
  const a = drive.node === "splitter" ? drive.a : 0;
  const capAt = (v: number, comp: { k: number; v: number; i: number } | null): { v: number; i: number } | null =>
    comp === null ? null : { v, i: (v - baseOf(comp)) / comp.k };
  const i10 = node.tp66 === null ? 0 : (get(x, node.tp66, "tp66") - baseOf(mode.c10)) / (c.r37 + mode.c10.k);
  return {
    c09: node.anode1 === null ? null : capAt(a - get(x, node.anode1, "anode1"), mode.c09),
    c08: node.anode2 === null ? null : capAt(-a - get(x, node.anode2, "anode2"), mode.c08),
    c10: { v: baseOf(mode.c10) + mode.c10.k * i10, i: i10 },
    c06: node.line === null ? null : capAt(get(x, node.line, "line"), mode.c06),
  };
}

type Role = "rectifier" | "pre" | "attack" | "release";

const PRE_PAIR = diodePair("1N914", "1N914");
const INTEGRATOR_DIODES = integratorDiodes();

/** A branch's current from node voltages alone: PWL written out, junction strings by DiodePair.current. */
export function branchCurrent(law: BranchLaw, role: Role, v: number): number {
  if (law.kind === "pwl") return Math.max(0, (v - law.thresholdV) / law.onOhm);
  if (law.kind === "junction") return diodeCurrent(law.model, v);
  if (role === "rectifier") throw new Error("test: the rectifier diode is PWL or one junction, not a string");
  const pair = role === "pre" ? PRE_PAIR : role === "attack" ? INTEGRATOR_DIODES.attack : INTEGRATOR_DIODES.release;
  return pair.current(v);
}

/** Qn09's base and emitter currents at Vbe, the law written out (decision 2(b)). */
export function qn09Currents(c: ElementsCircuit, vbe: number): { iB: number; iE: number } {
  if (vbe <= 0) return { iB: 0, iE: 0 };
  const m = c.qn09;
  const iC = m.is * Math.expm1(vbe / (m.nf * THERMAL_VOLTAGE));
  const iB = iC / m.bf + m.ise * Math.expm1(vbe / (m.ne * THERMAL_VOLTAGE));
  return { iB, iE: iC + iB };
}

/** KCL at every node present (currents into the node), from the node voltages only. */
export function independentKcl(c: ElementsCircuit, layout: Layout, mode: Mode, drive: Drive, x: Float64Array): Partial<Record<ElementsNode, number>> {
  const out: Partial<Record<ElementsNode, number>> = {};
  const { node } = layout;
  const t = c.topology;
  if (drive.node === "splitter") {
    const a = drive.a;
    const p = get(x, node.tp67, "tp67");
    const q = get(x, node.tp66, "tp66");
    let rect = 0;
    if (t.rectifier === "single-source") {
      rect = Math.max(0, (c.singleSource.restCathodeV + Math.abs(a) - p) / c.singleSource.r02);
    } else {
      const bias = t.rectifier === "two-diodes-bias-path";
      const a1 = bias ? get(x, node.anode1, "anode1") : c.rail38 + a;
      const a2 = bias ? get(x, node.anode2, "anode2") : c.rail38 - a;
      const i1 = branchCurrent(c.rectifierDiode, "rectifier", a1 - p);
      const i2 = branchCurrent(c.rectifierDiode, "rectifier", a2 - p);
      rect = i1 + i2;
      if (bias) {
        const cap09 = mode.kind === "step" && mode.c09 !== null ? (a - a1 - baseOf(mode.c09)) / mode.c09.k : 0;
        const cap08 = mode.kind === "step" && mode.c08 !== null ? (-a - a2 - baseOf(mode.c08)) / mode.c08.k : 0;
        out.anode1 = cap09 + (c.rail38 - a1) / c.r34 - i1;
        out.anode2 = cap08 + (c.rail38 - a2) / c.r33 - i2;
      }
    }
    const pre = (p - q) / c.r36 + branchCurrent(c.pre, "pre", p - q);
    out.tp67 = rect - (p - c.rail32) / c.r35 - pre;
    const iB = t.downstream === "elements" ? qn09Currents(c, q - get(x, node.tp65, "tp65")).iB : 0;
    const i10 = mode.kind === "step" ? (q - baseOf(mode.c10)) / (c.r37 + mode.c10.k) : 0;
    out.tp66 = pre - iB - i10;
  }
  if (t.downstream === "elements") {
    const q = drive.node === "tp66" ? drive.volts : get(x, node.tp66, "tp66");
    const tt = get(x, node.tp65, "tp65");
    const l = get(x, node.line, "line");
    const iE = qn09Currents(c, q - tt).iE;
    const integ = (tt - l) / c.r40 + branchCurrent(c.attack, "attack", tt - l) - branchCurrent(c.release, "release", l - tt);
    out.tp65 = iE - (tt - c.theveninEb) / c.rb - integ;
    const i06 = mode.kind === "step" && mode.c06 !== null ? (l - baseOf(mode.c06)) / mode.c06.k : 0;
    out.line = integ - l / c.leakOhm - i06;
  }
  return out;
}

/**
 * Each capacitor's trapezoidal identity against its committed state, from node voltages alone:
 * v(n+1) − v(n) − k·(i(n+1) + i(n)), with i(n+1) the current the rest of the network gives the
 * capacitor (its node's KCL with every capacitor open) and v(n+1) its voltage.
 */
export function independentTrapezoid(c: ElementsCircuit, layout: Layout, committed: CapState, drive: Drive, x: Float64Array, h: number): Partial<Record<"c08" | "c09" | "c10" | "c06", number>> {
  const net = independentKcl(c, layout, { kind: "rest" }, drive, x);
  const out: Partial<Record<"c08" | "c09" | "c10" | "c06", number>> = {};
  const { node } = layout;
  const a = drive.node === "splitter" ? drive.a : 0;
  const trap = (vNext: number, iNext: number, st: { v: number; i: number }, cap: number): number => vNext - st.v - (h / (2 * cap)) * (iNext + st.i);
  const at = (n: ElementsNode): number => {
    const v = net[n];
    if (v === undefined) throw new Error(`test: no network current at ${n}`);
    return v;
  };
  if (committed.c09 !== null) out.c09 = trap(a - get(x, node.anode1, "anode1"), -at("anode1"), committed.c09, c.c09);
  if (committed.c08 !== null) out.c08 = trap(-a - get(x, node.anode2, "anode2"), -at("anode2"), committed.c08, c.c08);
  if (node.tp66 !== null) {
    const i10 = at("tp66");
    out.c10 = trap(get(x, node.tp66, "tp66") - c.r37 * i10, i10, committed.c10, c.c10);
  }
  if (committed.c06 !== null) out.c06 = trap(get(x, node.line, "line"), at("line"), committed.c06, c.c06);
  return out;
}

export function maxAbs(r: Partial<Record<string, number>>): number {
  return Math.max(0, ...Object.values(r).map((v) => Math.abs(v ?? NaN)));
}

/** The zero-drive rest of the circuit, solved from the rail start and region 0. */
export function restSolve(c: ElementsCircuit, layout: Layout): Solution {
  const drive = zeroDrive(c);
  return solveElements(c, { kind: "rest" }, drive, { x: railStart(c, layout, drive), region: 0 }, "test rest", ELEMENTS_MAX_ITERATIONS);
}

export interface Snapshot {
  caps: CapState;
  start: { x: Float64Array; region: number };
}

/** A 1 kHz sine of the given peak: the splitter's a, or tp66 about 3.3 V. */
export function sineDrive(c: ElementsCircuit, peak: number): (n: number) => Drive {
  return (n) => {
    const s = peak * Math.sin(2 * Math.PI * 1000 * n * H);
    return c.topology.drive === "splitter" ? { node: "splitter", a: s } : { node: "tp66", volts: 3.3 + s };
  };
}

/** A run from rest, keeping every `every`-th committed state; check sees each accepted step. */
export function runDrive(
  c: ElementsCircuit, layout: Layout, samples: number, driveAt: (n: number) => Drive, every: number,
  check?: (mode: Mode, drive: Drive, s: Solution, caps: CapState) => void,
): Snapshot[] {
  const r = restSolve(c, layout);
  let caps = capsAtRest(layout, r.x);
  let start = { x: r.x, region: r.region };
  const out: Snapshot[] = [{ caps, start }];
  for (let n = 1; n <= samples; n++) {
    const drive = driveAt(n);
    const mode = stepMode(c, caps, H);
    const s = solveElements(c, mode, drive, start, `test sample ${n}`, ELEMENTS_MAX_ITERATIONS);
    check?.(mode, drive, s, caps);
    caps = advanceCaps(c, layout, mode, drive, s.x);
    start = { x: s.x, region: s.region };
    if (n % every === 0) out.push({ caps, start });
  }
  return out;
}

/**
 * A random point bounded so no exponential overflows: junctions in [-1, 0.8] V, anodes and tp67
 * in [3, 4] V, tp66 in [2, 4] V, tp65 and the line in [2, 3.5] V, the splitter drive in [-2, 2] V.
 */
export function randomCase(c: ElementsCircuit, layout: Layout, u: (lo: number, hi: number) => number, modeKind: "rest" | "step"): { x: Float64Array; drive: Drive; mode: Mode } {
  const x = new Float64Array(layout.size);
  const { node, junction } = layout;
  for (const [i, lo, hi] of [
    [node.anode1, 3.0, 4.0], [node.anode2, 3.0, 4.0], [node.tp67, 3.0, 4.0], [node.tp66, 2.0, 4.0], [node.tp65, 2.0, 3.5], [node.line, 2.0, 3.5],
    ...Object.values(junction).map((j) => [j, -1, 0.8] as const),
  ] as const) {
    if (i !== null) x[i] = u(lo, hi);
  }
  const drive: Drive = c.topology.drive === "splitter" ? { node: "splitter", a: u(-2, 2) } : { node: "tp66", volts: u(2.0, 4.0) };
  const comp = (cap: number, lo: number, hi: number): { k: number; v: number; i: number } => ({ k: H / (2 * cap), v: u(lo, hi), i: u(-1e-4, 1e-4) });
  const mode: Mode = modeKind === "rest" ? { kind: "rest" } : {
    kind: "step", c09: comp(c.c09, -6, -1), c08: comp(c.c08, -6, -1), c10: comp(c.c10, 2, 4), c06: comp(c.c06, 2, 3.5),
  };
  return { x, drive, mode };
}

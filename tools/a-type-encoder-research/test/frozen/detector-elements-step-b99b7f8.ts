// A frozen snapshot of detector-elements-step.ts at b99b7f8 (the elements step), before the elements detector's speed-up
// (the elements plan, operator decision 13 at the Task 7 gate), kept only as the reference for
// test/detector-elements-speedup.test.ts's side-by-side bit-identity diffs. Not model code: nothing
// in src/ imports it. Everything below the imports is a verbatim copy (git show
// b99b7f8:tools/a-type-encoder-research/src/detector-elements-step.ts); the test checks that. Its imports of the
// elements step, solve and rest point at the frozen copies beside it.
import type { ElementsCircuit } from "@/detector-elements-circuit";
import { elementsCurrents, type ElementsCurrents } from "@/detector-elements-currents";
import { ELEMENTS_MAX_ITERATIONS, solveElements, type Solution } from "./detector-elements-solve-b99b7f8";
import {
  baseOf, layoutFor, solutionResiduals, type Capacitor, type Companion, type Drive, type ElementsNode, type Layout, type Mode, type Region,
} from "@/detector-elements-system";
import type { DetectorRest } from "./detector-rest-b99b7f8";
import { qn09AtVbe } from "@/qn09";

/** One capacitor's committed voltage and current. */
export interface CapacitorState {
  v: number;
  i: number;
}

/** The committed state, absolute (header). */
export interface ElementsState {
  c08: CapacitorState | null;
  c09: CapacitorState | null;
  c10: CapacitorState;
  c06: CapacitorState | null;
  /** The last accepted solution: the next step's Newton start. */
  start: { x: Float64Array; region: Region };
}

/** One step's result: each node relative to its own rest (header), and the state to commit. */
export interface ElementsResult {
  tp67: number | null;
  tp66: number;
  tp65: number | null;
  line: number | null;
  anode1: number | null;
  anode2: number | null;
  iE: number | null;
  iB: number | null;
  qn09Active: boolean | null;
  currents: ElementsCurrents;
  kclResidualsA: Partial<Record<ElementsNode, number>>;
  capacitorResidualsV: Partial<Record<Capacitor, number>>;
  next: ElementsState;
}

function value(x: Float64Array, i: number | null, name: string): number {
  if (i === null) throw new Error(`detector elements step: ${name} is not an unknown`);
  const v = x[i];
  if (v === undefined) throw new Error(`detector elements step: no unknown ${i} (${name})`);
  return v;
}

function restValue(v: number | null, name: string, rest: DetectorRest): number {
  if (v === null) throw new Error(`detector elements step: the rest has no ${name} (band ${rest.band}, law ${rest.law})`);
  return v;
}

/** Every capacitor at its rest voltage with zero current; the rest's solution as the start. */
export function elementsRestState(rest: DetectorRest): ElementsState {
  const t = rest.topology;
  const bias = t.drive === "splitter" && t.rectifier === "two-diodes-bias-path";
  const elements = t.downstream === "elements";
  return {
    // The drive side's DC is 0, so each coupling capacitor holds −anode.
    c09: bias ? { v: -restValue(rest.volts.anode1, "anode1", rest), i: 0 } : null,
    c08: bias ? { v: -restValue(rest.volts.anode2, "anode2", rest), i: 0 } : null,
    // Rn37 carries no rest current, so Cn10 holds tp66.
    c10: { v: rest.volts.tp66, i: 0 },
    c06: elements ? { v: restValue(rest.volts.line, "line", rest), i: 0 } : null,
    start: { x: rest.x, region: rest.region },
  };
}

const layouts = new WeakMap<ElementsCircuit, Layout>();

function layoutOf(c: ElementsCircuit): Layout {
  const known = layouts.get(c);
  if (known !== undefined) return known;
  const layout = layoutFor(c);
  layouts.set(c, layout);
  return layout;
}

function where(c: ElementsCircuit): string {
  const t = c.topology;
  return `band ${c.band}, law ${c.law}, topology ${t.rectifier}/${t.downstream}/${t.drive}`;
}

/** The rest must be this circuit's, and the state's capacitors those the topology has. */
function check(c: ElementsCircuit, rest: DetectorRest, state: ElementsState, drive: Drive, h: number): void {
  const t = c.topology;
  const rt = rest.topology;
  if (rest.band !== c.band || rest.law !== c.law || rt.rectifier !== t.rectifier || rt.downstream !== t.downstream || rt.drive !== t.drive) {
    throw new Error(`detector elements step: the rest (band ${rest.band}, law ${rest.law}, ${rt.rectifier}/${rt.downstream}/${rt.drive}) is not this circuit's (${where(c)})`);
  }
  if (!(Number.isFinite(h) && h > 0)) throw new Error(`detector elements step: step size ${h} s is not positive and finite (${where(c)})`);
  if (drive.node !== t.drive) throw new Error(`detector elements step: drive "${drive.node}" given to a "${t.drive}"-driven circuit (${where(c)})`);
  const bias = t.drive === "splitter" && t.rectifier === "two-diodes-bias-path";
  const present = (name: string, s: CapacitorState | null, want: boolean): void => {
    if ((s !== null) !== want) throw new Error(`detector elements step: the state ${want ? "lacks" : "has"} ${name}, which this topology ${want ? "has" : "lacks"} (${where(c)})`);
  };
  present("Cn09", state.c09, bias);
  present("Cn08", state.c08, bias);
  present("Cn06", state.c06, t.downstream === "elements");
}

function companion(s: CapacitorState | null, cap: number, h: number): Companion | null {
  return s === null ? null : { k: h / (2 * cap), v: s.v, i: s.i };
}

/** The committed state after a capacitor's companion step to voltage v: i = (v − base)/k. */
function advanced(comp: Companion | null, v: number): CapacitorState | null {
  return comp === null ? null : { v, i: (v - baseOf(comp)) / comp.k };
}

function committedText(state: ElementsState): string {
  const cap = (name: string, s: CapacitorState | null): string => (s === null ? "" : `, ${name} v = ${s.v} V, i = ${s.i} A`);
  return `committed state:${cap("Cn09", state.c09)}${cap("Cn08", state.c08)}${cap("Cn10", state.c10)}${cap("Cn06", state.c06)}`;
}

/** One trapezoidal step from the committed state (header). Never mutates state. */
export function elementsStep(c: ElementsCircuit, rest: DetectorRest, state: ElementsState, drive: Drive, h: number): ElementsResult {
  check(c, rest, state, drive, h);
  const layout = layoutOf(c);
  const { node } = layout;
  const c10 = companion(state.c10, c.c10, h);
  if (c10 === null) throw new Error(`detector elements step: no Cn10 companion (${where(c)})`);
  const mode: Mode = { kind: "step", c08: companion(state.c08, c.c08, h), c09: companion(state.c09, c.c09, h), c10, c06: companion(state.c06, c.c06, h) };
  const solveDrive: Drive = drive.node === "tp66" ? { node: "tp66", volts: rest.volts.tp66 + drive.volts } : drive;
  let solved: Solution;
  try {
    solved = solveElements(c, mode, solveDrive, state.start, "detector elements step", ELEMENTS_MAX_ITERATIONS);
  } catch (e) {
    if (e instanceof Error) throw new Error(`${e.message}\n  ${committedText(state)}`);
    throw e;
  }
  const x = solved.x;
  const a = drive.node === "splitter" ? drive.a : 0;
  const q = solveDrive.node === "tp66" ? solveDrive.volts : value(x, node.tp66, "tp66");
  const anode1 = node.anode1 === null ? null : value(x, node.anode1, "anode1");
  const anode2 = node.anode2 === null ? null : value(x, node.anode2, "anode2");
  const p = node.tp67 === null ? null : value(x, node.tp67, "tp67");
  const t = node.tp65 === null ? null : value(x, node.tp65, "tp65");
  const l = node.line === null ? null : value(x, node.line, "line");
  const qn = t === null ? null : qn09AtVbe(c.qn09, q - t);
  const i10 = (q - baseOf(c10)) / (c.r37 + c10.k);
  const residuals = solutionResiduals(c, layout, mode, solveDrive, x);
  const two = c.topology.drive === "splitter" && c.topology.rectifier !== "single-source";
  const rel = (v: number | null, r: number | null, name: string): number | null => (v === null ? null : v - restValue(r, name, rest));
  return {
    tp67: rel(p, rest.volts.tp67, "tp67"),
    tp66: q - rest.volts.tp66,
    tp65: rel(t, rest.volts.tp65, "tp65"),
    line: rel(l, rest.volts.line, "line"),
    anode1: anode1 !== null ? rel(anode1, rest.volts.anode1, "anode1") : two ? a : null,
    anode2: anode2 !== null ? rel(anode2, rest.volts.anode2, "anode2") : two ? -a : null,
    iE: qn === null ? null : qn.iE,
    iB: qn === null ? null : qn.iB,
    qn09Active: qn === null ? null : qn.active,
    currents: elementsCurrents(c, layout, solveDrive, x),
    kclResidualsA: residuals.kclA,
    capacitorResidualsV: residuals.capacitorsV,
    next: {
      c09: anode1 === null ? null : advanced(mode.c09, a - anode1),
      c08: anode2 === null ? null : advanced(mode.c08, -a - anode2),
      c10: { v: baseOf(c10) + c10.k * i10, i: i10 },
      c06: l === null ? null : advanced(mode.c06, l),
      start: { x, region: solved.region },
    },
  };
}

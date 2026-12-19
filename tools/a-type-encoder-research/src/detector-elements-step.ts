// Sensitivity only: not scored, not adopted, not used to tune. One sample of the detector elements
// circuit (detector-elements-circuit.ts) by the trapezoidal rule: the elements step of the
// elements plan (Task 6; design 2026-12-14-a-type-encoder-detector-omissions-design.md §3).
//
// The step is solveElements in "step" mode (the joint Newton system over every node and junction,
// with the PWL region search, detector-elements-solve.ts), started from the committed state's
// last accepted solution. Each capacitor enters as its trapezoidal companion: its committed
// voltage and current with k = h/(2C) (the system forms base = v + k·i). The state is committed
// and absolute; the step never mutates it, and returns the state to commit (`next`) if the
// caller accepts the trial. A rejected trial therefore changes nothing (design §10).
//
// The step is also offered in parts, for the elements detector's trial loop: elementsTrial solves
// without the solve's on-return residual check, checkElementsTrial runs that check on the trial
// accepted, and elementsTrialLine, elementsTrialNodes, elementsTrialNext and elementsTrialResult
// compute exactly what elementsStep returns (elementsStep is elementsTrialResult of a checked
// trial).
//
// Frames (the plan's decision 3): the solve is in absolute volts; every node of the result is
// relative to its own solved rest (DetectorRest.volts), so each is 0 at rest. The splitter drive
// is signed (anode 1 takes +a through Cn09, anode 2 −a through Cn08); the drive "tp66" is relative
// to the rest's tp66, and the step adds it to the absolute rest. Qn09's currents are its law
// (qn09.ts) at the solved tp66 − tp65; it is active when that Vbe is above 0 (decision 5: the
// law's own boundary, so tp65 and the line are continuous across it).
//
// The state, per capacitor (absolute, committed):
//   - Cn09 and Cn08 (the bias path only): the drive side less the anode, +a − anode1 and
//     −a − anode2, and the current from the drive side into the anode;
//   - Cn10: its own voltage (tp66 less Rn37's drop) and current, through Rn37. Under drive "tp66"
//     Cn10 and Rn37 hang on the imposed tp66 and load nothing that is modelled; the state carries
//     their trapezoidal integration from the imposed tp66 all the same;
//   - Cn06 (downstream "elements"): the line, and its current.
//
// Absent quantities, by topology, as DetectorRest states them: the anodes are null in the single
// source, and the ideal sources' departures +a and −a in configuration 2; tp67 is null under drive
// "tp66"; tp65, the line and Qn09's currents are null under downstream "none".
//
// Omitted: as detector-elements-circuit.ts states.
import type { ElementsCircuit } from "@/detector-elements-circuit";
import { elementsCurrents, type ElementsCurrents } from "@/detector-elements-currents";
import { ELEMENTS_MAX_ITERATIONS, checkSolution, solveElements, solveElementsUnchecked, type Solution } from "@/detector-elements-solve";
import {
  baseOf, layoutFor, solutionResiduals, type Capacitor, type Companion, type Drive, type ElementsNode, type Layout, type Mode, type Region,
} from "@/detector-elements-system";
import type { DetectorRest } from "@/detector-rest";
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

/**
 * One trial of the step, solved but not yet turned into a result: the circuit, its rest, the
 * committed state it steps from, the drive as given and as solved (absolute under "tp66"), the
 * companions and the solution. elementsStep is elementsTrialResult of a checked trial.
 */
export interface ElementsTrial {
  c: ElementsCircuit;
  rest: DetectorRest;
  state: ElementsState;
  drive: Drive;
  solveDrive: Drive;
  mode: Mode & { kind: "step" };
  solved: Solution;
}

const LABEL = "detector elements step";

function withState(e: unknown, state: ElementsState): unknown {
  return e instanceof Error ? new Error(`${e.message}\n  ${committedText(state)}`) : e;
}

function solveTrial(c: ElementsCircuit, rest: DetectorRest, state: ElementsState, drive: Drive, h: number, checked: boolean): ElementsTrial {
  check(c, rest, state, drive, h);
  const c10 = companion(state.c10, c.c10, h);
  if (c10 === null) throw new Error(`detector elements step: no Cn10 companion (${where(c)})`);
  const mode: Mode & { kind: "step" } = { kind: "step", c08: companion(state.c08, c.c08, h), c09: companion(state.c09, c.c09, h), c10, c06: companion(state.c06, c.c06, h) };
  const solveDrive: Drive = drive.node === "tp66" ? { node: "tp66", volts: rest.volts.tp66 + drive.volts } : drive;
  let solved: Solution;
  try {
    solved = checked
      ? solveElements(c, mode, solveDrive, state.start, LABEL, ELEMENTS_MAX_ITERATIONS)
      : solveElementsUnchecked(c, mode, solveDrive, state.start, LABEL, ELEMENTS_MAX_ITERATIONS);
  } catch (e) {
    throw withState(e, state);
  }
  return { c, rest, state, drive, solveDrive, mode, solved };
}

/**
 * A trial of the step without the solve's on-return residual check (detector-elements-solve.ts,
 * solveElementsUnchecked), for the elements detector's rejected trials. Before a trial is
 * committed, checkElementsTrial runs that check; the trial's values are elementsStep's own.
 */
export function elementsTrial(c: ElementsCircuit, rest: DetectorRest, state: ElementsState, drive: Drive, h: number): ElementsTrial {
  return solveTrial(c, rest, state, drive, h, false);
}

/** The solve's on-return residual check of a trial (checkSolution), throwing as elementsStep would. */
export function checkElementsTrial(t: ElementsTrial): void {
  try {
    checkSolution(t.c, t.mode, t.solveDrive, t.state.start, LABEL, t.solved);
  } catch (e) {
    throw withState(e, t.state);
  }
}

/** A trial's line, relative to its rest (elementsStep's line). */
export function elementsTrialLine(t: ElementsTrial): number {
  const node = layoutOf(t.c).node;
  return value(t.solved.x, node.line, "line") - restValue(t.rest.volts.line, "line", t.rest);
}

/** A trial's nodes relative to their rests into out (elementsStep's tp67, tp66, tp65 and line). */
export function elementsTrialNodes(t: ElementsTrial, out: { tp67: number; tp66: number; tp65: number; line: number }): void {
  const node = layoutOf(t.c).node;
  const x = t.solved.x;
  const rest = t.rest;
  const q = t.solveDrive.node === "tp66" ? t.solveDrive.volts : value(x, node.tp66, "tp66");
  out.tp67 = value(x, node.tp67, "tp67") - restValue(rest.volts.tp67, "tp67", rest);
  out.tp66 = q - rest.volts.tp66;
  out.tp65 = value(x, node.tp65, "tp65") - restValue(rest.volts.tp65, "tp65", rest);
  out.line = value(x, node.line, "line") - restValue(rest.volts.line, "line", rest);
}

/** The state to commit if the trial is accepted (elementsStep's next). */
export function elementsTrialNext(t: ElementsTrial): ElementsState {
  const { c, mode, solved } = t;
  const { node } = layoutOf(c);
  const x = solved.x;
  const a = t.drive.node === "splitter" ? t.drive.a : 0;
  const q = t.solveDrive.node === "tp66" ? t.solveDrive.volts : value(x, node.tp66, "tp66");
  const anode1 = node.anode1 === null ? null : value(x, node.anode1, "anode1");
  const anode2 = node.anode2 === null ? null : value(x, node.anode2, "anode2");
  const l = node.line === null ? null : value(x, node.line, "line");
  const c10 = mode.c10;
  const i10 = (q - baseOf(c10)) / (c.r37 + c10.k);
  return {
    c09: anode1 === null ? null : advanced(mode.c09, a - anode1),
    c08: anode2 === null ? null : advanced(mode.c08, -a - anode2),
    c10: { v: baseOf(c10) + c10.k * i10, i: i10 },
    c06: l === null ? null : advanced(mode.c06, l),
    start: { x, region: solved.region },
  };
}

/** A trial's full result (elementsStep's). */
export function elementsTrialResult(t: ElementsTrial): ElementsResult {
  const { c, rest, mode, solveDrive, solved } = t;
  const layout = layoutOf(c);
  const { node } = layout;
  const x = solved.x;
  const a = t.drive.node === "splitter" ? t.drive.a : 0;
  const q = solveDrive.node === "tp66" ? solveDrive.volts : value(x, node.tp66, "tp66");
  const anode1 = node.anode1 === null ? null : value(x, node.anode1, "anode1");
  const anode2 = node.anode2 === null ? null : value(x, node.anode2, "anode2");
  const p = node.tp67 === null ? null : value(x, node.tp67, "tp67");
  const tt = node.tp65 === null ? null : value(x, node.tp65, "tp65");
  const l = node.line === null ? null : value(x, node.line, "line");
  const qn = tt === null ? null : qn09AtVbe(c.qn09, q - tt);
  const residuals = solutionResiduals(c, layout, mode, solveDrive, x);
  const two = c.topology.drive === "splitter" && c.topology.rectifier !== "single-source";
  const rel = (v: number | null, r: number | null, name: string): number | null => (v === null ? null : v - restValue(r, name, rest));
  return {
    tp67: rel(p, rest.volts.tp67, "tp67"),
    tp66: q - rest.volts.tp66,
    tp65: rel(tt, rest.volts.tp65, "tp65"),
    line: rel(l, rest.volts.line, "line"),
    anode1: anode1 !== null ? rel(anode1, rest.volts.anode1, "anode1") : two ? a : null,
    anode2: anode2 !== null ? rel(anode2, rest.volts.anode2, "anode2") : two ? -a : null,
    iE: qn === null ? null : qn.iE,
    iB: qn === null ? null : qn.iB,
    qn09Active: qn === null ? null : qn.active,
    currents: elementsCurrents(c, layout, solveDrive, x),
    kclResidualsA: residuals.kclA,
    capacitorResidualsV: residuals.capacitorsV,
    next: elementsTrialNext(t),
  };
}

/** One trapezoidal step from the committed state (header). Never mutates state. */
export function elementsStep(c: ElementsCircuit, rest: DetectorRest, state: ElementsState, drive: Drive, h: number): ElementsResult {
  return elementsTrialResult(solveTrial(c, rest, state, drive, h, true));
}

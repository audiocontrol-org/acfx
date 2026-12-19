// A frozen snapshot of detector-rest.ts at b99b7f8 (the rest solve), before the elements detector's speed-up
// (the elements plan, operator decision 13 at the Task 7 gate), kept only as the reference for
// test/detector-elements-speedup.test.ts's side-by-side bit-identity diffs. Not model code: nothing
// in src/ imports it. Everything below the imports is a verbatim copy (git show
// b99b7f8:tools/a-type-encoder-research/src/detector-rest.ts); the test checks that. Its imports of the
// elements step, solve and rest point at the frozen copies beside it.
import type { DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { CARD_ELEMENTS, elementsCircuit, type ElementsCircuit, type ElementsTopology } from "@/detector-elements-circuit";
import { elementsCurrents } from "@/detector-elements-currents";
import { ELEMENTS_MAX_ITERATIONS, solveElements } from "./detector-elements-solve-b99b7f8";
import { kclResidualsA, layoutFor, type Drive, type ElementsNode, type Layout, type Region } from "@/detector-elements-system";
import { qn09AtVbe } from "@/qn09";

export interface DetectorRest {
  band: Band;
  law: DiodeLaw;
  topology: ElementsTopology;
  /** Absolute volts at rest; null where the node is absent for the topology (header). */
  volts: { anode1: number | null; anode2: number | null; tp67: number | null; tp66: number; tp65: number | null; line: number | null };
  /** tp65 − line. */
  d0: number | null;
  iE0: number | null;
  iB0: number | null;
  vbe0: number | null;
  /** Rn34·I_Dn03 and Rn33·I_Dn02 (configuration 3 only). */
  anodeDrops: { anode1: number; anode2: number } | null;
  /** Each branch's rest current, 0 where absent (header). */
  currents: { rectifier1: number; rectifier2: number; pre: number; attack: number; release: number; leak: number };
  kclResidualsA: Partial<Record<ElementsNode, number>>;
  maxResidualA: number;
  /** The solution, which the step starts from. */
  x: Float64Array;
  region: Region;
}

function put(x: Float64Array, i: number | null, v: number): void {
  if (i !== null) x[i] = v;
}

function at(x: Float64Array, i: number | null): number | null {
  if (i === null) return null;
  const v = x[i];
  if (v === undefined) throw new Error(`detector rest: no unknown ${i}`);
  return v;
}

function need(v: number | null, name: string, c: ElementsCircuit): number {
  if (v === null) throw new Error(`detector rest: ${name} is not an unknown (band ${c.band}, law ${c.law}, ${c.topology.rectifier}/${c.topology.downstream}/${c.topology.drive})`);
  return v;
}

/** The fixed start from the rails (header), at zero drive. */
function restStart(c: ElementsCircuit, layout: Layout, tp66: number | null): Float64Array {
  const x = new Float64Array(layout.size);
  const { node, junction: j } = layout;
  const p = 3.4;
  const q = tp66 === null ? p : tp66;
  const t = q - 0.55;
  const l = t - 0.05;
  put(x, node.anode1, c.rail38);
  put(x, node.anode2, c.rail38);
  put(x, node.tp67, p);
  put(x, node.tp66, q);
  put(x, node.tp65, t);
  put(x, node.line, l);
  put(x, j.d1, c.rail38 - p);
  put(x, j.d2, c.rail38 - p);
  put(x, j.vj, 0.5 * (p - q));
  put(x, j.vbe, q - t);
  put(x, j.a1, 0.5 * (t - l));
  put(x, j.a2, 0.5 * (t - l));
  put(x, j.r, l - t);
  return x;
}

/**
 * The rest of the circuit at zero drive. tp66RestVolts is the imposed absolute tp66 for drive
 * "tp66" (the matching splitter-driven rest's), required there and refused (non-null) otherwise.
 */
export function detectorRest(c: ElementsCircuit, tp66RestVolts: number | null): DetectorRest {
  const t = c.topology;
  const where = `band ${c.band}, law ${c.law}, ${t.rectifier}/${t.downstream}/${t.drive}`;
  if (t.drive === "tp66" && !(tp66RestVolts !== null && Number.isFinite(tp66RestVolts))) {
    throw new Error(`detector rest: drive "tp66" needs a finite tp66RestVolts, got ${tp66RestVolts} (${where})`);
  }
  if (t.drive === "splitter" && tp66RestVolts !== null) throw new Error(`detector rest: tp66RestVolts is only for drive "tp66", got ${tp66RestVolts} (${where})`);
  const layout = layoutFor(c);
  const drive: Drive = t.drive === "tp66" && tp66RestVolts !== null ? { node: "tp66", volts: tp66RestVolts } : { node: "splitter", a: 0 };
  const s = solveElements(c, { kind: "rest" }, drive, { x: restStart(c, layout, tp66RestVolts), region: 0 }, "detector rest", ELEMENTS_MAX_ITERATIONS);
  const x = s.x;
  const { node } = layout;
  const anode1 = at(x, node.anode1);
  const anode2 = at(x, node.anode2);
  const tp67 = at(x, node.tp67);
  const tp66 = drive.node === "tp66" ? drive.volts : need(at(x, node.tp66), "tp66", c);
  const tp65 = at(x, node.tp65);
  const line = at(x, node.line);

  const currents = elementsCurrents(c, layout, drive, x);
  let qn: { d0: number; iE0: number; iB0: number; vbe0: number } | null = null;
  if (tp65 !== null && line !== null) {
    const vbe0 = tp66 - tp65;
    const p = qn09AtVbe(c.qn09, vbe0);
    qn = { d0: tp65 - line, iE0: p.iE, iB0: p.iB, vbe0 };
  }
  const kcl = kclResidualsA(c, layout, { kind: "rest" }, drive, x);
  const maxResidualA = Math.max(0, ...Object.values(kcl).map((v) => Math.abs(v ?? NaN)));
  return {
    band: c.band,
    law: c.law,
    topology: { ...t },
    volts: { anode1, anode2, tp67, tp66, tp65, line },
    d0: qn === null ? null : qn.d0,
    iE0: qn === null ? null : qn.iE0,
    iB0: qn === null ? null : qn.iB0,
    vbe0: qn === null ? null : qn.vbe0,
    anodeDrops: anode1 !== null && anode2 !== null ? { anode1: c.r34 * currents.rectifier1, anode2: c.r33 * currents.rectifier2 } : null,
    currents,
    kclResidualsA: kcl,
    maxResidualA,
    x,
    region: s.region,
  };
}

/**
 * The rest of the circuit for this band, law and topology. For drive "tp66" it first solves the
 * CARD_ELEMENTS rest of the same band and law, and imposes that rest's tp66.
 */
export function detectorRestFor(band: number, law: DiodeLaw, topology: ElementsTopology, baselineControlV: number): DetectorRest {
  const c = elementsCircuit(band, law, topology, baselineControlV);
  if (topology.drive === "splitter") return detectorRest(c, null);
  const card = detectorRest(elementsCircuit(band, law, CARD_ELEMENTS, baselineControlV), null);
  return detectorRest(c, card.volts.tp66);
}

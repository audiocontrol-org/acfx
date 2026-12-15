// Sensitivity only: not scored, not adopted, not used to tune. The detector's own rest: the DC
// operating point of the detector elements circuit (detector-elements-circuit.ts) at zero drive,
// with every capacitor open, per band, diode law and topology (design
// 2026-12-14-a-type-encoder-detector-omissions-design.md §3; the elements plan, Task 5). No rest
// quantity is taken from the card: both anodes, tp67, tp66, tp65, the line, Qn09's rest currents
// and Vbe, d₀ (tp65 − line) and the anode drops all come from this one solve, together.
//
// The solve is solveElements in "rest" mode (the elements' joint Newton system with its PWL region
// search), from a fixed start built from the rails: anodes at 3.8 V, tp67 at 3.4 V, tp66 = tp67
// (or the imposed tp66), tp65 = tp66 − 0.55 V, line = tp65 − 0.05 V, each junction at its share of
// its branch voltage; region 0 first, then every region in the solver's order. Under drive "tp66"
// the imposed tp66 is the tp66 of the matching splitter-driven rest (detectorRestFor solves the
// CARD_ELEMENTS rest of the same band and law for it).
//
// Absent quantities, by topology, and stated:
//   - the anodes and anodeDrops are null unless the rectifier is "two-diodes-bias-path" under the
//     splitter drive;
//   - tp67 is null under drive "tp66" (no rectifier or pre-integrator is modelled there);
//   - tp65, the line, d₀, I_E0, I_B0 and Vbe0 are null under downstream "none";
//   - an absent branch's current is 0: the rectifier and pre-integrator under drive "tp66"; the
//     attack, release and leak under downstream "none"; rectifier2 under the single source,
//     whose one branch is reported as rectifier1.
// Each current is its branch's own law at the solved node voltages (branchLawCurrent): rectifier1
// is Dn03's (anode 1) and rectifier2 Dn02's (anode 2); pre is the Dn04-Dn05 pair alone (not
// Rn36); attack is Dn06-Dn07, release Dn08, leak the line over leakOhm. Qn09's currents are its
// law (qn09.ts) at tp66 − tp65.
//
// Omitted: as detector-elements-circuit.ts states.
import type { DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { CARD_ELEMENTS, elementsCircuit, type ElementsCircuit, type ElementsTopology } from "@/detector-elements-circuit";
import { pwlLawCurrent } from "@/detector-elements-branch";
import { ELEMENTS_MAX_ITERATIONS, solveElements } from "@/detector-elements-solve";
import { branchLawCurrent, kclResidualsA, layoutFor, type Drive, type ElementsNode, type Layout, type Region } from "@/detector-elements-system";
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

  let rectifier1 = 0;
  let rectifier2 = 0;
  let pre = 0;
  if (tp67 !== null) {
    if (t.rectifier === "single-source") {
      rectifier1 = pwlLawCurrent(0, c.singleSource.r02, c.singleSource.restCathodeV - tp67);
    } else {
      const v1 = anode1 === null ? c.rail38 : anode1;
      const v2 = anode2 === null ? c.rail38 : anode2;
      rectifier1 = branchLawCurrent(c.rectifierDiode, v1 - tp67);
      rectifier2 = branchLawCurrent(c.rectifierDiode, v2 - tp67);
    }
    pre = branchLawCurrent(c.pre, tp67 - tp66);
  }
  let attack = 0;
  let release = 0;
  let leak = 0;
  let qn: { d0: number; iE0: number; iB0: number; vbe0: number } | null = null;
  if (tp65 !== null && line !== null) {
    attack = branchLawCurrent(c.attack, tp65 - line);
    release = branchLawCurrent(c.release, line - tp65);
    leak = line / c.leakOhm;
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
    anodeDrops: anode1 !== null && anode2 !== null ? { anode1: c.r34 * rectifier1, anode2: c.r33 * rectifier2 } : null,
    currents: { rectifier1, rectifier2, pre, attack, release, leak },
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

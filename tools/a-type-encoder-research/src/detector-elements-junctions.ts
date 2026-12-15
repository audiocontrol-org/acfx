// Sensitivity only: not scored, not adopted, not used to tune. The detector elements circuit's
// junction models (detector-elements-circuit.ts's BranchLaw), checked and taken from its laws:
// the rectifier junction, the Dn04-Dn05 pair (two identical junctions), the attack string (two)
// and the release (one), and a scratch point for Qn09, once per circuit, for
// detector-elements-system.ts. Omitted: as detector-elements-circuit.ts states.
import type { BranchLaw, ElementsCircuit } from "@/detector-elements-circuit";
import type { DiodeModel } from "@/diode";
import type { Qn09Point } from "@/qn09";

export function identicalPair(law: BranchLaw): DiodeModel {
  if (law.kind !== "junctions") throw new Error(`detector elements: the pre-integrator pair must be PWL or a string of junctions, got ${law.kind}`);
  const [m, other, ...rest] = law.models;
  if (m === undefined || other === undefined || rest.length > 0 || other.type !== m.type) {
    throw new Error(`detector elements: the pre-integrator needs two identical junctions, got ${law.models.map((j) => j.type).join("-")}`);
  }
  return m;
}

export function checkIntegratorLaws(attack: BranchLaw, release: BranchLaw): void {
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

/** The circuit's junction models, taken from its laws once, and a scratch point for Qn09. */
export interface Junctions {
  rect: DiodeModel | null;
  pre: DiodeModel | null;
  att1: DiodeModel | null;
  att2: DiodeModel | null;
  rsA: number;
  rel: DiodeModel | null;
  qn: Qn09Point;
}

const junctionsCache = new WeakMap<ElementsCircuit, Junctions>();

export function junctionsOf(c: ElementsCircuit): Junctions {
  const known = junctionsCache.get(c);
  if (known !== undefined) return known;
  const att = c.attack.kind === "junctions" ? attackModels(c.attack) : null;
  const j: Junctions = {
    rect: c.rectifierDiode.kind === "junction" ? rectifierModel(c.rectifierDiode) : null,
    pre: c.pre.kind === "junctions" ? identicalPair(c.pre) : null,
    att1: att === null ? null : att[0],
    att2: att === null ? null : att[1],
    rsA: att === null ? NaN : att[0].rs + att[1].rs,
    rel: c.release.kind === "junctions" ? releaseModel(c.release) : null,
    qn: { vbe: 0, iC: 0, iE: 0, iB: 0, gE: 0, gB: 0, active: false },
  };
  junctionsCache.set(c, j);
  return j;
}

export function model(m: DiodeModel | null, name: string): DiodeModel {
  if (m === null) throw new Error(`detector elements: ${name} has no junction law`);
  return m;
}

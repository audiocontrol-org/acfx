// Sensitivity only: not scored, not adopted, not used to tune. The detector with the four
// elements the detector-stages comparison sized from the card (design
// 2026-12-14-a-type-encoder-detector-omissions-design.md), described in absolute volts per band,
// diode law and topology. The rest solve and the elements step solve this one circuit.
//
// Modelled:
//   - the rectifier in one of three configurations (design §3.3): the single source (the block
//     model's |a| behind r_02, PWL only), two diodes on ideal anodes at 3.8 V ± a, or two diodes
//     on their own anodes, driven through Cn09 (+a) and Cn08 (−a), biased by Rn34 and Rn33 from
//     3.8 V; the cathodes meet at tp67, pulled to 3.2 V by Rn35;
//   - the pre-integrator: Rn36 bypassed by Dn04-Dn05, into Rn37 and Cn10 (tp66);
//   - Qn09 on the BC169 stand-in's law with its base current (qn09.ts), from tp66 into tp65, with
//     Rn38 to ground and Rn39 from 9.1 V (their Thevenin theveninEb behind rb);
//   - the integrator: Rn40 bypassed by Dn06-Dn07 (attack) and Dn08 (release), into Cn06 on the line;
//   - the control-line leak: Rn10 + Rn11 ∥ Rn12 from the line to ground.
// The diode laws are exactly the base variant's (the elements plan's base-variant law mapping):
// under "pwl" every diode is the block model's PWL tangent; under "exponential-rectifier" only
// the rectifier diodes are junctions (no RS, as detector-exp.ts); under "exponential-all" the
// pre-integrator pair and the integrator diodes are junctions too, each with its RS, as
// detector-exp-network.ts. Under the exponential laws the single source is the two-diode
// circuit, since detector-exp.ts already takes two diodes on ideal anodes (decision 6).
//
// Omitted, and stated: the splitter's source resistance (design §9), the coupling capacitor Cn07,
// Cn06's return through Qn06's emitter (taken as AC ground), and every Qn09 parameter qn09.ts
// lists as omitted.
import { cardValue } from "@/card-values";
import type { DiodeLaw } from "@/compressor-sim";
import { DIODE_REFERENCE_CURRENTS, isBand, type Band } from "@/detector";
import { rectifierRest } from "@/detector-amplifier";
import { diodePair, integratorDiodes } from "@/detector-exp-network";
import { detectorCircuit, type DetectorCircuit } from "@/detector-step";
import { diodeModel, pwlDiode, type DiodeModel } from "@/diode";
import { qn09Model, type Qn09Model } from "@/qn09";

export type RectifierConfig = "single-source" | "two-diodes" | "two-diodes-bias-path";
export const RECTIFIER_CONFIGS: readonly RectifierConfig[] = ["single-source", "two-diodes", "two-diodes-bias-path"];

/** "none": tp66 loads only Rn37/Cn10 (R2 isolated). "elements": Qn09 with base current, the integrator and the leak. */
export type Downstream = "none" | "elements";

/** "tp66" imposes tp66 as an ideal source (R3), with no rectifier or pre-integrator. */
export type DriveNode = "splitter" | "tp66";

export interface ElementsTopology {
  rectifier: RectifierConfig;
  downstream: Downstream;
  drive: DriveNode;
}

/** The new variants' topology. */
export const CARD_ELEMENTS: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "splitter" };

export type BranchLaw =
  | { kind: "pwl"; thresholdV: number; onOhm: number }
  /** One junction, no RS, as detector-exp.ts's rectifier. */
  | { kind: "junction"; model: DiodeModel }
  /** Junctions in series, each with its RS, as detector-exp-network.ts. */
  | { kind: "junctions"; models: readonly DiodeModel[] };

/** The detector with the elements, in absolute volts, ohms and farads. */
export interface ElementsCircuit {
  band: Band;
  law: DiodeLaw;
  topology: ElementsTopology;
  baselineControlV: number;
  rail38: number;
  rail32: number;
  /** rail_9v1·Rn38/(Rn38 + Rn39). */
  theveninEb: number;
  /** Rn38 ∥ Rn39. */
  rb: number;
  r33: number;
  r34: number;
  c08: number;
  c09: number;
  r35: number;
  r36: number;
  r37: number;
  c10: number;
  r40: number;
  c06: number;
  /** Rn10 + Rn11 ∥ Rn12: the control line's conductance to ground, as a resistance. */
  leakOhm: number;
  /** The PWL single source (decision 6): an ideal source at restCathodeV + |a| behind r02, sourcing only. */
  singleSource: { restCathodeV: number; r02: number };
  rectifierDiode: BranchLaw;
  pre: BranchLaw;
  attack: BranchLaw;
  release: BranchLaw;
  qn09: Qn09Model;
}

/** Under the exponential laws the single source is the two-diode circuit (decision 6). */
function effectiveTopology(law: DiodeLaw, topology: ElementsTopology): ElementsTopology {
  if (law !== "pwl" && topology.rectifier === "single-source") return { ...topology, rectifier: "two-diodes" };
  return { ...topology };
}

/** The four branch laws of the base variant with this diode law (the base-variant law mapping). */
function branchLaws(base: DetectorCircuit, law: DiodeLaw): Pick<ElementsCircuit, "rectifierDiode" | "pre" | "attack" | "release"> {
  const pre: BranchLaw = { kind: "pwl", thresholdV: base.preThreshold, onOhm: base.preOhm };
  const attack: BranchLaw = { kind: "pwl", thresholdV: base.attackThreshold, onOhm: base.attackOhm };
  const release: BranchLaw = { kind: "pwl", thresholdV: base.releaseThreshold, onOhm: base.releaseOhm };
  if (law === "pwl") {
    const rectThreshold = pwlDiode("1N914", DIODE_REFERENCE_CURRENTS.rectifier).thresholdV;
    return { rectifierDiode: { kind: "pwl", thresholdV: rectThreshold, onOhm: base.r02 }, pre, attack, release };
  }
  const rectifierDiode: BranchLaw = { kind: "junction", model: diodeModel("1N914") };
  if (law === "exponential-rectifier") return { rectifierDiode, pre, attack, release };
  const dio = integratorDiodes();
  return {
    rectifierDiode,
    pre: { kind: "junctions", models: diodePair("1N914", "1N914").junctions },
    attack: { kind: "junctions", models: dio.attack.junctions },
    release: { kind: "junctions", models: dio.release.junctions },
  };
}

export function elementsCircuit(bandNumber: number, law: DiodeLaw, topology: ElementsTopology, baselineControlV: number): ElementsCircuit {
  if (!isBand(bandNumber)) throw new Error(`detector elements: no CAT22 compressor band ${bandNumber}: bands are 1-4`);
  const band = bandNumber;
  const rv = (num: string): number => cardValue(`R${band}${num}`);
  const cv = (num: string): number => cardValue(`C${band}${num}`);
  const r38 = rv("38");
  const r39 = rv("39");
  const r11 = rv("11");
  const r12 = rv("12");
  const base = detectorCircuit(band, baselineControlV);
  return {
    band,
    law,
    topology: effectiveTopology(law, topology),
    baselineControlV,
    rail38: cardValue("rail_3v8"),
    rail32: cardValue("rail_3v2"),
    theveninEb: (cardValue("rail_9v1") * r38) / (r38 + r39),
    rb: (r38 * r39) / (r38 + r39),
    r33: rv("33"),
    r34: rv("34"),
    c08: cv("08"),
    c09: cv("09"),
    r35: rv("35"),
    r36: rv("36"),
    r37: rv("37"),
    c10: cv("10"),
    r40: rv("40"),
    c06: cv("06"),
    leakOhm: rv("10") + (r11 * r12) / (r11 + r12),
    singleSource: {
      restCathodeV: rectifierRest(band, DIODE_REFERENCE_CURRENTS.rectifier).restCathodeV,
      r02: base.r02,
    },
    ...branchLaws(base, law),
    qn09: qn09Model(),
  };
}

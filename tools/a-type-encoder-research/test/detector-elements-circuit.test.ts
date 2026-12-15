// The elements circuit: its passive values against the card values, and its branch laws against
// each base variant's own detector, built as createCompressor builds it (review Critical 1).
import { describe, expect, test } from "bun:test";
import { cardValue } from "@/card-values";
import type { DiodeLaw } from "@/compressor-sim";
import { DIODE_REFERENCE_CURRENTS, type Band } from "@/detector";
import { rectifierRest } from "@/detector-amplifier";
import { CARD_ELEMENTS, RECTIFIER_CONFIGS, elementsCircuit, type BranchLaw, type ElementsTopology } from "@/detector-elements-circuit";
import { diodePair, integratorDiodes } from "@/detector-exp-network";
import { detectorCircuit } from "@/detector-step";
import { diodeModel, pwlDiode } from "@/diode";
import { qn09Model } from "@/qn09";

const BANDS: readonly Band[] = [1, 2, 3, 4];
const LAWS: readonly DiodeLaw[] = ["pwl", "exponential-rectifier", "exponential-all"];
const baseline = (band: Band): number => (band <= 2 ? 2.981 : 2.954);

function pwlOf(b: BranchLaw): { thresholdV: number; onOhm: number } {
  if (b.kind !== "pwl") throw new Error(`expected a PWL branch, got ${b.kind}`);
  return { thresholdV: b.thresholdV, onOhm: b.onOhm };
}

describe("the detector elements circuit", () => {
  test("leakOhm is Rn10 + Rn11 ∥ Rn12 per band", () => {
    for (const band of BANDS) {
      const r10 = cardValue(`R${band}10`);
      const r11 = cardValue(`R${band}11`);
      const r12 = cardValue(`R${band}12`);
      const c = elementsCircuit(band, "pwl", CARD_ELEMENTS, baseline(band));
      expect(Math.abs(c.leakOhm - (r10 + (r11 * r12) / (r11 + r12)))).toBeLessThanOrEqual(1e-9);
    }
  });

  test("theveninEb and rb are the Rn38/Rn39 divider from rail_9v1", () => {
    for (const band of BANDS) {
      const r38 = cardValue(`R${band}38`);
      const r39 = cardValue(`R${band}39`);
      const c = elementsCircuit(band, "pwl", CARD_ELEMENTS, baseline(band));
      expect(Math.abs(c.theveninEb - (cardValue("rail_9v1") * r38) / (r38 + r39))).toBeLessThanOrEqual(1e-15);
      expect(Math.abs(c.rb - (r38 * r39) / (r38 + r39))).toBeLessThanOrEqual(1e-9);
    }
  });

  test("the passive values, rails and Qn09 are the band's card values", () => {
    for (const band of BANDS) {
      for (const law of LAWS) {
        const c = elementsCircuit(band, law, CARD_ELEMENTS, baseline(band));
        expect(c.band).toBe(band);
        expect(c.law).toBe(law);
        expect(c.baselineControlV).toBe(baseline(band));
        expect(c.rail38).toBe(cardValue("rail_3v8"));
        expect(c.rail32).toBe(cardValue("rail_3v2"));
        for (const [got, des] of [
          [c.r33, `R${band}33`], [c.r34, `R${band}34`], [c.c08, `C${band}08`], [c.c09, `C${band}09`],
          [c.r35, `R${band}35`], [c.r36, `R${band}36`], [c.r37, `R${band}37`], [c.c10, `C${band}10`],
          [c.r40, `R${band}40`], [c.c06, `C${band}06`],
        ] as const) {
          expect(got).toBe(cardValue(des));
        }
        expect(c.qn09).toEqual(qn09Model());
      }
    }
  });

  test("PWL branch laws equal detectorCircuit's thresholds and on-resistances", () => {
    for (const band of BANDS) {
      const base = detectorCircuit(band, baseline(band));
      const c = elementsCircuit(band, "pwl", CARD_ELEMENTS, baseline(band));
      expect(pwlOf(c.rectifierDiode)).toEqual({ thresholdV: rectifierRest(band, DIODE_REFERENCE_CURRENTS.rectifier).thresholdV, onOhm: base.r02 });
      expect(pwlOf(c.pre)).toEqual({ thresholdV: base.preThreshold, onOhm: base.preOhm });
      expect(pwlOf(c.attack)).toEqual({ thresholdV: base.attackThreshold, onOhm: base.attackOhm });
      expect(pwlOf(c.release)).toEqual({ thresholdV: base.releaseThreshold, onOhm: base.releaseOhm });
      expect(c.singleSource).toEqual({ restCathodeV: rectifierRest(band, DIODE_REFERENCE_CURRENTS.rectifier).restCathodeV, r02: base.r02 });
    }
  });

  test("exponential-rectifier keeps the PWL pre-integrator and integrator; only the rectifier diode is a junction", () => {
    for (const band of BANDS) {
      const base = detectorCircuit(band, baseline(band));
      const c = elementsCircuit(band, "exponential-rectifier", CARD_ELEMENTS, baseline(band));
      expect(c.rectifierDiode).toEqual({ kind: "junction", model: diodeModel("1N914") });
      expect(pwlOf(c.pre)).toEqual({ thresholdV: base.preThreshold, onOhm: base.preOhm });
      expect(pwlOf(c.attack)).toEqual({ thresholdV: base.attackThreshold, onOhm: base.attackOhm });
      expect(pwlOf(c.release)).toEqual({ thresholdV: base.releaseThreshold, onOhm: base.releaseOhm });
    }
  });

  test("exponential-all's pre is a 1N914 pair and its attack and release are integratorDiodes()'s junctions", () => {
    // The base's elements, built through the condition createCompressor uses.
    const law: DiodeLaw = "exponential-all";
    const prePair = law === "exponential-all" ? diodePair("1N914", "1N914") : null;
    const intDiodes = law === "exponential-all" ? integratorDiodes() : null;
    if (prePair === null || intDiodes === null) throw new Error("the exponential-all base builds its pair and integrator diodes");
    for (const band of BANDS) {
      const c = elementsCircuit(band, law, CARD_ELEMENTS, baseline(band));
      expect(c.rectifierDiode).toEqual({ kind: "junction", model: diodeModel("1N914") });
      expect(c.pre).toEqual({ kind: "junctions", models: prePair.junctions });
      expect(c.attack).toEqual({ kind: "junctions", models: intDiodes.attack.junctions });
      expect(c.release).toEqual({ kind: "junctions", models: intDiodes.release.junctions });
    }
  });

  test("single-source under an exponential law builds two-diodes; under PWL it stays single-source", () => {
    expect(RECTIFIER_CONFIGS).toEqual(["single-source", "two-diodes", "two-diodes-bias-path"]);
    for (const drive of ["splitter", "tp66"] as const) {
      const topology: ElementsTopology = { rectifier: "single-source", downstream: "elements", drive };
      expect(elementsCircuit(2, "pwl", topology, 2.981).topology).toEqual(topology);
      for (const law of ["exponential-rectifier", "exponential-all"] as const) {
        expect(elementsCircuit(2, law, topology, 2.981).topology).toEqual({ ...topology, rectifier: "two-diodes" });
      }
    }
    for (const law of LAWS) {
      for (const rectifier of ["two-diodes", "two-diodes-bias-path"] as const) {
        const topology: ElementsTopology = { rectifier, downstream: "none", drive: "splitter" };
        expect(elementsCircuit(3, law, topology, 2.954).topology).toEqual(topology);
      }
    }
    expect(CARD_ELEMENTS).toEqual({ rectifier: "two-diodes-bias-path", downstream: "elements", drive: "splitter" });
  });

  test("a band outside 1-4 throws, naming it", () => {
    expect(() => elementsCircuit(5, "pwl", CARD_ELEMENTS, 2.981)).toThrow(/band 5/);
    expect(() => elementsCircuit(0, "exponential-all", CARD_ELEMENTS, 2.981)).toThrow(/band 0/);
  });
});

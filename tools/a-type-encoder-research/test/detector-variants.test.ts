import { describe, expect, test } from "bun:test";
import { abs, mul } from "@/analog";
import { inputLowPass } from "@/band-filters";
import { bandFilter } from "@/block-sim";
import { baseVariantOf, controlVoltsAt, DETECTOR_VARIANTS, detectorStagesAt, GAIN_CORRECTION, REST_ONLY_CONTROLS } from "@/detector-variants";
import { amplifierGain, type Band } from "@/detector";
import { detectorElementsOf, detectorGainScaleOf, type DiodeLaw } from "@/compressor-sim";
import { branchLawCurrent } from "@/detector-elements-branch";
import { CARD_ELEMENTS, elementsCircuit, type BranchLaw, type ElementsCircuit } from "@/detector-elements-circuit";
import { diodePair, exponentialPreNetwork, integratorDiodes, type DiodePair, type PreNetwork } from "@/detector-exp-network";
import { detectorCircuit, type DetectorCircuit } from "@/detector-step";
import { DIODE_REFERENCE_CURRENTS } from "@/detector";
import { rectifierRest } from "@/detector-amplifier";
import { exponentialRectifier } from "@/detector-exp";
import { THERMAL_VOLTAGE, type DiodeModel } from "@/diode";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { digitalResponse } from "@/digital";
import { discretise } from "@/realisation";

const FS = 48000;

/** The ids of the six variants that existed before the detector elements. */
const EXISTING_IDS = [
  "block-model",
  "gain-corrected",
  "exponential-rectifier",
  "gain-corrected-exponential-rectifier",
  "exponential-all",
  "gain-corrected-exponential-all",
];

/**
 * Measured in Task 7 (2026-12-14): the stages-against-control test took 327 s over the twelve
 * variants, alone on this machine. Run times here vary about 3-4× with load (the elements plan,
 * decision 13), so the timeout allows about 3.7× the measurement.
 */
const TWELVE_VARIANTS_TIMEOUT_MS = 1_200_000;

/** A base variant's detector elements, built as createCompressor builds them (keyed on diodeLaw === "exponential-all"). */
interface BaseElements {
  pwl: DetectorCircuit;
  /** The PWL rectifier's threshold (its on-resistance is pwl.r02), or null under the exponential laws. */
  rectifierThreshold: number | null;
  /** The exponential rectifier's diode (detector-exp.ts), or null under PWL. */
  rectifierDiode: DiodeModel | null;
  preNetwork: PreNetwork | null;
  prePair: DiodePair | null;
  attack: DiodePair | null;
  release: DiodePair | null;
}

function baseElements(band: Band, baselineControlV: number, diodeLaw: DiodeLaw): BaseElements {
  const preNetwork = diodeLaw === "exponential-all" ? exponentialPreNetwork(diodePair("1N914", "1N914")) : null;
  const intDiodes = diodeLaw === "exponential-all" ? integratorDiodes() : null;
  const exponential = diodeLaw === "pwl" ? null : exponentialRectifier(band);
  return {
    pwl: detectorCircuit(band, baselineControlV),
    rectifierThreshold: exponential === null ? rectifierRest(band, DIODE_REFERENCE_CURRENTS.rectifier).thresholdV : null,
    rectifierDiode: exponential === null ? null : exponential.diode,
    preNetwork,
    prePair: diodeLaw === "exponential-all" ? diodePair("1N914", "1N914") : null,
    attack: intDiodes === null ? null : intDiodes.attack,
    release: intDiodes === null ? null : intDiodes.release,
  };
}

/** Branch voltages from −1 V to 1.2 V in 1 mV steps. */
const GRID: readonly number[] = Array.from({ length: 2201 }, (_, i) => -1 + i * 1e-3);

const close = (a: number, b: number): boolean => Math.abs(a - b) <= 1e-15 + 1e-12 * Math.abs(b);

/**
 * Every disagreement between a counterpart's branch laws and its base's own elements: kind, then
 * the current on GRID through branchLawCurrent. For the exponential pre-integrator, also against
 * the network's own current at a fixed Cn10 history, less Rn36's share.
 */
function lawMismatches(c: ElementsCircuit, base: BaseElements): string[] {
  const out: string[] = [];
  const pwlBranch = (name: string, law: BranchLaw, thr: number, ohm: number): void => {
    if (law.kind !== "pwl") {
      out.push(`${name}: kind ${law.kind}, the base's is pwl`);
      return;
    }
    if (law.thresholdV !== thr || law.onOhm !== ohm) out.push(`${name}: PWL ${law.thresholdV} V, ${law.onOhm} Ω; the base's ${thr} V, ${ohm} Ω`);
    for (const v of GRID) if (!close(branchLawCurrent(law, v), Math.max(0, (v - thr) / ohm))) out.push(`${name} at ${v} V`);
  };
  const pairBranch = (name: string, law: BranchLaw, pair: DiodePair): void => {
    if (law.kind !== "junctions") {
      out.push(`${name}: kind ${law.kind}, the base's is a junction string`);
      return;
    }
    for (const v of GRID) {
      const i = branchLawCurrent(law, v);
      if (close(i, pair.current(v))) continue;
      // DiodePair.current stops at its own 1e-13 V residual, about 1e-12 relative in forward
      // conduction (measured on the release diode, 0.65-0.86 V). There the counterpart's current
      // is checked against the base's own law in closed form, the pair's voltage(i), instead.
      if (Math.abs(pair.voltage(i) - v) <= 1e-15 + 1e-12 * Math.abs(v) && Math.abs(pair.voltage(i) - v) < Math.abs(pair.voltage(pair.current(v)) - v)) continue;
      out.push(`${name} at ${v} V`);
    }
  };
  const b = base.pwl;
  if (base.rectifierThreshold !== null) pwlBranch("rectifier", c.rectifierDiode, base.rectifierThreshold, b.r02);
  else if (base.rectifierDiode !== null) {
    const m = base.rectifierDiode;
    if (c.rectifierDiode.kind !== "junction") out.push(`rectifier: kind ${c.rectifierDiode.kind}, the base's is one junction`);
    else {
      // The base's law as detector-exp.ts writes it: IS·(e^(v/(N·V_T)) − 1), no RS.
      for (const v of GRID) if (!close(branchLawCurrent(c.rectifierDiode, v), m.is * (Math.exp(v / (m.n * THERMAL_VOLTAGE)) - 1))) out.push(`rectifier at ${v} V`);
    }
  }
  if (base.prePair === null) pwlBranch("pre", c.pre, b.preThreshold, b.preOhm);
  else pairBranch("pre", c.pre, base.prePair);
  if (base.attack === null) pwlBranch("attack", c.attack, b.attackThreshold, b.attackOhm);
  else pairBranch("attack", c.attack, base.attack);
  if (base.release === null) pwlBranch("release", c.release, b.releaseThreshold, b.releaseOhm);
  else pairBranch("release", c.release, base.release);
  if (base.preNetwork !== null && c.pre.kind === "junctions") {
    // The network at Cn10 history 0.1 V, k = h/(2·Cn10): its current less Rn36's at the pair's voltage x.
    const k = 1 / FS / (2 * b.c10);
    const historyV = 0.1;
    let compared = 0;
    for (let u = -2; u <= 2.4; u += 1e-3) {
      const p = historyV + u;
      const net = base.preNetwork(b, p, historyV, k);
      const x = p - historyV - (k + b.r37) * net.i;
      if (x < -1 || x > 1.2) continue;
      compared++;
      if (!close(branchLawCurrent(c.pre, x), net.i - x / b.r36)) out.push(`pre (network) at ${x} V`);
    }
    if (compared < 1000) out.push(`pre (network): only ${compared} grid points in range`);
  }
  return out;
}

describe("detector variants", () => {
  test("the twelve variants are fixed: the six existing ones, then each one's counterpart with the elements", () => {
    expect(DETECTOR_VARIANTS.map((v) => v.id)).toEqual([...EXISTING_IDS, ...EXISTING_IDS.map((id) => `${id}-with-elements`)]);
    const label = (id: string): string => DETECTOR_VARIANTS.find((v) => v.id === id)?.settledCacheLabel ?? "missing";
    expect(label("block-model")).toBe("settled");
    expect(label("gain-corrected")).toBe("settled-detector-corrected");
    expect(label("exponential-rectifier")).toBe("settled-exponential-rectifier");
    const scale = DETECTOR_VARIANTS.find((v) => v.id === "gain-corrected")?.options.detectorGainScale;
    expect(scale).toBe(10 ** (-0.97 / 20));
  });

  test("the new variants' cache labels and labels are as the plan names them, and every cache label is distinct", () => {
    const labels = (id: string): [string, string] => {
      const v = DETECTOR_VARIANTS.find((d) => d.id === id);
      if (v === undefined) throw new Error(`no variant ${id}`);
      return [v.settledCacheLabel, v.c6CacheLabel];
    };
    expect(labels("block-model-with-elements")).toEqual(["settled-block-model-with-elements", "c6-block-model-with-elements"]);
    expect(labels("gain-corrected-with-elements")).toEqual(["settled-gain-corrected-with-elements", "c6-gain-corrected-with-elements"]);
    expect(labels("exponential-rectifier-with-elements")).toEqual(["settled-exponential-rectifier-with-elements", "c6-exponential-rectifier-with-elements"]);
    expect(labels("gain-corrected-exponential-rectifier-with-elements")).toEqual(["settled-gain-exp-rectifier-with-elements", "c6-gain-exp-rectifier-with-elements"]);
    expect(labels("exponential-all-with-elements")).toEqual(["settled-exponential-all-with-elements", "c6-exponential-all-with-elements"]);
    expect(labels("gain-corrected-exponential-all-with-elements")).toEqual(["settled-gain-exp-all-with-elements", "c6-gain-exp-all-with-elements"]);
    const all = [...DETECTOR_VARIANTS, ...REST_ONLY_CONTROLS].flatMap((v) => [v.settledCacheLabel, v.c6CacheLabel]);
    expect(new Set(all).size).toBe(all.length);
    expect(all.length).toBe(36);
    for (const v of DETECTOR_VARIANTS.slice(6)) {
      const base = baseVariantOf(v.id);
      expect(v.label).toBe(`${base.label}, with the detector's omitted elements (control-line leak, Qn09 BC169 law with base current, two-anode rectifier with its bias path)`);
    }
  });

  test("each new variant's options are its base's plus detectorElements card", () => {
    for (const [i, id] of EXISTING_IDS.entries()) {
      const base = DETECTOR_VARIANTS[i];
      const counterpart = DETECTOR_VARIANTS[i + 6];
      if (base === undefined || counterpart === undefined) throw new Error(`no variant pair for ${id}`);
      expect(base.id).toBe(id);
      expect(counterpart.options).toEqual({ ...base.options, detectorElements: "card" });
      expect(detectorElementsOf(base.options)).toBe("none");
      expect(detectorElementsOf(counterpart.options)).toBe("card");
    }
  });

  test("the rest-only controls: one per base, its options plus detectorRestPlacement solved, not in DETECTOR_VARIANTS", () => {
    expect(REST_ONLY_CONTROLS.map((v) => v.id)).toEqual(EXISTING_IDS.map((id) => `${id}-rest-only`));
    for (const [i, control] of REST_ONLY_CONTROLS.entries()) {
      const base = DETECTOR_VARIANTS[i];
      if (base === undefined) throw new Error(`no base ${i}`);
      expect(control.options).toEqual({ ...base.options, detectorRestPlacement: "solved" });
      expect(control.settledCacheLabel.startsWith("settled-") && control.settledCacheLabel.endsWith("-rest-only")).toBe(true);
      expect(control.c6CacheLabel.startsWith("c6-") && control.c6CacheLabel.endsWith("-rest-only")).toBe(true);
      expect(DETECTOR_VARIANTS.some((v) => v.id === control.id)).toBe(false);
    }
  });

  test("baseVariantOf returns a counterpart's base, and throws for an unknown id or a base id", () => {
    for (const id of EXISTING_IDS) expect(baseVariantOf(`${id}-with-elements`).id).toBe(id);
    expect(() => baseVariantOf("block-model")).toThrow(/block-model/);
    expect(() => baseVariantOf("no-such-variant-with-elements")).toThrow(/no-such-variant-with-elements/);
    expect(() => baseVariantOf("block-model-rest-only")).toThrow(/block-model-rest-only/);
  });

  test("counterpart laws equal base laws: rectifier, pre, attack and release, kind and current on a grid through branchLawCurrent (Review Focus 11)", () => {
    const laws = loadGainLaws();
    for (const v of DETECTOR_VARIANTS.filter((d) => detectorElementsOf(d.options) === "card")) {
      const diodeLaw = v.options.diodeLaw ?? "pwl";
      for (const band of [1, 2, 3, 4] as const) {
        const baselineControlV = lawFor(laws, band).context.baselineControlV;
        const counterpart = elementsCircuit(band, diodeLaw, CARD_ELEMENTS, baselineControlV);
        expect(lawMismatches(counterpart, baseElements(band, baselineControlV, diodeLaw))).toEqual([]);
      }
    }
    // An exponential-rectifier counterpart with exponential integrator diodes fails it.
    const baselineControlV = lawFor(laws, 2).context.baselineControlV;
    const wrong: ElementsCircuit = {
      ...elementsCircuit(2, "exponential-rectifier", CARD_ELEMENTS, baselineControlV),
      attack: elementsCircuit(2, "exponential-all", CARD_ELEMENTS, baselineControlV).attack,
      release: elementsCircuit(2, "exponential-all", CARD_ELEMENTS, baselineControlV).release,
    };
    expect(lawMismatches(wrong, baseElements(2, baselineControlV, "exponential-rectifier")).length).toBeGreaterThan(0);
  }, 120_000);

  test("controlVoltsAt rises with level", () => {
    const low = controlVoltsAt({}, 1000, -60, FS);
    const high = controlVoltsAt({}, 1000, -40, FS);
    expect(low.length).toBe(4);
    expect(high.length).toBe(4);
    const band1 = (cs: typeof low): number => cs.find((c) => c.band === 1)?.meanVolts ?? NaN;
    expect(band1(high)).toBeGreaterThan(band1(low));
  });

  test("controlVoltsAt compressorInputRms matches the realised filters", () => {
    // The input low-pass and the band filter ahead of each compressor are linear and see no
    // feedback, so the compressor input is the pin-10 sine through the realised filters.
    const level = -40;
    const pin10Rms = 10 ** (level / 20);
    const lp = digitalResponse(discretise(inputLowPass(), FS), 1000, FS);
    const bands = controlVoltsAt({}, 1000, level, FS);
    expect(bands.map((b) => b.band)).toEqual([1, 2, 3, 4]);
    for (const b of bands) {
      const h = abs(mul(lp, digitalResponse(discretise(bandFilter(b.band), FS), 1000, FS)));
      const expectedDb = 20 * Math.log10(h * pin10Rms);
      expect(Math.abs(20 * Math.log10(b.compressorInputRms) - expectedDb)).toBeLessThan(0.01);
    }
  });

  test("detectorStagesAt's line agrees with controlVoltsAt to 1e-12 V, under all twelve variants", () => {
    const laws = loadGainLaws();
    for (const v of DETECTOR_VARIANTS) {
      const control = controlVoltsAt(v.options, 1000, -40, FS);
      const stages = detectorStagesAt(v.options, 1000, -40, FS);
      expect(stages.map((s) => s.band)).toEqual([1, 2, 3, 4]);
      for (const s of stages) {
        const c = control.find((x) => x.band === s.band);
        if (c === undefined) throw new Error(`no control for band ${s.band}`);
        const baseline = lawFor(laws, s.band).context.baselineControlV;
        expect(Math.abs(s.rises.line + baseline - c.meanVolts)).toBeLessThan(1e-12);
        expect(Math.abs(s.lastWindowChanges.line - c.lastWindowChangeVolts)).toBeLessThan(1e-12);
        // drive = gain·mix exactly in the model.
        const gain = amplifierGain(s.band) * detectorGainScaleOf(v.options);
        expect(Math.abs(s.driveRms / s.theveninMixRms - gain)).toBeLessThan(1e-9 * gain);
        expect(s.theveninMixRms).toBeGreaterThan(0);
      }
    }
  }, TWELVE_VARIANTS_TIMEOUT_MS);

  test("detectorStagesAt's stages rise in signal order at -40 dBV in band 2", () => {
    const b2 = detectorStagesAt({}, 1000, -40, FS).find((s) => s.band === 2);
    if (b2 === undefined) throw new Error("no band 2");
    expect(b2.rises.tp67).toBeGreaterThan(0.1);
    expect(b2.rises.tp66).toBeGreaterThan(0.1);
    expect(b2.rises.tp65).toBe(b2.rises.tp66);
    const nodes: readonly ("tp67" | "tp66" | "tp65" | "line")[] = ["tp67", "tp66", "tp65", "line"];
    for (const k of nodes) expect(Math.abs(b2.lastWindowChanges[k])).toBeLessThan(1e-3);
  }, 120_000);

  test("GAIN_CORRECTION is the gain-corrected variant's scale", () => {
    expect(DETECTOR_VARIANTS.find((v) => v.id === "gain-corrected")?.options.detectorGainScale).toBe(GAIN_CORRECTION);
    expect(detectorGainScaleOf({})).toBe(1);
    expect(detectorGainScaleOf({ detectorGainScale: GAIN_CORRECTION })).toBe(GAIN_CORRECTION);
  });
});

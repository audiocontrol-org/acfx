import { describe, expect, test } from "bun:test";
import { abs, mul } from "@/analog";
import { inputLowPass } from "@/band-filters";
import { bandFilter } from "@/block-sim";
import { controlVoltsAt, DETECTOR_VARIANTS, detectorStagesAt, GAIN_CORRECTION } from "@/detector-variants";
import { amplifierGain } from "@/detector";
import { detectorGainScaleOf } from "@/compressor-sim";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { digitalResponse } from "@/digital";
import { discretise } from "@/realisation";

const FS = 48000;

describe("detector variants", () => {
  test("the six variants are fixed", () => {
    expect(DETECTOR_VARIANTS.map((v) => v.id)).toEqual([
      "block-model",
      "gain-corrected",
      "exponential-rectifier",
      "gain-corrected-exponential-rectifier",
      "exponential-all",
      "gain-corrected-exponential-all",
    ]);
    const label = (id: string): string => DETECTOR_VARIANTS.find((v) => v.id === id)?.settledCacheLabel ?? "missing";
    expect(label("block-model")).toBe("settled");
    expect(label("gain-corrected")).toBe("settled-detector-corrected");
    expect(label("exponential-rectifier")).toBe("settled-exponential-rectifier");
    const scale = DETECTOR_VARIANTS.find((v) => v.id === "gain-corrected")?.options.detectorGainScale;
    expect(scale).toBe(10 ** (-0.97 / 20));
  });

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

  test("detectorStagesAt's line agrees with controlVoltsAt to 1e-12 V", () => {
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
  }, 600_000);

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

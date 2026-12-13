import { describe, expect, test } from "bun:test";
import { abs, mul } from "@/analog";
import { inputLowPass } from "@/band-filters";
import { bandFilter } from "@/block-sim";
import { controlVoltsAt, DETECTOR_VARIANTS } from "@/detector-variants";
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
});

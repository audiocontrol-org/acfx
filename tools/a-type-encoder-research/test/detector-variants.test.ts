import { describe, expect, test } from "bun:test";
import { controlVoltsAt, DETECTOR_VARIANTS } from "@/detector-variants";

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
    const low = controlVoltsAt({}, 1000, -60, 48000);
    const high = controlVoltsAt({}, 1000, -40, 48000);
    expect(low.length).toBe(4);
    expect(high.length).toBe(4);
    const band1 = (cs: typeof low): number => cs.find((c) => c.band === 1)?.meanVolts ?? NaN;
    expect(band1(high)).toBeGreaterThan(band1(low));
  });
});

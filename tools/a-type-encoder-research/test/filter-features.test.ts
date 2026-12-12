import { describe, expect, test } from "bun:test";
import { band1 } from "@/band-filters";
import { bandLimitOfFilter } from "@/band-limit";
import type { DigitalFilter } from "@/digital";
import { MAX_IN_BAND_Q, MIN_FEATURE_WIDTH_HZ, rootFeatures, sharpFeatures } from "@/filter-features";
import { acceptable, discretise, type Realisation } from "@/realisation";
import { DEFAULT_DESIGN } from "@/sos-design";

const FS = 44100;

/** A resonant pair: poles at radius r and frequency f, unit numerator. */
function resonance(r: number, f: number): DigitalFilter {
  const theta = (2 * Math.PI * f) / FS;
  return { b: [1], a: [1, -2 * r * Math.cos(theta), r * r] };
}

function asCandidate(filter: DigitalFilter): Realisation {
  const unity = { num: [1], den: [1] };
  return {
    filter,
    fitTopHz: 20500,
    looseMagnitudeDb: 3,
    extraSections: 2,
    filterShare: bandLimitOfFilter(unity, filter, FS, 0.1, 1),
    allowance: bandLimitOfFilter(unity, filter, FS, 0.5, 2),
    aboveBandExcessDb: 0,
    sharpFeatures: sharpFeatures(filter, FS),
  };
}

describe("feature screen", () => {
  test("a pole pair at the optimiser's radius bound in band (13485 Hz) is sharp, and the selection rejects it", () => {
    const filter = resonance(Math.sqrt(DEFAULT_DESIGN.maxA2), 13485);
    const sharp = sharpFeatures(filter, FS);
    expect(sharp.length).toBe(2);
    expect(sharp[0]?.kind).toBe("pole");
    expect(sharp[0]?.q).toBeGreaterThan(1000);
    expect(acceptable(asCandidate(filter))).toBe(false);
  });

  test("a zero pair near the unit circle in band is sharp", () => {
    const theta = (2 * Math.PI * 14600) / FS;
    const r = 1.009;
    const notch = { b: [1, -2 * r * Math.cos(theta), r * r], a: [1] };
    const sharp = sharpFeatures(notch, FS);
    expect(sharp.every((f) => f.kind === "zero" && f.q > MAX_IN_BAND_Q)).toBe(true);
    expect(sharp.length).toBe(2);
  });

  test("in band, a pole pair sharper than Q 5 but wider than 500 Hz (Q 12 at 17 kHz) is accepted", () => {
    const widthHz = 17000 / 12;
    const filter = resonance(1 - (widthHz * Math.PI) / FS, 17000);
    const features = rootFeatures(filter, FS);
    expect(features[0]?.q).toBeGreaterThan(MAX_IN_BAND_Q);
    expect(features[0]?.widthHz).toBeGreaterThan(MIN_FEATURE_WIDTH_HZ);
    expect(sharpFeatures(filter, FS).length).toBe(0);
  });

  test("a broad pole above 20 kHz is accepted; a narrow one is not", () => {
    expect(sharpFeatures(resonance(0.93, 21500), FS).length).toBe(0);
    const narrow = resonance(0.99, 21500);
    expect(rootFeatures(narrow, FS)[0]?.widthHz).toBeLessThan(MIN_FEATURE_WIDTH_HZ);
    expect(sharpFeatures(narrow, FS).length).toBe(2);
  });

  test("band 1's own poles (feature Q 0.53) pass, and its chosen realisation at 96 kHz has no sharp feature", () => {
    const filter = discretise(band1(), 96000);
    expect(sharpFeatures(filter, 96000).length).toBe(0);
    const poles = rootFeatures(filter, 96000).filter((f) => f.kind === "pole" && f.frequencyHz > 20 && f.frequencyHz < 200);
    expect(poles.length).toBeGreaterThan(0);
    for (const p of poles) expect(p.q).toBeLessThan(1);
  }, 120_000);
});

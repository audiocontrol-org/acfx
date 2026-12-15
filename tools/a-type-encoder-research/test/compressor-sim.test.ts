import { describe, expect, test } from "bun:test";
import { createCompressor, detectorElementsOf } from "@/compressor-sim";
import { DETECTOR_VARIANTS, type DetectorVariant } from "@/detector-variants";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { testSineVolts } from "@/settled-run";
import { BANDS } from "@/summation";
import { createCompressor as frozenCreateCompressor } from "./frozen/compressor-sim-41bb7ca";
import { createCompressor as frozen03ac4ecCreateCompressor } from "./frozen/compressor-sim-03ac4ec";

const FS = 48000;

/** Timeout for running every detector variant (exponential-all is the slow one). */
const VARIANTS_TIMEOUT_MS = 300_000;

/** The ids of the six variants that existed before the detector elements. */
const EXISTING_VARIANT_IDS = [
  "block-model",
  "gain-corrected",
  "exponential-rectifier",
  "gain-corrected-exponential-rectifier",
  "exponential-all",
  "gain-corrected-exponential-all",
];

/**
 * The variants without detector elements: the only ones a frozen compressor can run, since it
 * would ignore that option. Asserted to be exactly the six existing variants, by id.
 */
function existingVariants(): DetectorVariant[] {
  const existing = DETECTOR_VARIANTS.filter((v) => detectorElementsOf(v.options) === "none");
  expect(existing.map((v) => v.id)).toEqual(EXISTING_VARIANT_IDS);
  return existing;
}

describe("compressor", () => {
  test("existing outputs unchanged: step() and controlVolts() against the frozen 41bb7ca compressor", () => {
    // Side by side on the running machine, so the comparison does not depend on the platform's
    // libm. Each band's compressor is driven directly by a plain 1 kHz sine at its stimulus node
    // (no band filter), 0.05 s at -40 and -20 dBV, under every detector variant.
    const laws = loadGainLaws();
    const n = Math.round(0.05 * FS);
    for (const variant of existingVariants()) {
      for (const band of BANDS) {
        for (const levelDbv of [-40, -20]) {
          const law = lawFor(laws, band);
          const now = createCompressor(law, FS, variant.options);
          const before = frozenCreateCompressor(law, FS, variant.options);
          const x = testSineVolts(levelDbv, 1000, FS, 0, n);
          for (let i = 0; i < n; i++) {
            const xi = x[i] ?? NaN;
            expect(now.step(xi)).toBe(before.step(xi));
            expect(now.controlVolts()).toBe(before.controlVolts());
          }
          expect(now.stats).toEqual(before.stats);
        }
      }
    }
  }, VARIANTS_TIMEOUT_MS);

  test("existing variants unchanged against the frozen 03ac4ec compressor", () => {
    // Side by side on the running machine against the compressor frozen before the detector
    // elements, so the comparison does not depend on the platform's libm. Each band's compressor
    // is driven directly by a plain 1 kHz sine at its stimulus node, 0.05 s at -40 and -20 dBV,
    // under each existing variant: step(), controlVolts() and every lastSample() field every
    // sample, then restVolts() and stats.
    const laws = loadGainLaws();
    const n = Math.round(0.05 * FS);
    for (const variant of existingVariants()) {
      for (const band of BANDS) {
        for (const levelDbv of [-40, -20]) {
          const law = lawFor(laws, band);
          const now = createCompressor(law, FS, variant.options);
          const before = frozen03ac4ecCreateCompressor(law, FS, variant.options);
          const x = testSineVolts(levelDbv, 1000, FS, 0, n);
          for (let i = 0; i < n; i++) {
            const xi = x[i] ?? NaN;
            expect(now.step(xi)).toBe(before.step(xi));
            expect(now.controlVolts()).toBe(before.controlVolts());
            const a = now.lastSample();
            const b = before.lastSample();
            expect(a.mix).toBe(b.mix);
            expect(a.drive).toBe(b.drive);
            expect(a.tp67).toBe(b.tp67);
            expect(a.tp66).toBe(b.tp66);
            expect(a.tp65).toBe(b.tp65);
            expect(a.line).toBe(b.line);
          }
          // The fields compared above are every field of the frozen sample.
          expect(Object.keys(before.lastSample()).sort()).toEqual(["drive", "line", "mix", "tp65", "tp66", "tp67"]);
          expect(now.restVolts()).toBe(before.restVolts());
          expect(now.stats).toEqual(before.stats);
        }
      }
    }
  }, VARIANTS_TIMEOUT_MS);
});

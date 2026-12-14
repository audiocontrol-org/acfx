import { describe, expect, test } from "bun:test";
import { createCompressor } from "@/compressor-sim";
import { DETECTOR_VARIANTS } from "@/detector-variants";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { testSineVolts } from "@/settled-run";
import { BANDS } from "@/summation";
import { createCompressor as frozenCreateCompressor } from "./frozen/compressor-sim-41bb7ca";

const FS = 48000;

/** Timeout for running every detector variant (exponential-all is the slow one). */
const VARIANTS_TIMEOUT_MS = 300_000;

describe("compressor", () => {
  test("existing outputs unchanged: step() and controlVolts() against the frozen 41bb7ca compressor", () => {
    // Side by side on the running machine, so the comparison does not depend on the platform's
    // libm. Each band's compressor is driven directly by a plain 1 kHz sine at its stimulus node
    // (no band filter), 0.05 s at -40 and -20 dBV, under every detector variant.
    const laws = loadGainLaws();
    const n = Math.round(0.05 * FS);
    for (const variant of DETECTOR_VARIANTS) {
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
});

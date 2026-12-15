// The compressor with the detector's omitted elements (detectorElements "card"): the rest frame
// (the elements plan's decision 3; Review Focus 2) and the elements' residuals inside the
// compressor's loop solve (design §10; Review Focus 5).
import { describe, expect, test } from "bun:test";
import { createCompressor, detectorElementsOf } from "@/compressor-sim";
import { DETECTOR_VARIANTS, type DetectorVariant } from "@/detector-variants";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { testSineVolts } from "@/settled-run";
import { BANDS } from "@/summation";

const FS = 48000;

function elementsVariants(): DetectorVariant[] {
  const found = DETECTOR_VARIANTS.filter((v) => detectorElementsOf(v.options) === "card");
  expect(found.length).toBe(6);
  return found;
}

describe("the compressor with the detector elements", () => {
  test("zero signal holds every node at rest: lastSample() within 1 µV of 0, restVolts() 0, controlVolts() within 1 µV of baselineControlV", () => {
    const laws = loadGainLaws();
    const n = Math.round(0.2 * FS);
    for (const v of elementsVariants()) {
      for (const band of BANDS) {
        const law = lawFor(laws, band);
        const comp = createCompressor(law, FS, v.options);
        expect(comp.restVolts()).toBe(0);
        let worstNode = 0;
        let worstControl = 0;
        for (let i = 0; i < n; i++) {
          comp.step(0);
          const s = comp.lastSample();
          worstNode = Math.max(worstNode, Math.abs(s.tp67), Math.abs(s.tp66), Math.abs(s.tp65), Math.abs(s.line), Math.abs(s.mix), Math.abs(s.drive));
          worstControl = Math.max(worstControl, Math.abs(comp.controlVolts() - law.context.baselineControlV));
        }
        expect(worstNode).toBeLessThan(1e-6);
        expect(worstControl).toBeLessThan(1e-6);
      }
    }
  }, 600_000);

  test("KCL and capacitor residuals stay under their limits in the compressor (−30 dBV 1 kHz, 0.1 s, band 2)", () => {
    const law = lawFor(loadGainLaws(), 2);
    const n = Math.round(0.1 * FS);
    const x = testSineVolts(-30, 1000, FS, 0, n);
    for (const v of elementsVariants()) {
      let accepted = 0;
      let worstKcl = 0;
      let worstCap = 0;
      let kclNodes = 0;
      let capacitors = 0;
      let peakLine = 0;
      const comp = createCompressor(law, FS, v.options, {
        elements: (r) => {
          accepted++;
          const kcl = Object.values(r.kclResidualsA);
          const cap = Object.values(r.capacitorResidualsV);
          kclNodes = Math.max(kclNodes, kcl.length);
          capacitors = Math.max(capacitors, cap.length);
          for (const k of kcl) worstKcl = Math.max(worstKcl, Math.abs(k ?? NaN));
          for (const c of cap) worstCap = Math.max(worstCap, Math.abs(c ?? NaN));
          peakLine = Math.max(peakLine, r.line ?? NaN);
        },
      });
      for (let i = 0; i < n; i++) comp.step(x[i] ?? NaN);
      expect(accepted).toBe(n);
      // Both anodes, tp67, tp66, tp65 and the line; Cn08, Cn09, Cn10 and Cn06.
      expect(kclNodes).toBe(6);
      expect(capacitors).toBe(4);
      expect(worstKcl).toBeLessThan(1e-12);
      expect(worstCap).toBeLessThan(1e-12);
      // The run reaches the detector.
      expect(peakLine).toBeGreaterThan(1e-3);
    }
  }, 600_000);
});

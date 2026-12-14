import { describe, expect, test } from "bun:test";
import { createCompressor, type CompressorOptions } from "@/compressor-sim";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import type { Band } from "@/detector";
import { createCompressor as frozenCreateCompressor } from "./frozen/compressor-sim-8e170db";

const FS = 48000;
const laws = loadGainLaws();

function sineSample(dbv: number, i: number): number {
  return Math.SQRT2 * 10 ** (dbv / 20) * Math.sin((2 * Math.PI * 1000 * i) / FS);
}

describe("compressor diode law", () => {
  test('diodeLaw "exponential-rectifier" equals the pre-refactor rectifier path sample for sample', () => {
    const c = createCompressor(lawFor(laws, 3), FS, { diodeLaw: "exponential-rectifier" });
    const before = frozenCreateCompressor(lawFor(laws, 3), FS, { rectifier: "exponential" });
    for (let i = 0; i < 4800; i++) {
      const x = sineSample(-40, i);
      expect(c.step(x)).toBe(before.step(x));
      expect(c.controlVolts()).toBe(before.controlVolts());
    }
  });

  test("every diode law holds the control voltage at baseline with zero input", () => {
    const lawNames: NonNullable<CompressorOptions["diodeLaw"]>[] = ["pwl", "exponential-rectifier", "exponential-all"];
    for (const diodeLaw of lawNames) {
      for (const band of [1, 4] as const satisfies readonly Band[]) {
        const law = lawFor(laws, band);
        const c = createCompressor(law, FS, { diodeLaw });
        for (let i = 0; i < 4800; i++) {
          c.step(0);
          expect(Math.abs(c.controlVolts() - law.context.baselineControlV)).toBeLessThan(1e-12);
        }
      }
    }
  });

  test("exponential-all compresses: the control voltage rises at -40 dBV", () => {
    const law = lawFor(laws, 1);
    const c = createCompressor(law, FS, { diodeLaw: "exponential-all" });
    for (let i = 0; i < FS / 2; i++) c.step(sineSample(-40, i));
    expect(c.controlVolts() - law.context.baselineControlV).toBeGreaterThan(1e-3);
  });
});

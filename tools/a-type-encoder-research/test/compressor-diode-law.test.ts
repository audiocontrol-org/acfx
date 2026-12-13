import { describe, expect, test } from "bun:test";
import { readFileSync } from "node:fs";
import { createCompressor, type CompressorOptions } from "@/compressor-sim";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import type { Band } from "@/detector";

const FS = 48000;
const laws = loadGainLaws();

interface Reference {
  outputs: number[];
  control: number[];
}

function sineSample(dbv: number, i: number): number {
  return Math.SQRT2 * 10 ** (dbv / 20) * Math.sin((2 * Math.PI * 1000 * i) / FS);
}

describe("compressor diode law", () => {
  test('diodeLaw "exponential-rectifier" equals the pre-refactor rectifier path sample for sample', () => {
    const ref: Reference = JSON.parse(readFileSync(new URL("./data/exponential-rectifier-reference.json", import.meta.url), "utf8"));
    const c = createCompressor(lawFor(laws, 3), FS, { diodeLaw: "exponential-rectifier" });
    expect(ref.outputs.length).toBe(4800);
    for (let i = 0; i < 4800; i++) {
      expect(c.step(sineSample(-40, i))).toBe(ref.outputs[i] ?? NaN);
      expect(c.controlVolts()).toBe(ref.control[i] ?? NaN);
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

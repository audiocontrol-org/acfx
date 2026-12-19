import { describe, expect, test } from "bun:test";
import { cardValue } from "@/card-values";
import { detectorCircuit } from "@/detector-step";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState } from "@/detector-exp";
import { diodeCurrent } from "@/diode";

const H = 1 / 48000;

describe("exponential rectifier (sensitivity)", () => {
  test("the rest point balances the diodes against Rn35 at a sub-µA current", () => {
    for (const band of [1, 3] as const) {
      const r = exponentialRectifier(band);
      const i = 2 * diodeCurrent(r.diode, r.anodeBiasV);
      expect(Math.abs(i - (r.restCathodeV - cardValue("rail_3v2")) / cardValue(`R${band}35`))).toBeLessThan(1e-15);
      expect(r.restCurrentA).toBeGreaterThan(1e-7);
      expect(r.restCurrentA).toBeLessThan(2e-6);
    }
  });

  test("zero drive leaves the rest state unchanged", () => {
    const r = exponentialRectifier(1);
    const c = exponentialCircuit(detectorCircuit(1, 2.981), r);
    const out = exponentialPreIntegratorStep(c, r, exponentialRestState(), 0, H);
    expect(Math.abs(out.v10)).toBeLessThan(1e-12);
    expect(Math.abs(out.tp66)).toBeLessThan(1e-12);
  });

  test("the pre-integrator output rises monotonically and continuously with drive", () => {
    const r = exponentialRectifier(3);
    const c = exponentialCircuit(detectorCircuit(3, 2.954), r);
    let last = -Infinity;
    for (let s = 0; s <= 15; s += 0.01) {
      const out = exponentialPreIntegratorStep(c, r, exponentialRestState(), s, H);
      if (Number.isFinite(last)) {
        expect(out.tp66).toBeGreaterThanOrEqual(last - 1e-12);
        // tp66 follows the drive with a slope of at most 1: no jump larger than the 0.01 V step.
        expect(out.tp66 - last).toBeLessThanOrEqual(0.01 + 1e-12);
      }
      last = out.tp66;
    }
  });
});

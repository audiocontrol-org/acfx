import { describe, expect, test } from "bun:test";
import { cardValue } from "@/card-values";
import { BANDS, amplifierGain } from "@/detector";
import { amplifierOperatingPoint, couplingCorners, finiteAmplifierGain, rectifierRest } from "@/detector-amplifier";

describe("detector amplifier corrections (Estimated)", () => {
  test("Qn07's collector sits at Vbe·(1 + Rn28/Rn27)", () => {
    const op = amplifierOperatingPoint(1, 0.65);
    expect(op.collectorV).toBeCloseTo(0.65 * (1 + cardValue("R128") / cardValue("R127")), 12);
    expect(op.collectorCurrentA).toBeGreaterThan(5e-4);
    expect(op.collectorCurrentA).toBeLessThan(2e-3);
  });

  test("the finite-gain stage falls short of the ideal Rn28/(Rn25 || Rn26), by less than 2 dB", () => {
    for (const band of BANDS) {
      const ratioDb = 20 * Math.log10(finiteAmplifierGain(band) / amplifierGain(band));
      expect(ratioDb).toBeLessThan(0);
      expect(ratioDb).toBeGreaterThan(-2);
    }
  });

  test("the coupling corners are below 20 Hz", () => {
    for (const band of BANDS) {
      const k = couplingCorners(band);
      for (const f of [k.c07Hz, k.c08Hz, k.c09Hz]) {
        expect(f).toBeGreaterThan(0);
        expect(f).toBeLessThan(20);
      }
    }
  });

  test("the 0.6 V rail difference removes the rectifier dead zone at 0.1 mA, not at 10 mA", () => {
    const at01 = rectifierRest(1, 1e-4);
    expect(at01.biasV).toBeCloseTo(0.6, 12);
    expect(at01.deadZoneV).toBe(0);
    expect(at01.restCathodeV).toBeGreaterThan(3.2);
    expect(at01.restCathodeV).toBeLessThan(3.8 - at01.thresholdV);
    expect(rectifierRest(1, 1e-2).deadZoneV).toBeGreaterThan(0);
  });
});

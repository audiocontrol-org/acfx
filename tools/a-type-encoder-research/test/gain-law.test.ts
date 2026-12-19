import { describe, expect, test } from "bun:test";
import { fitGainLaw, gainDb, gainLawFromParameters, type GainStageContext } from "@/gain-law";
import type { GainStageSweep, SweepPoint } from "@/gain-stage-data";

// The band 1 context as the range file records it at the baseline (gain-stage-range.json):
// control 2.980983 V, Vgs -3.48856 V (Qn01) and -3.49020 V (Qn02), 1 kHz gain 18.77368 dB.
const CONTEXT: GainStageContext = {
  band: 1,
  baselineControlV: 2.980982811073033,
  baselineVgs: { qn01: -3.4885558871987663, qn02: -3.4901970058886005 },
  baselineGainDb1k: 18.7736763760329,
};

function syntheticSweep(r0Ohm: number, pinchOffV: number): GainStageSweep {
  const law = gainLawFromParameters(CONTEXT, r0Ohm, pinchOffV);
  const points: SweepPoint[] = [];
  for (let k = 0; k < 28; k++) {
    const controlVolts = CONTEXT.baselineControlV + 0.05 * k;
    for (let inputDbv = -60; inputDbv <= -30; inputDbv += 5) {
      const g = gainDb(law, controlVolts, inputDbv, 1000);
      points.push({
        band: 1,
        frequencyHz: 1000,
        controlVolts,
        inputDbv,
        gainDb: g,
        attenuationDb: CONTEXT.baselineGainDb1k - g,
        baselineGainDb: CONTEXT.baselineGainDb1k,
        settled: true,
        limiterActive: false,
        limiterAbsoluteActive: false,
      });
    }
  }
  return { points, contexts: [CONTEXT] };
}

describe("gain law", () => {
  test("fit recovers known parameters", () => {
    const fit = fitGainLaw(syntheticSweep(2000, -3), 1);
    expect(Math.abs(fit.r0Ohm / 2000 - 1)).toBeLessThan(0.01);
    expect(Math.abs(fit.pinchOffV / -3 - 1)).toBeLessThan(0.01);
    expect(fit.residualDb.max).toBeLessThan(1e-3);
  }, 30_000); // about 5 s on a loaded desktop: bun's 5 s default fails it under load

  test("limiter-flagged points are excluded and counted", () => {
    const sweep = syntheticSweep(2000, -3);
    const flagged = sweep.points.map((p, i) => ({
      ...p,
      limiterActive: i % 50 === 0,
      limiterAbsoluteActive: i % 50 === 0 || i % 50 === 1,
      gainDb: i % 50 < 2 ? p.gainDb - 3 : p.gainDb,
    }));
    const fit = fitGainLaw({ points: flagged, contexts: sweep.contexts }, 1);
    expect(fit.excluded.limiterActive).toBe(Math.ceil(flagged.length / 50));
    expect(fit.excluded.absoluteOnly).toBeGreaterThan(0);
    expect(fit.residualDb.max).toBeLessThan(1e-3);
  });

  test("the baseline control voltage gives the baseline gain at low level", () => {
    const law = gainLawFromParameters(CONTEXT, 1000, -3);
    expect(gainDb(law, CONTEXT.baselineControlV, -80, 1000)).toBeCloseTo(CONTEXT.baselineGainDb1k, 4);
  });

  test("a sweep without the band throws", () => {
    expect(() => fitGainLaw(syntheticSweep(2000, -3), 2)).toThrow();
  });
});

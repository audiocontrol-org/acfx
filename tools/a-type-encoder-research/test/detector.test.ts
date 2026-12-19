import { describe, expect, test } from "bun:test";
import { cardValue } from "@/card-values";
import {
  BANDS,
  amplifierGain,
  detectorBand,
  detectorChain,
  detectorTimeConstants,
  detectorWeights,
  splitterGains,
} from "@/detector";
import { diodeCurrent, diodeModel, pwlDiode } from "@/diode";
import { bilinear } from "@/bilinear";
import { runInstantaneousLoop, testSignal } from "@/loop-solver";
import { idealLimiterLoopGain, loopResolutionBound, loopResolutionErrorDb } from "@/detector-loop";

const par = (a: number, b: number): number => (a * b) / (a + b);

function relClose(actual: number, expected: number, tol: number): void {
  expect(Math.abs(actual - expected) / Math.abs(expected)).toBeLessThan(tol);
}

describe("detector record", () => {
  test("band 1 and band 3 integrator time constants differ by the Cn06 ratio", () => {
    expect(cardValue("C106") / cardValue("C306")).toBeCloseTo(2.2, 12);
    expect(cardValue("R140")).toBe(cardValue("R340"));
    const ratio = detectorTimeConstants(1).integratorSlowSeconds / detectorTimeConstants(3).integratorSlowSeconds;
    relClose(ratio, cardValue("C106") / cardValue("C306"), 1e-12);
    relClose(detectorTimeConstants(1).integratorSlowSeconds, cardValue("R140") * cardValue("C106"), 1e-12);
  });

  test("input and output weights sum to 1 for each band", () => {
    for (const band of BANDS) {
      const r = detectorBand(band);
      expect(r.band).toBe(band);
      expect(Math.abs(r.inputWeight + r.outputWeight - 1)).toBeLessThan(1e-12);
      const r25 = cardValue(`R${band}25`);
      const r26 = cardValue(`R${band}26`);
      relClose(r.inputWeight, r25 / (r25 + r26), 1e-12);
      relClose(r.outputWeight, r26 / (r25 + r26), 1e-12);
      relClose(detectorWeights(band).sourceOhm, par(r25, r26), 1e-12);
    }
  });

  test("the amplifier gain is Rn28 over Rn25 || Rn26, and the phase splitter is symmetric", () => {
    for (const band of BANDS) {
      const expected = cardValue(`R${band}28`) / par(cardValue(`R${band}25`), cardValue(`R${band}26`));
      relClose(amplifierGain(band), expected, 1e-12);
      relClose(detectorBand(band).amplifierGain, expected, 1e-12);
      const s = splitterGains(band);
      relClose(s.emitter, 1, 1e-12);
      relClose(s.collector, s.emitter, 1e-12);
    }
  });

  test("release is the pre-integrator decay through Rn35 plus the Rn40·Cn06 integrator", () => {
    for (const band of BANDS) {
      const c10 = cardValue(`C${band}10`);
      const pre = (cardValue(`R${band}35`) + cardValue(`R${band}36`) + cardValue(`R${band}37`)) * c10;
      const int = cardValue(`R${band}40`) * cardValue(`C${band}06`);
      relClose(detectorBand(band).releaseSeconds, pre + int, 1e-12);
    }
  });

  test("attack is far shorter than release, and both are shorter in bands 3 and 4", () => {
    for (const band of BANDS) {
      const r = detectorBand(band);
      expect(r.attackSeconds).toBeGreaterThan(0);
      expect(r.attackSeconds * 10).toBeLessThan(r.releaseSeconds);
      expect(r.evidence).toContain("Estimated");
      expect(r.evidence).toContain(`C${band}06`);
    }
    expect(detectorBand(3).attackSeconds).toBeLessThan(detectorBand(1).attackSeconds);
    expect(detectorBand(3).releaseSeconds).toBeLessThan(detectorBand(1).releaseSeconds);
  });

  test("the fast attack time constant is Rn40 || (r(Dn06) + r(Dn07)) times Cn06", () => {
    const t = detectorTimeConstants(1);
    const r = t.diodes.integratorAttack.onResistanceOhm;
    relClose(t.integratorFastAttackSeconds, par(cardValue("R140"), r) * cardValue("C106"), 1e-12);
  });

  test("an unknown band throws", () => {
    expect(() => detectorBand(5)).toThrow(/band/);
  });
});

describe("piecewise-linear diodes (Estimated)", () => {
  test("the PWL tangent passes through the exponential model at the reference current", () => {
    for (const type of ["1N914", "SFD108"] as const) {
      for (const i of [1e-5, 1e-4, 1e-3]) {
        const d = pwlDiode(type, i);
        const v = d.thresholdV + d.onResistanceOhm * i;
        const m = diodeModel(type);
        const vj = v - m.rs * i;
        relClose(diodeCurrent(m, vj), i, 1e-9);
        expect(d.evidenceClass).toBe("Estimated");
      }
    }
  });

  test("the 1N914 drop at 1 mA is about 0.61 V and the SFD108 drop is lower", () => {
    const si = pwlDiode("1N914", 1e-3);
    const ge = pwlDiode("SFD108", 1e-3);
    expect(si.thresholdV + si.onResistanceOhm * 1e-3).toBeCloseTo(0.609, 2);
    expect(ge.thresholdV).toBeLessThan(si.thresholdV);
  });

  test("a non-positive reference current throws", () => {
    expect(() => pwlDiode("1N914", 0)).toThrow(/current/);
  });
});

describe("loop resolution", () => {
  const chainFast = detectorChain(3, "fast-attack");
  const chainSlow = detectorChain(1, "slow");

  test("the loop-resolution error bound is finite and reported in dB", () => {
    const c = { loopGain: 1, chain: chainFast, sampleRateHz: 48000 };
    const inst = loopResolutionErrorDb("instantaneous", c);
    const delayed = loopResolutionErrorDb("one-sample-delay", c);
    expect(Number.isFinite(inst)).toBe(true);
    expect(Number.isFinite(delayed)).toBe(true);
    expect(inst).toBeGreaterThanOrEqual(0);
    expect(delayed).toBeGreaterThanOrEqual(0);
    // a dB figure: the bound is -20·log10(1 - e) for the reported relative error e
    const b = loopResolutionBound("instantaneous", c);
    expect(b.errorDb).toBeCloseTo(-20 * Math.log10(1 - b.relativeError), 12);
    // the resolution part: measured for the solve (rounding only), large for the delay
    const d = loopResolutionBound("one-sample-delay", c);
    expect(b.resolutionRelativeError).toBeLessThan(1e-10);
    expect(d.resolutionRelativeError).toBeGreaterThan(1e-3);
    expect(d.resolutionErrorDb).toBeGreaterThan(b.resolutionErrorDb);
    // the discretisation part is common to both methods
    expect(d.discretisationRelativeError).toBeCloseTo(b.discretisationRelativeError, 12);
  });

  test("it throws on a non-convergent case", () => {
    // the delayed loop goes unstable at a large loop gain
    const big = { loopGain: 1e4, chain: chainFast, sampleRateHz: 44100 };
    expect(() => loopResolutionErrorDb("one-sample-delay", big)).toThrow(/unstable/);
    // a negative loop gain (positive feedback) is refused for both methods
    const neg = { loopGain: -0.5, chain: chainSlow, sampleRateHz: 44100 };
    expect(() => loopResolutionErrorDb("instantaneous", neg)).toThrow(/loop gain/);
    expect(() => loopResolutionErrorDb("one-sample-delay", neg)).toThrow(/loop gain/);
    // the per-sample equation itself has no increasing root once 1 + h0·T0 <= 0
    const hd = bilinear(chainFast, 44100);
    const h0 = hd.b[0] ?? 0;
    expect(() => runInstantaneousLoop(hd, -2 / h0, testSignal(8))).toThrow(/increasing/);
  });

  test("the instantaneous solve has a bound over the whole tabulated range, T0 up to 100", () => {
    for (const rate of [44100, 48000]) {
      const b = loopResolutionBound("instantaneous", { loopGain: 100, chain: chainFast, sampleRateHz: rate });
      expect(b.resolutionRelativeError).toBeLessThan(1e-10);
      expect(b.iterations).not.toBeNull();
      expect(b.iterations ?? Infinity).toBeLessThanOrEqual(3);
    }
  });

  test("with no loop the two methods agree: only the integrator discretisation is left", () => {
    const c = { loopGain: 0, chain: chainFast, sampleRateHz: 44100 };
    expect(loopResolutionErrorDb("one-sample-delay", c)).toBeCloseTo(loopResolutionErrorDb("instantaneous", c), 9);
    expect(loopResolutionBound("one-sample-delay", c).resolutionRelativeError).toBe(0);
  });

  test("the ideal-limiter loop gain is (Rn26/Rn25) times the compressor gain", () => {
    relClose(idealLimiterLoopGain(2, 1), cardValue("R226") / cardValue("R225"), 1e-12);
    relClose(idealLimiterLoopGain(2, 0.1), (0.1 * cardValue("R226")) / cardValue("R225"), 1e-12);
    expect(() => idealLimiterLoopGain(2, 0)).toThrow(/gain/);
  });
});

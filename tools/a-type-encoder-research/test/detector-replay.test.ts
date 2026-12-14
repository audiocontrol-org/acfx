import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import { amplifierGain, BANDS, type Band } from "@/detector";
import {
  INTEGRATOR_LAWS,
  integratorRestVolts,
  modelGainDb,
  RECTIFIER_LAWS,
  rectifierRestVolts,
  REPLAY_SAMPLE_RATE_HZ,
  REPLAY_SAMPLES,
  REPLAY_WINDOW_SAMPLES,
  replayIntegrator,
  replayRectifier,
} from "@/detector-replay";
import { cardStageCells, replayDrive, replayFollower } from "@/detector-stages-card";
import { loadDetectorStagesTraces, traceFor } from "@/detector-stages-traces";
import { detectorCircuit, preIntegratorStep, restLevel, restState, type DetectorState } from "@/detector-step";
import { DETECTOR_STAGES_DIR, loadFixture } from "@/fixtures";
import { lawFor, loadGainLaws } from "@/gain-law-file";

const traces = loadDetectorStagesTraces(join(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));
const stages = cardStageCells(loadFixture(join(DETECTOR_STAGES_DIR, "detector-stages.json")));

function zeroFollower(band: Band): number {
  const z = stages.zeroMeans.get(band);
  if (z === undefined) throw new Error(`no zero-signal means for band ${band}`);
  return z.follower;
}

const pwlCircuit = (band: Band) => detectorCircuit(band, lawFor(loadGainLaws(), band).context.baselineControlV);

describe("replay from rest (Review Focus 2)", () => {
  test("replay from the zero-signal traces leaves every stage at rest to 1 µV", () => {
    for (const band of BANDS) {
      const t = traceFor(traces, band, null);
      const { a } = replayDrive(t);
      for (const law of RECTIFIER_LAWS) {
        const r = replayRectifier(band, law, a);
        expect(Math.abs(r.tp67.meanVolts)).toBeLessThan(1e-6);
        expect(Math.abs(r.tp66.meanVolts)).toBeLessThan(1e-6);
      }
      for (const law of INTEGRATOR_LAWS) {
        const f = replayFollower(t, zeroFollower(band), integratorRestVolts(band, law));
        const r = replayIntegrator(band, law, f);
        expect(Math.abs(r.line.meanVolts)).toBeLessThan(1e-6);
        expect(Math.abs(r.lineMinVolts)).toBeLessThan(1e-6);
        expect(Math.abs(r.lineMaxVolts)).toBeLessThan(1e-6);
      }
    }
  });

  test("each law's rest is the model's own: restLevel for PWL, 0 for the exponential laws", () => {
    for (const band of BANDS) {
      const pwlRest = restLevel(pwlCircuit(band));
      expect(rectifierRestVolts(band, "pwl")).toBe(pwlRest);
      expect(rectifierRestVolts(band, "exponential-rectifier")).toBe(0);
      expect(rectifierRestVolts(band, "exponential-rectifier-and-pre")).toBe(0);
      expect(integratorRestVolts(band, "pwl")).toBe(pwlRest);
      expect(integratorRestVolts(band, "exponential")).toBe(0);
    }
  });
});

describe("replay of a constant drive", () => {
  test("replay of a constant drive equals the closed-form PWL equilibrium", () => {
    // Derivation (detector-step.ts preIntegratorStep, region 1: rectifier on, Dn04-Dn05 off).
    // KCL at tp67 = p: (s − p)/r02 + (E35 − p)/Rn35 = (p − v)/(Rn36 + Rn37), v = Cn10's voltage.
    // In steady state Cn10 is charged and carries no current, so i = (p − v)/(Rn36 + Rn37) = 0:
    //   p = (s/r02 + E35/Rn35) / (1/r02 + 1/Rn35), and tp66 = v + Rn37·i = p.
    // Region 1 holds throughout for s = 0.5 V: the rectifier conducts (s − p >= 0 ⟺ s >= E35, and
    // E35 < 0), and Rn36's drop is at most (s − E35)/2 < 0.33 V, under the pair's threshold.
    const s = 0.5;
    for (const band of BANDS) {
      const c = pwlCircuit(band);
      expect(c.e35).toBeLessThan(0);
      expect((s - c.e35) / 2).toBeLessThan(c.preThreshold);
      const p = (s / c.r02 + c.e35 / c.r35) / (1 / c.r02 + 1 / c.r35);
      const rest = restLevel(c);
      const r = replayRectifier(band, "pwl", new Float64Array(1280).fill(s));
      expect(Math.abs(r.tp67.meanVolts - (p - rest))).toBeLessThan(1e-9);
      expect(Math.abs(r.tp66.meanVolts - (p - rest))).toBeLessThan(1e-9);
      expect(Math.abs(r.tp67.lastWindowChangeVolts)).toBeLessThan(1e-9);
    }
  });

  test("an input that is not whole 64-point cycles dividing the window is refused", () => {
    expect(() => replayRectifier(2, "pwl", new Float64Array(1279))).toThrow(/1279/);
    expect(() => replayRectifier(2, "pwl", new Float64Array(64 * 3))).toThrow(/192/);
    expect(() => replayIntegrator(2, "pwl", new Float64Array(0))).toThrow(/0 samples/);
  });
});

describe("timebase and windows", () => {
  test("the replay uses 64 kHz and 128000 samples, and its windows are 6400 samples", () => {
    expect(REPLAY_SAMPLE_RATE_HZ).toBe(64000);
    expect(REPLAY_SAMPLES).toBe(128000);
    expect(REPLAY_WINDOW_SAMPLES).toBe(6400);
    // An independent loop over the model's own PWL step: 2 s at h = 1/64000, the drive repeated
    // periodically, the last 6400 samples and the 6400 before. Bit-identical to the replay.
    const band: Band = 2;
    const { a } = replayDrive(traceFor(traces, band, -40));
    const c = pwlCircuit(band);
    const rest = restLevel(c);
    let state: DetectorState = restState(c);
    let last = 0;
    let previous = 0;
    for (let n = 0; n < 128000; n++) {
      const r = preIntegratorStep(c, state, Math.abs(a[n % a.length] ?? Number.NaN), 1 / 64000);
      state = { v10: r.v10, i10: r.i10, tp66: r.tp66, line: state.line, i06: state.i06 };
      if (n >= 128000 - 6400) last += r.tp67;
      else if (n >= 128000 - 12800) previous += r.tp67;
    }
    const replay = replayRectifier(band, "pwl", a);
    expect(replay.tp67.meanVolts).toBe(last / 6400 - rest);
    expect(replay.tp67.lastWindowChangeVolts).toBe(last / 6400 - previous / 6400);
  });
});

describe("replay of the vendored band 2 -40 dBV trace", () => {
  test("replayIntegrator on the vendored band 2 -40 dBV trace is stable: |lastWindowChangeVolts| < 1 mV", () => {
    const t = traceFor(traces, 2, -40);
    for (const law of INTEGRATOR_LAWS) {
      const r = replayIntegrator(2, law, replayFollower(t, zeroFollower(2), integratorRestVolts(2, law)));
      expect(Math.abs(r.line.lastWindowChangeVolts)).toBeLessThan(1e-3);
      expect(r.lineMinVolts).toBeLessThanOrEqual(r.line.meanVolts);
      expect(r.lineMaxVolts).toBeGreaterThanOrEqual(r.line.meanVolts);
    }
  });
});

describe("modelGainDb", () => {
  test("is 20·log10 of the ideal gain times the scale", () => {
    for (const band of BANDS) {
      expect(modelGainDb(band, 1)).toBe(20 * Math.log10(amplifierGain(band)));
      expect(modelGainDb(band, 0.5)).toBe(20 * Math.log10(amplifierGain(band) * 0.5));
    }
    expect(() => modelGainDb(2, 0)).toThrow(/scale/);
  });
});

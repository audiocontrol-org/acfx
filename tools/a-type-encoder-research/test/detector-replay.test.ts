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
  type RectifierLaw,
} from "@/detector-replay";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState } from "@/detector-exp";
import { diodePair, exponentialPreNetwork } from "@/detector-exp-network";
import { cardStageCells, replayDrive, replayFollower } from "@/detector-stages-card";
import { loadDetectorStagesTraces, traceFor } from "@/detector-stages-traces";
import { detectorCircuit, preIntegratorStep, restLevel, restState, type DetectorState, type PreIntegratorResult } from "@/detector-step";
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
    // An independent loop over the model's own steps (PWL, and the exponential rectifier with the
    // exponential pre-integrator pair, built as createCompressor builds them): 2 s at h = 1/64000,
    // the drive repeated periodically, the last 6400 samples and the 6400 before. Bit-identical.
    const band: Band = 2;
    const { a } = replayDrive(traceFor(traces, band, -40));
    const pwl = pwlCircuit(band);
    const expRect = exponentialRectifier(band);
    const expCircuit = exponentialCircuit(pwl, expRect);
    const preNetwork = exponentialPreNetwork(diodePair("1N914", "1N914"));
    const cases: { law: RectifierLaw; rest: number; start: DetectorState; step: (st: DetectorState, s: number) => PreIntegratorResult }[] = [
      { law: "pwl", rest: restLevel(pwl), start: restState(pwl), step: (st, s) => preIntegratorStep(pwl, st, s, 1 / 64000) },
      {
        law: "exponential-rectifier-and-pre",
        rest: 0,
        start: exponentialRestState(),
        step: (st, s) => exponentialPreIntegratorStep(expCircuit, expRect, st, s, 1 / 64000, preNetwork),
      },
    ];
    for (const c of cases) {
      let state = c.start;
      const last = { tp67: 0, tp66: 0 };
      const previous = { tp67: 0, tp66: 0 };
      for (let n = 0; n < 128000; n++) {
        const r = c.step(state, Math.abs(a[n % a.length] ?? Number.NaN));
        state = { v10: r.v10, i10: r.i10, tp66: r.tp66, line: state.line, i06: state.i06 };
        const sums = n >= 128000 - 6400 ? last : n >= 128000 - 12800 ? previous : null;
        if (sums !== null) {
          sums.tp67 += r.tp67;
          sums.tp66 += r.tp66;
        }
      }
      const replay = replayRectifier(band, c.law, a);
      for (const node of ["tp67", "tp66"] as const) {
        expect(replay[node].meanVolts).toBe(last[node] / 6400 - c.rest);
        expect(replay[node].lastWindowChangeVolts).toBe(last[node] / 6400 - previous[node] / 6400);
      }
    }
  });
});

describe("Qn09 cut-off", () => {
  test("Qn09 never cuts off in the replay of any vendored driven trace, under either integrator law", () => {
    for (const cell of stages.driven) {
      const t = traceFor(traces, cell.band, cell.inputDbv);
      for (const law of INTEGRATOR_LAWS) {
        const r = replayIntegrator(cell.band, law, replayFollower(t, zeroFollower(cell.band), integratorRestVolts(cell.band, law)));
        expect(r.qn09CutOffSamples).toBe(0);
      }
    }
    // 24 replays of 128000 samples, half of them Newton steps: beyond bun's 5 s default.
  }, 60_000);

  test("a follower far below Rn38 ∥ Rn39's Thevenin voltage is counted as cut off", () => {
    // tp66 at the rest less 1.5 V is below eb (about −0.8 V relative): Qn09 cannot conduct.
    for (const law of INTEGRATOR_LAWS) {
      const r = replayIntegrator(2, law, new Float64Array(1280).fill(integratorRestVolts(2, law) - 1.5));
      expect(r.qn09CutOffSamples).toBeGreaterThan(0);
    }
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

  test("replayIntegrator returns the last window's line, relative to the rest (for its harmonics)", () => {
    const t = traceFor(traces, 2, -40);
    for (const law of INTEGRATOR_LAWS) {
      const r = replayIntegrator(2, law, replayFollower(t, zeroFollower(2), integratorRestVolts(2, law)));
      expect(r.lineWindowVolts.length).toBe(REPLAY_WINDOW_SAMPLES);
      let sum = 0;
      for (const v of r.lineWindowVolts) sum += v;
      expect(Math.abs(sum / REPLAY_WINDOW_SAMPLES - r.line.meanVolts)).toBeLessThan(1e-12);
      expect(Math.min(...r.lineWindowVolts)).toBe(r.lineMinVolts);
      expect(Math.max(...r.lineWindowVolts)).toBe(r.lineMaxVolts);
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

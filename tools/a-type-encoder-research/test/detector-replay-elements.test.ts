// Task 8 of the elements plan: the replays of the rectifier configurations (R2) and of the elements
// from tp66 (R3), and R3's integrator replay with the rest-only control's eb (decision 4(b)).
// Every expectation is derived independently: the existing replays (replayRectifier,
// replayIntegrator), the identity of one circuit built twice (decision 6), the rest at zero drive,
// the rail less the solved anode, a hand-solved rest branch (Rn36 ∥ Dn04-Dn05 carrying Qn09's base
// current) and an independent loop over elementsStep. No expectation is a card value (design §8
// risk 7): the card's traces only drive the replays.
import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import { cardValue } from "@/card-values";
import type { DiodeLaw } from "@/compressor-sim";
import { BANDS, type Band } from "@/detector";
import { CARD_ELEMENTS, RECTIFIER_CONFIGS, elementsCircuit, type ElementsTopology, type RectifierConfig } from "@/detector-elements-circuit";
import { elementsRestState, elementsStep } from "@/detector-elements-step";
import { diodePair } from "@/detector-exp-network";
import { placedCircuit } from "@/detector-model";
import {
  INTEGRATOR_LAWS, RECTIFIER_LAWS, REPLAY_SAMPLE_RATE_HZ, REPLAY_SAMPLES, REPLAY_WINDOW_SAMPLES, integratorRestVolts, replayIntegrator, replayRectifier,
  type IntegratorLaw, type RectifierLaw,
} from "@/detector-replay";
import {
  REPLAY_FORMS, diodeLawOf, replayElementsFromTp66, replayIntegratorRestOnly, replayRectifierConfig,
  type ElementsFromTp66Replay, type RectifierConfigReplay, type ReplayForm,
} from "@/detector-replay-elements";
import { detectorRestFor } from "@/detector-rest";
import { cardStageCells, rebasedTrace, replayDrive, replayFollower, type Stage } from "@/detector-stages-card";
import { loadDetectorStagesTraces, traceFor } from "@/detector-stages-traces";
import { detectorCircuit } from "@/detector-step";
import { DETECTOR_STAGES_DIR, loadFixture } from "@/fixtures";
import { lawFor, loadGainLaws } from "@/gain-law-file";

const traces = loadDetectorStagesTraces(join(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));
const stages = cardStageCells(loadFixture(join(DETECTOR_STAGES_DIR, "detector-stages.json")));
const DIODE_LAWS: readonly DiodeLaw[] = ["pwl", "exponential-rectifier", "exponential-all"];
const R3_TOPOLOGY: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" };
const TIMEOUT_MS = 600_000;

const baselineOf = (band: Band): number => lawFor(loadGainLaws(), band).context.baselineControlV;

function zeroMean(band: Band, stage: Stage): number {
  const z = stages.zeroMeans.get(band);
  if (z === undefined) throw new Error(`no zero-signal means for band ${band}`);
  return z[stage];
}

function topologyOf(config: RectifierConfig, form: ReplayForm): ElementsTopology {
  return { rectifier: config, downstream: form === "isolated" ? "none" : "elements", drive: "splitter" };
}

/** The band 2 −40 dBV splitter drive, and the configuration replays on it, computed once. */
const driven = replayDrive(traceFor(traces, 2, -40)).a;
const drivenReplays = new Map<string, RectifierConfigReplay>();
function drivenReplay(law: RectifierLaw, config: RectifierConfig, form: ReplayForm): RectifierConfigReplay {
  const key = `${law}/${config}/${form}`;
  const known = drivenReplays.get(key);
  if (known !== undefined) return known;
  const r = replayRectifierConfig(2, law, config, form, driven);
  drivenReplays.set(key, r);
  return r;
}

/** The band 2 −40 dBV pre-integrator trace rebased onto each law's solved tp66 rest, and its R3 replay, once. */
function r3Input(band: Band, inputDbv: number | null, law: DiodeLaw): Float64Array {
  const rest = detectorRestFor(band, law, R3_TOPOLOGY, baselineOf(band));
  return rebasedTrace(traceFor(traces, band, inputDbv), "preIntegrator", zeroMean(band, "preIntegrator"), rest.volts.tp66);
}
const r3Replays = new Map<DiodeLaw, ElementsFromTp66Replay>();
function r3Driven(law: DiodeLaw): ElementsFromTp66Replay {
  const known = r3Replays.get(law);
  if (known !== undefined) return known;
  const r = replayElementsFromTp66(2, law, r3Input(2, -40, law));
  r3Replays.set(law, r);
  return r;
}

describe("the laws", () => {
  test("diodeLawOf maps each rectifier law to the variant it stands for", () => {
    expect(diodeLawOf("pwl")).toBe("pwl");
    expect(diodeLawOf("exponential-rectifier")).toBe("exponential-rectifier");
    expect(diodeLawOf("exponential-rectifier-and-pre")).toBe("exponential-all");
    expect(REPLAY_FORMS).toEqual(["isolated", "loaded"]);
  });
});

describe("R2 under the rectifier configurations", () => {
  test("configuration-1 isolated replay agrees with replayRectifier within 1e-9 V (Review Focus 8)", () => {
    for (const law of RECTIFIER_LAWS) {
      const existing = replayRectifier(2, law, driven);
      const r = drivenReplay(law, "single-source", "isolated");
      expect(Math.abs(r.tp67.meanVolts - existing.tp67.meanVolts)).toBeLessThan(1e-9);
      expect(Math.abs(r.tp66.meanVolts - existing.tp66.meanVolts)).toBeLessThan(1e-9);
      expect(Math.abs(r.tp67.lastWindowChangeVolts - existing.tp67.lastWindowChangeVolts)).toBeLessThan(1e-9);
      expect(Math.abs(r.tp66.lastWindowChangeVolts - existing.tp66.lastWindowChangeVolts)).toBeLessThan(1e-9);
      expect(r.anodeDrops).toBeNull();
      // The drive is not trivial: the rise is far above the tolerance.
      expect(r.tp66.meanVolts).toBeGreaterThan(0.1);
    }
  }, TIMEOUT_MS);

  test("under the exponential laws configurations 1 and 2 give the same replay within 1e-12 V (decision 6)", () => {
    for (const law of ["exponential-rectifier", "exponential-rectifier-and-pre"] as const) {
      for (const form of REPLAY_FORMS) {
        const one = drivenReplay(law, "single-source", form);
        const two = drivenReplay(law, "two-diodes", form);
        for (const node of ["tp67", "tp66"] as const) {
          expect(Math.abs(one[node].meanVolts - two[node].meanVolts)).toBeLessThan(1e-12);
          expect(Math.abs(one[node].lastWindowChangeVolts - two[node].lastWindowChangeVolts)).toBeLessThan(1e-12);
        }
        expect(one.anodeDrops).toBeNull();
        expect(two.anodeDrops).toBeNull();
      }
    }
  }, TIMEOUT_MS);

  test("replay of the zero-signal splitter traces leaves tp67 and tp66 at rest within 1 µV, every law × configuration × form", () => {
    for (const band of BANDS) {
      const { a } = replayDrive(traceFor(traces, band, null));
      for (const law of RECTIFIER_LAWS) {
        for (const config of RECTIFIER_CONFIGS) {
          for (const form of REPLAY_FORMS) {
            const r = replayRectifierConfig(band, law, config, form, a);
            expect(Math.abs(r.tp67.meanVolts)).toBeLessThan(1e-6);
            expect(Math.abs(r.tp66.meanVolts)).toBeLessThan(1e-6);
            // The rest is the topology's own solved rest.
            const rest = detectorRestFor(band, diodeLawOf(law), topologyOf(config, form), baselineOf(band));
            expect(r.rest.volts).toEqual(rest.volts);
            if (config === "two-diodes-bias-path") {
              // At rest each anode's drop below the rail is the rail less the solved anode.
              const rail = cardValue("rail_3v8");
              if (r.anodeDrops === null || rest.volts.anode1 === null || rest.volts.anode2 === null) throw new Error("configuration 3 has anodes");
              expect(Math.abs(r.anodeDrops.anode1 - (rail - rest.volts.anode1))).toBeLessThan(1e-6);
              expect(Math.abs(r.anodeDrops.anode2 - (rail - rest.volts.anode2))).toBeLessThan(1e-6);
            } else {
              expect(r.anodeDrops).toBeNull();
            }
          }
        }
      }
    }
  }, TIMEOUT_MS);

  test("the loaded and isolated forms differ only downstream: tp67 − tp66 at rest, configuration 3", () => {
    // Isolated, nothing loads tp66 at rest (Cn10 open), so Rn36 carries no current. Loaded, Qn09's
    // base current I_B0 flows from tp67 to tp66 through Rn36 ∥ Dn04-Dn05: under PWL and
    // exponential-rectifier the pair is the PWL tangent and off below its threshold, so the drop
    // is Rn36·I_B0; under exponential-all it is V with V/Rn36 + pair(V) = I_B0, bisected here.
    for (const band of BANDS) {
      const r36 = cardValue(`R${band}36`);
      for (const law of DIODE_LAWS) {
        const isolated = detectorRestFor(band, law, topologyOf("two-diodes-bias-path", "isolated"), baselineOf(band));
        const loaded = detectorRestFor(band, law, topologyOf("two-diodes-bias-path", "loaded"), baselineOf(band));
        if (isolated.volts.tp67 === null || loaded.volts.tp67 === null || loaded.iB0 === null) throw new Error("configuration 3 splitter rests have tp67, and loaded has I_B0");
        expect(Math.abs(isolated.volts.tp67 - isolated.volts.tp66)).toBeLessThan(1e-12);
        const v = loaded.volts.tp67 - loaded.volts.tp66;
        const iB0 = loaded.iB0;
        expect(iB0).toBeGreaterThan(0);
        if (law === "exponential-all") {
          const pair = diodePair("1N914", "1N914");
          let lo = 0;
          let hi = r36 * iB0;
          for (let k = 0; k < 200; k++) {
            const mid = 0.5 * (lo + hi);
            if (mid / r36 + pair.current(mid) < iB0) lo = mid;
            else hi = mid;
          }
          const expected = 0.5 * (lo + hi);
          expect(expected).toBeLessThanOrEqual(r36 * iB0);
          expect(Math.abs(v - expected)).toBeLessThan(1e-12);
        } else {
          const pre = elementsCircuit(band, law, CARD_ELEMENTS, baselineOf(band)).pre;
          if (pre.kind !== "pwl") throw new Error(`the ${law} pair is PWL`);
          expect(r36 * iB0).toBeLessThan(pre.thresholdV);
          expect(Math.abs(v - r36 * iB0)).toBeLessThan(1e-12);
        }
      }
    }
  });

  test("an input that is not whole 64-point cycles dividing the window is refused", () => {
    expect(() => replayRectifierConfig(2, "pwl", "two-diodes", "isolated", new Float64Array(1279))).toThrow(/1279/);
    expect(() => replayElementsFromTp66(2, "pwl", new Float64Array(0))).toThrow(/0 samples/);
    expect(() => replayIntegratorRestOnly(2, "pwl", "pwl", new Float64Array(192))).toThrow(/192/);
  });
});

describe("R3 under the elements", () => {
  test("replayElementsFromTp66 of the zero-signal pre-integrator trace leaves tp65 and the line at rest within 1 µV, per diode law", () => {
    for (const band of BANDS) {
      for (const law of DIODE_LAWS) {
        const r = replayElementsFromTp66(band, law, r3Input(band, null, law));
        expect(Math.abs(r.tp65.meanVolts)).toBeLessThan(1e-6);
        expect(Math.abs(r.line.meanVolts)).toBeLessThan(1e-6);
        expect(r.rest.volts).toEqual(detectorRestFor(band, law, R3_TOPOLOGY, baselineOf(band)).volts);
      }
    }
  }, TIMEOUT_MS);

  test("replayElementsFromTp66 on the vendored band 2 −40 dBV trace is stable: |lastWindowChangeVolts| < 1 mV, per law", () => {
    for (const law of DIODE_LAWS) {
      const r = r3Driven(law);
      expect(Math.abs(r.line.lastWindowChangeVolts)).toBeLessThan(1e-3);
      expect(Math.abs(r.tp65.lastWindowChangeVolts)).toBeLessThan(1e-3);
      expect(r.line.meanVolts).toBeGreaterThan(0.1);
    }
  }, TIMEOUT_MS);

  test("tp66 is imposed: its rise is the input's mean less the rest", () => {
    // The window holds whole repeats of the 1280-sample input, so its mean is the input's.
    for (const law of DIODE_LAWS) {
      const input = r3Input(2, -40, law);
      const r = r3Driven(law);
      let sum = 0;
      for (const v of input) sum += v - r.rest.volts.tp66;
      expect(Math.abs(r.tp66.meanVolts - sum / input.length)).toBeLessThan(1e-12);
    }
  }, TIMEOUT_MS);
});

describe("timebase and windows", () => {
  test("replays use 64 kHz, 128000 samples and 6400-sample windows", () => {
    expect(REPLAY_SAMPLE_RATE_HZ).toBe(64000);
    expect(REPLAY_SAMPLES).toBe(128000);
    expect(REPLAY_WINDOW_SAMPLES).toBe(6400);
    // An independent loop over elementsStep at h = 1/64000, 128000 samples, the input periodic,
    // the last 6400 samples and the 6400 before: bit-identical to the replays.
    const band: Band = 2;
    const sums = (n: number): "last" | "previous" | null => (n >= 128000 - 6400 ? "last" : n >= 128000 - 12800 ? "previous" : null);
    {
      const topology = topologyOf("two-diodes-bias-path", "isolated");
      const c = elementsCircuit(band, "pwl", topology, baselineOf(band));
      const rest = detectorRestFor(band, "pwl", topology, baselineOf(band));
      if (rest.volts.anode1 === null || rest.volts.anode2 === null) throw new Error("configuration 3 has anodes");
      const acc = { last: { tp67: 0, tp66: 0, d1: 0, d2: 0 }, previous: { tp67: 0, tp66: 0, d1: 0, d2: 0 } };
      let state = elementsRestState(rest);
      for (let n = 0; n < 128000; n++) {
        const r = elementsStep(c, rest, state, { node: "splitter", a: driven[n % driven.length] ?? Number.NaN }, 1 / 64000);
        state = r.next;
        const w = sums(n);
        if (w === null) continue;
        if (r.tp67 === null || r.anode1 === null || r.anode2 === null) throw new Error("configuration 3 gives tp67 and both anodes");
        acc[w].tp67 += r.tp67;
        acc[w].tp66 += r.tp66;
        acc[w].d1 += cardValue("rail_3v8") - (rest.volts.anode1 + r.anode1);
        acc[w].d2 += cardValue("rail_3v8") - (rest.volts.anode2 + r.anode2);
      }
      const replay = drivenReplay("pwl", "two-diodes-bias-path", "isolated");
      for (const node of ["tp67", "tp66"] as const) {
        expect(replay[node].meanVolts).toBe(acc.last[node] / 6400);
        expect(replay[node].lastWindowChangeVolts).toBe(acc.last[node] / 6400 - acc.previous[node] / 6400);
      }
      expect(replay.anodeDrops).toEqual({ anode1: acc.last.d1 / 6400, anode2: acc.last.d2 / 6400 });
    }
    {
      const c = elementsCircuit(band, "pwl", R3_TOPOLOGY, baselineOf(band));
      const rest = detectorRestFor(band, "pwl", R3_TOPOLOGY, baselineOf(band));
      const input = r3Input(band, -40, "pwl");
      const acc = { last: { tp65: 0, line: 0 }, previous: { tp65: 0, line: 0 } };
      let cutOff = 0;
      let state = elementsRestState(rest);
      for (let n = 0; n < 128000; n++) {
        const r = elementsStep(c, rest, state, { node: "tp66", volts: (input[n % input.length] ?? Number.NaN) - rest.volts.tp66 }, 1 / 64000);
        state = r.next;
        if (r.qn09Active === false) cutOff++;
        const w = sums(n);
        if (w === null) continue;
        if (r.tp65 === null || r.line === null) throw new Error("R3 gives tp65 and the line");
        acc[w].tp65 += r.tp65;
        acc[w].line += r.line;
      }
      const replay = r3Driven("pwl");
      for (const node of ["tp65", "line"] as const) {
        expect(replay[node].meanVolts).toBe(acc.last[node] / 6400);
        expect(replay[node].lastWindowChangeVolts).toBe(acc.last[node] / 6400 - acc.previous[node] / 6400);
      }
      expect(replay.qn09CutOffSamples).toBe(cutOff);
    }
  }, TIMEOUT_MS);
});

describe("R3's integrator replay with the rest-only control's eb (decision 4(b))", () => {
  const PAIRS: readonly { law: IntegratorLaw; rectifier: RectifierLaw }[] = [
    { law: "pwl", rectifier: "pwl" },
    { law: "pwl", rectifier: "exponential-rectifier" },
    { law: "exponential", rectifier: "exponential-rectifier-and-pre" },
  ];

  test("replayIntegratorRestOnly equals replayIntegrator while Qn09 conducts throughout, within 1e-12 V", () => {
    const t = traceFor(traces, 2, -40);
    for (const { law, rectifier } of PAIRS) {
      // The control's eb is not the base's: the equality is not by construction of the circuit.
      expect(placedCircuit(2, baselineOf(2), diodeLawOf(rectifier), "solved").eb).not.toBe(detectorCircuit(2, baselineOf(2)).eb);
      const follower = replayFollower(t, zeroMean(2, "follower"), integratorRestVolts(2, law));
      const base = replayIntegrator(2, law, follower);
      const control = replayIntegratorRestOnly(2, law, rectifier, follower);
      expect(base.qn09CutOffSamples).toBe(0);
      expect(control.qn09CutOffSamples).toBe(0);
      expect(Math.abs(control.line.meanVolts - base.line.meanVolts)).toBeLessThan(1e-12);
      expect(Math.abs(control.line.lastWindowChangeVolts - base.line.lastWindowChangeVolts)).toBeLessThan(1e-12);
      expect(Math.abs(control.lineMinVolts - base.lineMinVolts)).toBeLessThan(1e-12);
      expect(Math.abs(control.lineMaxVolts - base.lineMaxVolts)).toBeLessThan(1e-12);
      expect(control.lineWindowVolts).toEqual(base.lineWindowVolts);
    }
  }, TIMEOUT_MS);

  test("with Qn09 cut off the control's eb enters: its line departs from replayIntegrator's", () => {
    // tp66 at the rest less 1.5 V is below eb in both placements: Qn09 is cut off and the line
    // decays toward eb, which differs between them.
    for (const { law, rectifier } of PAIRS) {
      const follower = new Float64Array(1280).fill(integratorRestVolts(2, law) - 1.5);
      const base = replayIntegrator(2, law, follower);
      const control = replayIntegratorRestOnly(2, law, rectifier, follower);
      expect(control.qn09CutOffSamples).toBeGreaterThan(0);
      expect(Math.abs(control.line.meanVolts - base.line.meanVolts)).toBeGreaterThan(1e-6);
    }
  });

  test("a rectifier law whose variant steps another integrator law is refused", () => {
    expect(() => replayIntegratorRestOnly(2, "exponential", "pwl", new Float64Array(1280))).toThrow(/no rest-only control/);
    expect(() => replayIntegratorRestOnly(2, "pwl", "exponential-rectifier-and-pre", new Float64Array(1280))).toThrow(/no rest-only control/);
    expect(INTEGRATOR_LAWS.length).toBe(2);
  });
});

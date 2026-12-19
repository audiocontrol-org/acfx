// The detector behind the compressor (detector-model.ts): the trial-solve invariants of design
// §10 (a rejected trial changes nothing; continuity across Qn09's boundary in the compressor's
// loop) and the rest-only control (decision 4(b)).
import { describe, expect, test } from "bun:test";
import { createCompressor, detectorElementsOf, type CompressorOptions, type DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { CARD_ELEMENTS, elementsCircuit } from "@/detector-elements-circuit";
import { classicDetector, elementsDetector, placedCircuit, type DetectorModel } from "@/detector-model";
import { detectorRestFor } from "@/detector-rest";
import { detectorCircuit } from "@/detector-step";
import { DETECTOR_VARIANTS, REST_ONLY_CONTROLS, baseVariantOf } from "@/detector-variants";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { testSineVolts } from "@/settled-run";
import { LAWS, baseline, rng } from "./detector-elements-helpers";

const FS = 48000;
const H = 1 / FS;
const BAND: Band = 2;
const BASE_OPTIONS: Record<DiodeLaw, CompressorOptions> = {
  pwl: {},
  "exponential-rectifier": { diodeLaw: "exponential-rectifier" },
  "exponential-all": { diodeLaw: "exponential-all" },
};

/** The signed trial drives a base compressor generates on a −20 dBV 1 kHz input (the test-only hook). */
function recordedDrives(law: DiodeLaw, samples: number): number[] {
  const drives: number[] = [];
  const comp = createCompressor(lawFor(loadGainLaws(), BAND), FS, BASE_OPTIONS[law], { trial: (d) => drives.push(d) });
  const x = testSineVolts(-20, 1000, FS, 0, samples);
  for (let i = 0; i < samples; i++) comp.step(x[i] ?? NaN);
  return drives;
}

interface Accepted {
  line: number;
  committed: number;
  tp67: number;
  tp66: number;
  tp65: number;
  sampleLine: number;
}

/** 2000 accepted trials of a 1 kHz, 1 V peak drive; before each, `rejected(n)` trials that are not accepted. */
function acceptedRun(detector: DetectorModel, rejected: (n: number) => readonly number[]): Accepted[] {
  const out: Accepted[] = [];
  for (let n = 1; n <= 2000; n++) {
    for (const d of rejected(n)) detector.trial(d);
    const line = detector.trial(Math.sin((2 * Math.PI * 1000 * n) / FS));
    detector.accept();
    const s = detector.sample();
    out.push({ line, committed: detector.line(), tp67: s.tp67, tp66: s.tp66, tp65: s.tp65, sampleLine: s.line });
  }
  return out;
}

function rejectedTrials(law: DiodeLaw): (n: number) => readonly number[] {
  const drives = recordedDrives(law, 2000);
  expect(drives.length).toBeGreaterThan(2000);
  const draw = rng(20261214);
  return () => {
    const count = 1 + Math.floor(draw() * 5);
    const out: number[] = [];
    for (let k = 0; k < count; k++) {
      if (draw() < 0.5) {
        const d = drives[Math.floor(draw() * drives.length)];
        if (d === undefined) throw new Error("no recorded drive");
        out.push(d);
      } else out.push(-10 + 20 * draw());
    }
    return out;
  };
}

function expectIdentical(a: readonly Accepted[], b: readonly Accepted[]): void {
  expect(a.length).toBe(b.length);
  for (let i = 0; i < a.length; i++) {
    const x = a[i];
    const y = b[i];
    if (x === undefined || y === undefined) throw new Error(`no sample ${i}`);
    expect(x.line).toBe(y.line);
    expect(x.committed).toBe(y.committed);
    expect(x.tp67).toBe(y.tp67);
    expect(x.tp66).toBe(y.tp66);
    expect(x.tp65).toBe(y.tp65);
    expect(x.sampleLine).toBe(y.sampleLine);
  }
}

describe("the detector model's trial loop", () => {
  test("a rejected trial leaves every state as it was: elementsDetector, per diode law", () => {
    for (const law of LAWS) {
      const rejected = rejectedTrials(law);
      const withRejected = acceptedRun(elementsDetector(BAND, baseline(BAND), H, law), rejected);
      const plain = acceptedRun(elementsDetector(BAND, baseline(BAND), H, law), () => []);
      expectIdentical(withRejected, plain);
      expect(Math.max(...plain.map((s) => s.line))).toBeGreaterThan(1e-3);
    }
  }, 600_000);

  test("a rejected trial leaves every state as it was: classicDetector, per diode law", () => {
    for (const law of LAWS) {
      const rejected = rejectedTrials(law);
      const withRejected = acceptedRun(classicDetector(BAND, baseline(BAND), H, law, "base"), rejected);
      const plain = acceptedRun(classicDetector(BAND, baseline(BAND), H, law, "base"), () => []);
      expectIdentical(withRejected, plain);
    }
  }, 300_000);

  test("continuity across Qn09's boundary in the compressor's trial loop, each new variant, band 2", () => {
    // A 0 dBV 1 kHz burst for 50 ms, then 200 ms of silence, into band 2's compressor. The plan's
    // −10 dBV burst (also tried at 200 ms) cut Qn09 off in no accepted sample under any of the
    // six variants, which made the test vacuous; at 0 dBV every variant cuts off (57-102 samples).
    const burst = Math.round(0.05 * FS);
    const n = burst + Math.round(0.2 * FS);
    const x = testSineVolts(0, 1000, FS, 0, burst);
    for (const v of DETECTOR_VARIANTS.filter((d) => detectorElementsOf(d.options) === "card")) {
      const active: boolean[] = [];
      const tp65: number[] = [];
      const line: number[] = [];
      const comp = createCompressor(lawFor(loadGainLaws(), BAND), FS, v.options, {
        elements: (r) => {
          if (r.qn09Active === null || r.tp65 === null || r.line === null) throw new Error(`${v.id}: no Qn09 in the elements result`);
          active.push(r.qn09Active);
          tp65.push(r.tp65);
          line.push(r.line);
        },
      });
      for (let i = 0; i < n; i++) comp.step(i < burst ? (x[i] ?? NaN) : 0);
      expect(active.length).toBe(n);
      const flips: number[] = [];
      for (let i = 1; i < n; i++) if (active[i] !== active[i - 1]) flips.push(i);
      // Premise: the run crosses the boundary at least once, else the test is vacuous.
      expect(flips.length).toBeGreaterThan(0);
      const jump = (xs: readonly number[], i: number): number => Math.abs((xs[i] ?? NaN) - (xs[i - 1] ?? NaN));
      for (const i of flips) {
        if (i < 6 || i + 5 >= n) throw new Error(`${v.id}: flip at sample ${i} has fewer than five neighbours on a side`);
        for (const xs of [tp65, line]) {
          let largest = 0;
          for (let k = 1; k <= 5; k++) largest = Math.max(largest, jump(xs, i - k), jump(xs, i + k));
          expect(jump(xs, i)).toBeLessThanOrEqual(2 * largest);
        }
      }
    }
  }, 600_000);
});

describe("the rest-only control (decision 4(b))", () => {
  test("its eb is theveninEb − T_rest, and nothing else in its circuit changes", () => {
    for (const law of LAWS) {
      const rest = detectorRestFor(BAND, law, CARD_ELEMENTS, baseline(BAND));
      const tRest = rest.volts.tp65;
      if (tRest === null) throw new Error("no tp65 rest");
      const thevenin = elementsCircuit(BAND, law, CARD_ELEMENTS, baseline(BAND)).theveninEb;
      const solved = placedCircuit(BAND, baseline(BAND), law, "solved");
      const base = detectorCircuit(BAND, baseline(BAND));
      expect(solved.eb).toBe(thevenin - tRest);
      expect({ ...solved, eb: base.eb }).toEqual(base);
      expect(placedCircuit(BAND, baseline(BAND), law, "base")).toEqual(base);
    }
  });

  test("the rest-only control equals its base bit for bit while Qn09 conducts in both (−40 dBV 1 kHz, band 2)", () => {
    const n = Math.round(0.2 * FS);
    const x = testSineVolts(-40, 1000, FS, 0, n);
    expect(REST_ONLY_CONTROLS.length).toBe(6);
    for (const control of REST_ONLY_CONTROLS) {
      const baseId = control.id.slice(0, -"-rest-only".length);
      const base = baseVariantOf(`${baseId}-with-elements`);
      expect(control.options).toEqual({ ...base.options, detectorRestPlacement: "solved" });
      const law = lawFor(loadGainLaws(), BAND);
      const a = createCompressor(law, FS, base.options);
      const b = createCompressor(law, FS, control.options);
      for (let i = 0; i < n; i++) {
        const xi = x[i] ?? NaN;
        expect(b.step(xi)).toBe(a.step(xi));
        expect(b.controlVolts()).toBe(a.controlVolts());
        const sa = a.lastSample();
        const sb = b.lastSample();
        // Qn09 conducts in both: the classic follower holds tp65 = tp66.
        expect(sa.tp65).toBe(sa.tp66);
        expect(sb.tp65).toBe(sb.tp66);
        expect([sb.tp67, sb.tp66, sb.tp65, sb.line]).toEqual([sa.tp67, sa.tp66, sa.tp65, sa.line]);
      }
      expect(b.restVolts()).toBe(a.restVolts());
      expect(b.stats).toEqual(a.stats);
    }
  }, 300_000);

  test("detectorRestPlacement with detectorElements throws, naming both", () => {
    const law = lawFor(loadGainLaws(), BAND);
    expect(() => createCompressor(law, FS, { detectorElements: "card", detectorRestPlacement: "solved" })).toThrow(/detectorRestPlacement.*detectorElements/);
  });
});

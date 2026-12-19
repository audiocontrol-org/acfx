import { describe, expect, test } from "bun:test";
import type { Band } from "@/detector";
import { detectorCircuit, integratorStep, preIntegratorStep, restLevel, restState, type DetectorCircuit, type DetectorState } from "@/detector-step";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState, type ExponentialRectifier } from "@/detector-exp";
import { diodePair, exponentialIntegratorStep, exponentialPreNetwork, integratorDiodes, type IntegratorDiodes, type PreNetwork } from "@/detector-exp-network";
import { THERMAL_VOLTAGE } from "@/diode";
import {
  exponentialPreIntegratorStep as frozenExponentialPreIntegratorStep,
  integratorStep as frozenIntegratorStep,
  preIntegratorStep as frozenPreIntegratorStep,
} from "./frozen/detector-steps-41bb7ca";
import {
  exponentialIntegratorStep as frozen03ac4ecExponentialIntegratorStep,
  exponentialPreIntegratorStep as frozen03ac4ecExponentialPreIntegratorStep,
  exponentialPreNetwork as frozen03ac4ecExponentialPreNetwork,
  integratorStep as frozen03ac4ecIntegratorStep,
  preIntegratorStep as frozen03ac4ecPreIntegratorStep,
} from "./frozen/detector-steps-03ac4ec";

const H = 1 / 48000;

type StepLaw = "pwl" | "exponential-rectifier" | "exponential-all";
const STEP_LAWS: readonly StepLaw[] = ["pwl", "exponential-rectifier", "exponential-all"];
const STEP_H = 1 / 48000;
const STEP_SAMPLES = 6000;

/** A burst that ramps up, holds, and stops dead (so Qn09 cuts off on the release), 6000 samples. */
function recordedDrive(n: number, peak: number): number {
  const env = n < 1500 ? n / 1500 : n < 3000 ? 1 : 0;
  return peak * env * Math.abs(Math.sin((2 * Math.PI * n) / 48));
}

interface StepSample {
  /** The drive and Cn10's history term (prev.v10 + k·prev.i10) the step was given. */
  s: number;
  base: number;
  v10: number;
  i10: number;
  tp66: number;
  tp67: number;
  line: number;
  i06: number;
  tp65: number;
}

interface StepSetup {
  c: DetectorCircuit;
  rect: ExponentialRectifier | null;
  pre: PreNetwork | null;
  dio: IntegratorDiodes | null;
}

function stepSetup(law: StepLaw, band: Band): StepSetup {
  const pwl = detectorCircuit(band, band <= 2 ? 2.981 : 2.954);
  const rect = law === "pwl" ? null : exponentialRectifier(band);
  return {
    c: rect === null ? pwl : exponentialCircuit(pwl, rect),
    rect,
    pre: law === "exponential-all" ? exponentialPreNetwork(diodePair("1N914", "1N914")) : null,
    dio: law === "exponential-all" ? integratorDiodes() : null,
  };
}

/** The law's step functions chained from rest over the recorded drive; every returned value per sample. */
function stepRun(law: StepLaw, band: Band, peak: number): { samples: StepSample[]; setup: StepSetup } {
  const setup = stepSetup(law, band);
  const { c, rect, pre, dio } = setup;
  const k = STEP_H / (2 * c.c10);
  let state: DetectorState = rect === null ? restState(c) : exponentialRestState();
  const samples: StepSample[] = [];
  for (let i = 0; i < STEP_SAMPLES; i++) {
    const s = recordedDrive(i, peak);
    const base = state.v10 + k * state.i10;
    const p = rect === null ? preIntegratorStep(c, state, s, STEP_H) : pre === null ? exponentialPreIntegratorStep(c, rect, state, s, STEP_H) : exponentialPreIntegratorStep(c, rect, state, s, STEP_H, pre);
    const l = dio === null ? integratorStep(c, state, p.tp66, STEP_H) : exponentialIntegratorStep(c, dio, state, p.tp66, STEP_H);
    state = { v10: p.v10, i10: p.i10, tp66: p.tp66, line: l.line, i06: l.i06 };
    samples.push({ s, base, v10: p.v10, i10: p.i10, tp66: p.tp66, tp67: p.tp67, line: l.line, i06: l.i06, tp65: l.tp65 });
  }
  return { samples, setup };
}

/**
 * The same chain through the frozen 41bb7ca step functions (test/frozen): v10, i10, tp66, line
 * and i06 per sample. exponentialIntegratorStep did not change and is the current one.
 */
function frozenStepRun(law: StepLaw, band: Band, peak: number): DetectorState[] {
  const { c, rect, pre, dio } = stepSetup(law, band);
  let state: DetectorState = rect === null ? restState(c) : exponentialRestState();
  const out: DetectorState[] = [];
  for (let i = 0; i < STEP_SAMPLES; i++) {
    const s = recordedDrive(i, peak);
    const p =
      rect === null
        ? frozenPreIntegratorStep(c, state, s, STEP_H)
        : pre === null
          ? frozenExponentialPreIntegratorStep(c, rect, state, s, STEP_H)
          : frozenExponentialPreIntegratorStep(c, rect, state, s, STEP_H, pre);
    const l = dio === null ? frozenIntegratorStep(c, state, p.tp66, STEP_H) : exponentialIntegratorStep(c, dio, state, p.tp66, STEP_H);
    state = { v10: p.v10, i10: p.i10, tp66: p.tp66, line: l.line, i06: l.i06 };
    out.push(state);
  }
  return out;
}

/**
 * The same chain through the frozen 03ac4ec step functions (test/frozen), pre-integrator network
 * and integrator included, before the detector elements: every returned value per sample.
 */
function frozen03ac4ecStepRun(law: StepLaw, band: Band, peak: number): StepSample[] {
  const pwl = detectorCircuit(band, band <= 2 ? 2.981 : 2.954);
  const rect = law === "pwl" ? null : exponentialRectifier(band);
  const c = rect === null ? pwl : exponentialCircuit(pwl, rect);
  const pre = law === "exponential-all" ? frozen03ac4ecExponentialPreNetwork(diodePair("1N914", "1N914")) : null;
  const dio = law === "exponential-all" ? integratorDiodes() : null;
  const k = STEP_H / (2 * c.c10);
  let state: DetectorState = rect === null ? restState(c) : exponentialRestState();
  const samples: StepSample[] = [];
  for (let i = 0; i < STEP_SAMPLES; i++) {
    const s = recordedDrive(i, peak);
    const base = state.v10 + k * state.i10;
    const p =
      rect === null
        ? frozen03ac4ecPreIntegratorStep(c, state, s, STEP_H)
        : pre === null
          ? frozen03ac4ecExponentialPreIntegratorStep(c, rect, state, s, STEP_H)
          : frozen03ac4ecExponentialPreIntegratorStep(c, rect, state, s, STEP_H, pre);
    const l = dio === null ? frozen03ac4ecIntegratorStep(c, state, p.tp66, STEP_H) : frozen03ac4ecExponentialIntegratorStep(c, dio, state, p.tp66, STEP_H);
    state = { v10: p.v10, i10: p.i10, tp66: p.tp66, line: l.line, i06: l.i06 };
    samples.push({ s, base, v10: p.v10, i10: p.i10, tp66: p.tp66, tp67: p.tp67, line: l.line, i06: l.i06, tp65: l.tp65 });
  }
  return samples;
}

describe("detector step", () => {
  test("rest is an equilibrium", () => {
    const c = detectorCircuit(1, 2.981);
    const s = restState(c);
    const pre = preIntegratorStep(c, s, 0, H);
    expect(Math.abs(pre.v10 - restLevel(c))).toBeLessThan(1e-12);
    const line = integratorStep(c, s, pre.tp66, H);
    expect(Math.abs(line.line - restLevel(c))).toBeLessThan(1e-12);
  });

  test("every state finds exactly one consistent region and moves continuously", () => {
    for (const band of [1, 3] as const) {
      const c = detectorCircuit(band, 2.95);
      for (let v10 = -1; v10 <= 4; v10 += 0.25) {
        let last = NaN;
        for (let s = 0; s <= 6; s += 0.01) {
          const r = preIntegratorStep(c, { v10, i10: 0, line: 0, i06: 0, tp66: v10 }, s, H);
          if (!Number.isNaN(last)) expect(Math.abs(r.v10 - last)).toBeLessThan(5e-3);
          last = r.v10;
        }
      }
      for (let line = -1; line <= 4; line += 0.25) {
        let last = NaN;
        for (let t = -1; t <= 5; t += 0.01) {
          const r = integratorStep(c, { v10: 0, i10: 0, line, i06: 0, tp66: t }, t, H);
          if (!Number.isNaN(last)) expect(Math.abs(r.line - last)).toBeLessThan(5e-3);
          last = r.line;
        }
      }
    }
  });

  test("the step functions' existing outputs are unchanged", () => {
    // Side by side on the running machine against the frozen 41bb7ca copies, so the comparison
    // does not depend on the platform's libm.
    for (const law of STEP_LAWS) {
      for (const band of [2, 3] as const) {
        const now = stepRun(law, band, 4).samples;
        const before = frozenStepRun(law, band, 4);
        expect(now.length).toBe(STEP_SAMPLES);
        expect(before.length).toBe(STEP_SAMPLES);
        now.forEach((p, i) => {
          const f = before[i];
          if (f === undefined) throw new Error(`${law} band ${band}: no frozen sample ${i}`);
          expect(p.v10).toBe(f.v10);
          expect(p.i10).toBe(f.i10);
          expect(p.tp66).toBe(f.tp66);
          expect(p.line).toBe(f.line);
          expect(p.i06).toBe(f.i06);
        });
      }
    }
  });

  test("the step functions' outputs are unchanged against the frozen 03ac4ec copies", () => {
    // Side by side on the running machine against the copies frozen before the detector elements
    // (the pre-integrator network and the integrator frozen too), so the comparison does not
    // depend on the platform's libm.
    for (const law of STEP_LAWS) {
      for (const band of [2, 3] as const) {
        const now = stepRun(law, band, 4).samples;
        const before = frozen03ac4ecStepRun(law, band, 4);
        expect(now.length).toBe(STEP_SAMPLES);
        expect(before.length).toBe(STEP_SAMPLES);
        now.forEach((p, i) => {
          const f = before[i];
          if (f === undefined) throw new Error(`${law} band ${band}: no frozen 03ac4ec sample ${i}`);
          expect(p.v10).toBe(f.v10);
          expect(p.i10).toBe(f.i10);
          expect(p.tp66).toBe(f.tp66);
          expect(p.tp67).toBe(f.tp67);
          expect(p.line).toBe(f.line);
          expect(p.i06).toBe(f.i06);
          expect(p.tp65).toBe(f.tp65);
        });
      }
    }
  });

  test("tp67 is tp66 plus Rn36's drop where Dn04-Dn05 are off (PWL pre-integrator)", () => {
    for (const law of ["pwl", "exponential-rectifier"] as const) {
      const { samples, setup } = stepRun(law, 2, 4);
      const c = setup.c;
      let off = 0;
      for (const p of samples) {
        expect(Number.isFinite(p.tp67)).toBe(true);
        if (Math.abs(p.i10 * c.r36) < c.preThreshold) {
          off++;
          expect(Math.abs(p.tp67 - p.tp66 - p.i10 * c.r36)).toBeLessThan(1e-12);
        }
      }
      expect(off).toBeGreaterThan(0);
    }
  });

  test("tp67 satisfies KCL at the rectifier's cathode (exponential rectifier laws)", () => {
    // Dn02 + Dn03 = Rn35's current + the pre-integrator's current i10, each diode on the
    // junction law detector-exp.ts uses. Tolerance: 1e-9 of the largest term, plus 1e-15 A
    // (tp67 is solved to 1e-13 V).
    for (const law of ["exponential-rectifier", "exponential-all"] as const) {
      const { samples, setup } = stepRun(law, 2, 4);
      const { c, rect } = setup;
      if (rect === null) throw new Error(`${law}: no exponential rectifier`);
      const m = rect.diode;
      const diode = (v: number): number => m.is * (Math.exp(v / (m.n * THERMAL_VOLTAGE)) - 1);
      for (const p of samples) {
        const d1 = diode(rect.anodeBiasV + p.s - p.tp67);
        const d2 = diode(rect.anodeBiasV - p.s - p.tp67);
        const r35 = (p.tp67 - c.e35) / c.r35;
        const scale = Math.max(Math.abs(d1), Math.abs(d2), Math.abs(r35), Math.abs(p.i10));
        expect(Math.abs(d1 + d2 - r35 - p.i10)).toBeLessThan(1e-9 * scale + 1e-15);
      }
    }
  });

  test("tp67 satisfies the exponential pre-integrator network (exponential-all)", () => {
    // i10 is the current of Rn36 ∥ the 1N914 pair (with RS) into Rn37 and Cn10 at tp67, the
    // network solved afresh from tp67 and Cn10's history. Tolerance: 1e-9 of i10, plus 1e-15 A.
    const { samples, setup } = stepRun("exponential-all", 2, 4);
    const { c, pre } = setup;
    if (pre === null) throw new Error("exponential-all: no pre-integrator network");
    const k = STEP_H / (2 * c.c10);
    for (const p of samples) {
      const i = pre(c, p.tp67, p.base, k).i;
      expect(Math.abs(i - p.i10)).toBeLessThan(1e-9 * Math.abs(p.i10) + 1e-15);
    }
  });

  test("tp65 equals tp66 while Qn09 conducts, and is the network's value when it is cut off", () => {
    for (const law of ["pwl", "exponential-all"] as const) {
      const { samples, setup } = stepRun(law, 2, 4);
      const { eb, rb } = setup.c;
      let active = 0;
      let cut = 0;
      for (const p of samples) {
        if (p.tp65 === p.tp66) {
          active++;
          // Qn09 sources current: Rn38 ∥ Rn39 and the integrator together draw from tp65.
          expect((p.tp66 - eb) / rb + p.i06).toBeGreaterThanOrEqual(-1e-12);
        } else {
          cut++;
          // Cut off: tp65 is above the follower's level, and the integrator's current is all Rn38 ∥ Rn39's.
          expect(p.tp65).toBeGreaterThan(p.tp66);
          expect(Math.abs((eb - p.tp65) / rb - p.i06)).toBeLessThan(1e-9 * Math.max(1e-6, Math.abs(p.i06)));
        }
      }
      expect(active).toBeGreaterThan(0);
      expect(cut).toBeGreaterThan(0);
    }
  });
});

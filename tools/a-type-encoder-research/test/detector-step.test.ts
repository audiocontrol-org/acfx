import { describe, expect, test } from "bun:test";
import { createHash } from "node:crypto";
import type { Band } from "@/detector";
import { detectorCircuit, integratorStep, preIntegratorStep, restLevel, restState, type DetectorState } from "@/detector-step";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState } from "@/detector-exp";
import { diodePair, exponentialIntegratorStep, exponentialPreNetwork, integratorDiodes } from "@/detector-exp-network";

const H = 1 / 48000;

type StepLaw = "pwl" | "exponential-rectifier" | "exponential-all";
const STEP_H = 1 / 48000;

/** A burst that ramps up, holds, and stops dead (so Qn09 cuts off on the release), 6000 samples. */
function recordedDrive(n: number, peak: number): number {
  const env = n < 1500 ? n / 1500 : n < 3000 ? 1 : 0;
  return peak * env * Math.abs(Math.sin((2 * Math.PI * n) / 48));
}

interface StepSample {
  v10: number;
  i10: number;
  tp66: number;
  tp67: number;
  line: number;
  i06: number;
  tp65: number;
}

/** The law's step functions chained from rest over the recorded drive; every returned value per sample. */
function stepRun(law: StepLaw, band: Band, peak: number): { samples: StepSample[]; eb: number; rb: number } {
  const pwl = detectorCircuit(band, band <= 2 ? 2.981 : 2.954);
  const rect = law === "pwl" ? null : exponentialRectifier(band);
  const c = rect === null ? pwl : exponentialCircuit(pwl, rect);
  const pre = law === "exponential-all" ? exponentialPreNetwork(diodePair("1N914", "1N914")) : null;
  const dio = law === "exponential-all" ? integratorDiodes() : null;
  let state: DetectorState = rect === null ? restState(c) : exponentialRestState();
  const samples: StepSample[] = [];
  for (let i = 0; i < 6000; i++) {
    const s = recordedDrive(i, peak);
    const p = rect === null ? preIntegratorStep(c, state, s, STEP_H) : pre === null ? exponentialPreIntegratorStep(c, rect, state, s, STEP_H) : exponentialPreIntegratorStep(c, rect, state, s, STEP_H, pre);
    const l = dio === null ? integratorStep(c, state, p.tp66, STEP_H) : exponentialIntegratorStep(c, dio, state, p.tp66, STEP_H);
    state = { v10: p.v10, i10: p.i10, tp66: p.tp66, line: l.line, i06: l.i06 };
    samples.push({ v10: p.v10, i10: p.i10, tp66: p.tp66, tp67: p.tp67, line: l.line, i06: l.i06, tp65: l.tp65 });
  }
  return { samples, eb: c.eb, rb: c.rb };
}

/** sha256 of v10, i10, tp66, line, i06 per sample, as Float64 bytes. */
function existingOutputsSha256(samples: readonly StepSample[]): string {
  const out = new Float64Array(5 * samples.length);
  samples.forEach((p, i) => out.set([p.v10, p.i10, p.tp66, p.line, p.i06], 5 * i));
  return createHash("sha256").update(new Uint8Array(out.buffer, out.byteOffset, out.byteLength)).digest("hex");
}

/**
 * Recorded from the step functions before they returned tp67 and tp65 (at 41bb7ca), by the same
 * drive and chaining as stepRun. Any change to a bit of v10, i10, tp66, line or i06 moves a hash.
 */
const RECORDED_STEP_SHA256: readonly { law: StepLaw; band: Band; sha256: string }[] = [
  { law: "pwl", band: 2, sha256: "92820cf0234e4eec611d03d4a308d5dcc13b67cff05452984354e9013918696e" },
  { law: "pwl", band: 3, sha256: "abd4ce3f573b31a1329028ba9c77168f46c7c08a47a7a2f8df3511429d2230eb" },
  { law: "exponential-rectifier", band: 2, sha256: "4b53d27e476850a71e94ebdb8469e855d039a20223c83cebd939f06fc7f7d7cd" },
  { law: "exponential-rectifier", band: 3, sha256: "8f28690f69a3a38e09be101ab9cdd75dc4d0590a277c435ab1089eb76adbac0f" },
  { law: "exponential-all", band: 2, sha256: "2a83bff53a00f91971584354c885033164436b7f20c51c1412a917dfbdbfd3d6" },
  { law: "exponential-all", band: 3, sha256: "b4ae76893c5624f981feb37d61f39c82028bc9d11a92f3f3c4f000ca9257fa8b" },
];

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
    for (const r of RECORDED_STEP_SHA256) {
      expect({ law: r.law, band: r.band, sha256: existingOutputsSha256(stepRun(r.law, r.band, 4).samples) }).toEqual(r);
    }
  });

  test("tp67 is the rectifier node above tp66 by the pre-integrator's drop", () => {
    for (const law of ["pwl", "exponential-rectifier", "exponential-all"] as const) {
      const { samples } = stepRun(law, 2, 4);
      for (const p of samples) {
        expect(Number.isFinite(p.tp67)).toBe(true);
        // Current into Rn37 and Cn10 flows from tp67 through Rn36 (and Dn04-Dn05) to tp66.
        if (p.i10 > 1e-9) expect(p.tp67).toBeGreaterThan(p.tp66);
        if (p.i10 < -1e-9) expect(p.tp67).toBeLessThan(p.tp66);
      }
    }
  });

  test("tp65 equals tp66 while Qn09 conducts, and is the network's value when it is cut off", () => {
    for (const law of ["pwl", "exponential-all"] as const) {
      const { samples, eb, rb } = stepRun(law, 2, 4);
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

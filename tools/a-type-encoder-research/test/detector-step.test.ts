import { describe, expect, test } from "bun:test";
import { detectorCircuit, integratorStep, preIntegratorStep, restLevel, restState } from "@/detector-step";

const H = 1 / 48000;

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
});

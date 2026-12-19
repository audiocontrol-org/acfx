import { describe, expect, test } from "bun:test";
import type { Band } from "@/detector";
import { detectorCircuit, integratorStep, type DetectorCircuit } from "@/detector-step";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState } from "@/detector-exp";
import { diodePair, exponentialIntegratorStep, exponentialPreNetwork, integratorDiodes } from "@/detector-exp-network";
import { THERMAL_VOLTAGE, diodeCurrent, diodeModel } from "@/diode";
import { junctionIV } from "@/junction-newton";

const H = 1 / 48000;
const BANDS: readonly Band[] = [1, 2, 3, 4];
const circuit = (band: Band): DetectorCircuit => detectorCircuit(band, band <= 2 ? 2.981 : 2.954);

describe("exponential detector network (sensitivity)", () => {
  test("diodePair: current and voltage are inverse across reverse, zero and forward bias", () => {
    for (const pair of [diodePair("1N914", "1N914"), diodePair("1N914", "SFD108")]) {
      for (const v of [-0.5, -1e-6, 0, 1e-6, 0.3, 0.8, 1.2, 1.6]) {
        const i = pair.current(v);
        expect(Number.isFinite(i)).toBe(true);
        expect(Math.abs(pair.voltage(i) - v)).toBeLessThan(1e-12);
      }
      // -5 V cannot round-trip in doubles: the true current is -IS·(1 - e^-50) or closer, and the
      // next double above -IS already maps back to -3.55 V (1N914 pair) or -1.78 V (with the
      // SFD108). The current is returned to double resolution: within 2*EPSILON*IS (two ulp at IS) of -IS.
      const is = diodeModel("1N914").is;
      const deep = pair.current(-5);
      expect(Number.isFinite(deep)).toBe(true);
      expect(deep).toBeGreaterThan(-is);
      expect(Math.abs(deep + is)).toBeLessThanOrEqual(2 * Number.EPSILON * is);
      expect(Math.abs(pair.current(0))).toBeLessThan(1e-18);
      expect(pair.conductance(0.8)).toBeGreaterThan(pair.conductance(0.3));
    }
  });

  test("diodePair: a 1N914 pair at 0.1 mA drops twice one junction plus both RS", () => {
    const m = diodeModel("1N914");
    const pair = diodePair("1N914", "1N914");
    const v = pair.voltage(1e-4);
    let lo = 0;
    let hi = 2;
    for (let k = 0; k < 200; k++) {
      const mid = 0.5 * (lo + hi);
      if (diodeCurrent(m, mid) < 1e-4) lo = mid;
      else hi = mid;
    }
    const vj = 0.5 * (lo + hi);
    expect(Math.abs(v - (2 * vj + 2 * m.rs * 1e-4))).toBeLessThan(1e-9);
  });

  test("exponentialPreNetwork: at small currents it matches Rn36 alone", () => {
    const c = circuit(1);
    const pair = diodePair("1N914", "1N914");
    const pre = exponentialPreNetwork(pair);
    const p = 1e-4;
    const k = H / (2 * c.c10);
    const { i } = pre(c, p, 0, k);
    const rn36Only = p / (c.r36 + k + c.r37);
    expect(Math.abs(i - rn36Only)).toBeLessThan(1e-3 * Math.abs(rn36Only));
    // Against the linearised network the residue is the pair's curvature, not solver error: the
    // pair current is g0·x·(1 + x/(4·N·VT)) to second order, which shifts i by 1.1e-7 relative at
    // p = 1e-4 V. i matches the linear value plus that second-order term to 1e-9 relative.
    const g0 = pair.conductance(0);
    const g36 = 1 / c.r36 + g0;
    const r = k + c.r37;
    const linear = p / (1 / g36 + r);
    const x = p - r * linear;
    const secondOrder = (g0 * x * x) / (4 * diodeModel("1N914").n * THERMAL_VOLTAGE) / (1 + g36 * r);
    expect(Math.abs(i - (linear + secondOrder))).toBeLessThan(1e-9 * Math.abs(linear));
  });

  test("exponentialIntegratorStep: zero tp66 from rest stays at rest", () => {
    const d = integratorDiodes();
    for (const band of [1, 3] as const) {
      const out = exponentialIntegratorStep(circuit(band), d, exponentialRestState(), 0, H);
      expect(Math.abs(out.line)).toBeLessThan(1e-15);
      expect(Math.abs(out.i06)).toBeLessThan(1e-18);
    }
  });

  test("exponentialIntegratorStep: the result satisfies the trapezoidal KCL", () => {
    const d = integratorDiodes();
    for (const band of BANDS) {
      const c = circuit(band);
      const k = H / (2 * c.c06);
      const prev = exponentialRestState();
      const base = prev.line + k * prev.i06;
      for (const tp66 of [-2, -0.3, 0.001, 0.3, 0.9, 2]) {
        const out = exponentialIntegratorStep(c, d, prev, tp66, H);
        expect(Math.abs(out.line - (base + k * out.i06))).toBeLessThan(1e-12);
      }
      // Cut-off with non-zero history.
      const hist = { v10: 0, i10: 0, line: 1.5, i06: -1e-4, tp66: 0 };
      const out = exponentialIntegratorStep(c, d, hist, -1, H);
      expect(out.qn09Active).toBe(false);
      expect(Math.abs(out.line - (hist.line + k * hist.i06 + k * out.i06))).toBeLessThan(1e-12);
      expect(Math.abs(out.i06 - (c.eb - out.tp65) / c.rb)).toBeLessThan(1e-15);
    }
  });

  test("exponentialIntegratorStep: region conditions hold on attack and release steps", () => {
    const d = integratorDiodes();
    for (const band of BANDS) {
      const c = circuit(band);
      const attack = exponentialIntegratorStep(c, d, exponentialRestState(), 2, H);
      expect(attack.line).toBeGreaterThan(0);
      expect(attack.qn09Active).toBe(true);
      expect((2 - c.eb) / c.rb + attack.i06).toBeGreaterThanOrEqual(-1e-12);
      const release = exponentialIntegratorStep(c, d, { v10: 0, i10: 0, line: 2, i06: 0, tp66: 0 }, 0, H);
      expect(release.line).toBeGreaterThan(0);
      expect(release.line).toBeLessThan(2);
      expect(release.qn09Active).toBe(false);
      expect(release.tp65).toBeGreaterThanOrEqual(0 - 1e-12);
    }
  });

  test("exponentialIntegratorStep: in the diodes-off region it matches the PWL integrator", () => {
    const c = circuit(2);
    const prev = exponentialRestState();
    const exp = exponentialIntegratorStep(c, integratorDiodes(), prev, 0.01, H);
    const pwl = integratorStep(c, prev, 0.01, H);
    const dExp = exp.line - prev.line;
    const dPwl = pwl.line - prev.line;
    expect(Math.abs(dExp - dPwl)).toBeLessThanOrEqual(1e-2 * Math.abs(dPwl));
  });

  test("exponentialIntegratorStep: converges and moves continuously over a grid of states", () => {
    const d = integratorDiodes();
    for (const band of [1, 3] as const) {
      const c = circuit(band);
      for (let line = -1; line <= 4; line += 0.25) {
        for (const i06 of [-1e-4, 0, 1e-4]) {
          let last = NaN;
          for (let t = -1; t <= 5; t += 0.01) {
            const out = exponentialIntegratorStep(c, d, { v10: 0, i10: 0, line, i06, tp66: t }, t, H);
            if (!Number.isNaN(last)) expect(Math.abs(out.line - last)).toBeLessThan(5e-3);
            last = out.line;
          }
        }
      }
    }
  });

  test("exponentialPreIntegratorStep with the exponential pre-network converges and is monotone in drive", () => {
    const pre = exponentialPreNetwork(diodePair("1N914", "1N914"));
    for (const band of [1, 3] as const) {
      const r = exponentialRectifier(band);
      const c = exponentialCircuit(circuit(band), r);
      for (let v10 = -1; v10 <= 3; v10 += 0.5) {
        let last = -Infinity;
        for (let s = 0; s <= 15; s += 0.01) {
          const out = exponentialPreIntegratorStep(c, r, { v10, i10: 0, line: 0, i06: 0, tp66: v10 }, s, H, pre);
          expect(out.tp66).toBeGreaterThanOrEqual(last - 1e-12);
          last = out.tp66;
        }
      }
    }
  });

  test("a 1N914 (no ISR term) gives a number, not NaN, at a junction voltage whose ISR exponential overflows", () => {
    const m = diodeModel("1N914");
    expect(m.isr).toBe(0);
    for (const vj of [18.5, 25]) {
      expect(Number.isNaN(diodeCurrent(m, vj))).toBe(false);
      const j = junctionIV(m, vj);
      expect(Number.isNaN(j.i)).toBe(false);
      expect(Number.isNaN(j.g)).toBe(false);
    }
  });

  test("exponentialPreIntegratorStep with the exponential pre-network brackets a 36 V drive (exponential-all C3 run)", () => {
    const pre = exponentialPreNetwork(diodePair("1N914", "1N914"));
    for (const band of BANDS) {
      const r = exponentialRectifier(band);
      const c = exponentialCircuit(circuit(band), r);
      const v10 = 0.5174323054438107;
      const out = exponentialPreIntegratorStep(c, r, { v10, i10: 0, line: 0, i06: 0, tp66: v10 }, 36.189576841066405, H, pre);
      expect(Number.isFinite(out.tp66)).toBe(true);
    }
  });

  test("exponentialPreNetwork: di matches a central finite difference", () => {
    const pair = diodePair("1N914", "1N914");
    const pre = exponentialPreNetwork(pair);
    for (const band of [1, 3] as const) {
      const c = circuit(band);
      const k = H / (2 * c.c10);
      for (const p of [0.3, 1.0]) {
        const delta = 1e-6;
        const fd = (pre(c, p + delta, 0, k).i - pre(c, p - delta, 0, k).i) / (2 * delta);
        const { di } = pre(c, p, 0, k);
        expect(Math.abs(di - fd)).toBeLessThan(1e-5 * Math.abs(fd));
      }
    }
  });

  test("exponentialPreIntegratorStep with the exponential pre-network satisfies KCL at tp67 and Cn10", () => {
    const pair = diodePair("1N914", "1N914");
    for (const band of BANDS) {
      const r = exponentialRectifier(band);
      const c = exponentialCircuit(circuit(band), r);
      const prev = exponentialRestState();
      const k = H / (2 * c.c10);
      const base = prev.v10 + k * prev.i10;
      const s = 0.5;
      const out = exponentialPreIntegratorStep(c, r, prev, s, H, exponentialPreNetwork(pair));
      expect(Math.abs(out.v10 - (base + k * out.i10))).toBeLessThan(1e-15);
      expect(Math.abs(out.tp66 - (out.v10 + c.r37 * out.i10))).toBeLessThan(1e-15);
      // Recover tp67: x across Rn36 ∥ the pair carries i10, by bisection (monotone in x).
      let lo = -2;
      let hi = 2;
      for (let n = 0; n < 200; n++) {
        const mid = 0.5 * (lo + hi);
        if (mid / c.r36 + pair.current(mid) < out.i10) lo = mid;
        else hi = mid;
      }
      const p = out.tp66 + 0.5 * (lo + hi);
      const u = r.anodeBiasV;
      const kcl = diodeCurrent(r.diode, u + s - p) + diodeCurrent(r.diode, u - s - p) - (p - c.e35) / c.r35 - out.i10;
      // tp67 is solved to 1e-13 V; times the rectifier and network conductances (under 1e-3 S)
      // that bounds the KCL residual by 1e-16 A.
      expect(out.i10).toBeGreaterThan(0);
      expect(Math.abs(kcl)).toBeLessThan(1e-16);
    }
  });
});

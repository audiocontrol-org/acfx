import { describe, expect, test } from "bun:test";
import type { Band } from "@/detector";
import { detectorCircuit, integratorStep, type DetectorCircuit } from "@/detector-step";
import { exponentialRestState } from "@/detector-exp";
import { diodePair, exponentialIntegratorStep, exponentialPreNetwork, integratorDiodes } from "@/detector-exp-network";
import { THERMAL_VOLTAGE, diodeCurrent, diodeModel } from "@/diode";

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
      // SFD108). The current is returned to double resolution: within one ulp of -IS.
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
      if (!release.qn09Active) expect(release.tp65).toBeGreaterThanOrEqual(0 - 1e-12);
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
});

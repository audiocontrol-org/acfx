import { describe, expect, test } from "bun:test";
import type { TransferFunction } from "@/analog";
import { bandLimitOfFilter, pointError } from "@/band-limit";

const UNITY: TransferFunction = { num: [1], den: [1] };
const DELAY = { b: [0, 1], a: [1] };

describe("band limit on cases with known answers", () => {
  test("a one-sample delay against unity reaches 1 deg at fs/360 (133.33 Hz at 48 kHz)", () => {
    const r = bandLimitOfFilter(UNITY, DELAY, 48000, 0.1, 1);
    expect(Math.abs(r.limitHz - 48000 / 360)).toBeLessThan(0.02);
    expect(r.worstAbove.magDb).toBeLessThan(1e-9);
    expect(Math.abs(r.worstAbove.phaseDeg - (360 * 20000) / 48000)).toBeLessThan(1e-6);
  });

  test("a two-tap magnitude ramp crosses 0.5 dB where cos(w) = (1.22 - 10^0.05)/0.22", () => {
    const filter = { b: [1.1, -0.1], a: [1] };
    const fs = 48000;
    const w = Math.acos((1.22 - Math.pow(10, 0.05)) / 0.22);
    const r = bandLimitOfFilter(UNITY, filter, fs, 0.5, 90);
    expect(Math.abs(r.limitHz - (w * fs) / (2 * Math.PI))).toBeLessThan(0.02);
    expect(pointError(UNITY, filter, fs, r.limitHz).magDb).toBeLessThanOrEqual(0.5);
    expect(pointError(UNITY, filter, fs, r.limitHz + 0.05).magDb).toBeGreaterThan(0.5);
  });

  test("a filter that never leaves the allowance has the whole band, and one that fails at 20 Hz has none", () => {
    expect(bandLimitOfFilter(UNITY, { b: [1], a: [1] }, 48000, 0.1, 1).limitHz).toBe(20000);
    const none = bandLimitOfFilter(UNITY, DELAY, 48000, 0.1, 0.1);
    expect(none.limitHz).toBe(0);
    expect(none.worstAbove.phaseDeg).toBeGreaterThan(100);
  });
});

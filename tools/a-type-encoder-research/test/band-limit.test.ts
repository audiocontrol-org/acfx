import { describe, expect, test } from "bun:test";
import type { TransferFunction } from "@/analog";
import { bandLimitOfFilter, pointError, worstBetween } from "@/band-limit";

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

  test("worst-above resolves a 0.14 Hz-wide notch between log-grid points", () => {
    // Zeros at radius 0.99999 (width (1 - r)·fs/π = 0.14 Hz) at 13423.37 Hz, poles at 0.999:
    // a notch tens of dB deep, far narrower than a 1000-point log grid's spacing there (~4 Hz).
    const fs = 44100;
    const theta = (2 * Math.PI * 13423.37) / fs;
    const [rz, rp] = [0.99999, 0.999];
    const filter = {
      b: [1, -2 * rz * Math.cos(theta), rz * rz],
      a: [1, -2 * rp * Math.cos(theta), rp * rp],
    };
    let deepest = 0;
    for (let f = 13420; f <= 13427; f += 0.001) deepest = Math.max(deepest, pointError(UNITY, filter, fs, f).magDb);
    expect(deepest).toBeGreaterThan(30);
    const r = bandLimitOfFilter(UNITY, filter, fs, 0.5, 2);
    expect(r.limitHz).toBeLessThan(13423.37);
    expect(r.worstAbove.magDb).toBeGreaterThan(deepest - 0.05);
    expect(worstBetween(UNITY, filter, fs, 1000).magDb).toBeGreaterThan(deepest - 0.05);
  });

  test("a filter that never leaves the allowance has the whole band, and one that fails at 20 Hz has none", () => {
    expect(bandLimitOfFilter(UNITY, { b: [1], a: [1] }, 48000, 0.1, 1).limitHz).toBe(20000);
    const none = bandLimitOfFilter(UNITY, DELAY, 48000, 0.1, 0.1);
    expect(none.limitHz).toBe(0);
    expect(none.worstAbove.phaseDeg).toBeGreaterThan(100);
  });
});

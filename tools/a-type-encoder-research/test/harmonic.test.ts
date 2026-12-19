import { describe, expect, test } from "bun:test";
import { harmonicAmplitude } from "@/harmonic";

const P = 64;

describe("harmonicAmplitude", () => {
  test("is the peak amplitude of harmonic k of a synthetic sine over whole cycles", () => {
    const n = 20 * P;
    const x = new Float64Array(n).map(
      (_, i) => 0.7 + 0.004724 * Math.sin((2 * Math.PI * i) / P + 0.3) + 0.000046 * Math.cos((2 * Math.PI * 2 * i) / P - 1.1),
    );
    expect(harmonicAmplitude(x, 1, P)).toBeCloseTo(0.004724, 12);
    expect(harmonicAmplitude(x, 2, P)).toBeCloseTo(0.000046, 12);
    expect(harmonicAmplitude(x, 3, P)).toBeLessThan(1e-15);
  });

  test("refuses a window that is not whole cycles, and a harmonic at or above Nyquist", () => {
    expect(() => harmonicAmplitude(new Float64Array(P + 1), 1, P)).toThrow(/whole/);
    expect(() => harmonicAmplitude(new Float64Array(0), 1, P)).toThrow(/whole/);
    expect(() => harmonicAmplitude(new Float64Array(P), 32, P)).toThrow(/harmonic/);
    expect(() => harmonicAmplitude(new Float64Array(P), 0, P)).toThrow(/harmonic/);
    expect(() => harmonicAmplitude(new Float64Array(P), 1.5, P)).toThrow(/harmonic/);
  });
});

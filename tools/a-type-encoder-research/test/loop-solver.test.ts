import { describe, expect, test } from "bun:test";
import { bilinear } from "@/bilinear";
import { detectorChain } from "@/detector";
import { runExactClosedLoop, runInstantaneousLoop, solveIncreasing, testSignal } from "@/loop-solver";

describe("per-sample monotone solve", () => {
  test("a linear equation is solved exactly by the first Newton step", () => {
    const r = solveIncreasing((c) => ({ value: 3 * c - 6, slope: 3 }), 0, 1e-12);
    expect(r.value).toBeCloseTo(2, 14);
    expect(r.iterations).toBeLessThanOrEqual(2);
  });

  test("a non-linear increasing equation converges to tolerance", () => {
    const r = solveIncreasing((c) => ({ value: c + c * c * c - 3, slope: 1 + 3 * c * c }), 0, 1e-12);
    expect(Math.abs(r.value + r.value ** 3 - 3)).toBeLessThan(1e-11);
    expect(r.value).toBeGreaterThan(1.2);
    expect(r.value).toBeLessThan(1.22);
    expect(r.iterations).toBeLessThan(20);
  });

  test("a function that is not increasing throws instead of returning a guess", () => {
    expect(() => solveIncreasing((c) => ({ value: -c - 1, slope: -1 }), 0, 1e-12)).toThrow(/increasing/);
  });

  test("an equation with no root throws", () => {
    expect(() => solveIncreasing((c) => ({ value: Math.atan(c) + 2, slope: 1 / (1 + c * c) }), 0, 1e-12)).toThrow(/root/);
  });
});

describe("instantaneous loop against the exact discrete closed loop", () => {
  test("the solved loop matches bilinear(C) to rounding at T0 = 100 in the fast-attack state", () => {
    const hd = bilinear(detectorChain(3, "fast-attack"), 44100);
    const u = testSignal(4096);
    const solved = runInstantaneousLoop(hd, 100, u);
    const exact = runExactClosedLoop(hd, 100, u);
    let worst = 0;
    for (let n = 0; n < u.length; n++) worst = Math.max(worst, Math.abs((solved.output[n] ?? 0) - (exact[n] ?? 0)));
    expect(worst).toBeLessThan(1e-12);
    expect(solved.maxIterations).toBeLessThanOrEqual(3);
  });

  test("the test signal is deterministic and holds a step", () => {
    const a = testSignal(64);
    expect(a).toEqual(testSignal(64));
    expect(a[0]).not.toBe(0);
  });
});

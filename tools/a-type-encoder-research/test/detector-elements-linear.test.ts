// The solve module's in-place dense solve against junction-newton.ts's solveLinear: the same
// scaled partial pivoting in the same order, so the same doubles. A singular matrix is reported,
// not thrown.
import { describe, expect, test } from "bun:test";
import { denseScratch, solveDenseInPlace } from "@/detector-elements-solve";
import { solveLinear } from "@/junction-newton";
import { rng } from "./detector-elements-helpers";

describe("the in-place dense solve", () => {
  test("gives solveLinear's solution bit for bit on random systems of 1 to 13 unknowns", () => {
    const rand = rng(77);
    let systems = 0;
    for (let n = 1; n <= 13; n++) {
      const s = denseScratch(n);
      for (let t = 0; t < 60; t++) {
        // Entries over many decades, as the elements' mixed ampere and volt rows have.
        const a = Array.from({ length: n }, () => Array.from({ length: n }, () => (rand() - 0.5) * 10 ** (8 * rand() - 6)));
        const b = Array.from({ length: n }, () => (rand() - 0.5) * 10 ** (4 * rand() - 2));
        a.forEach((r, i) => r.forEach((v, j) => (s.a[i * n + j] = v)));
        b.forEach((v, i) => (s.b[i] = v));
        const want = solveLinear(a.map((r) => [...r]), [...b], "reference");
        expect(solveDenseInPlace(s)).toBe(-1);
        expect(Array.from(s.x)).toEqual(want);
        systems++;
      }
    }
    expect(systems).toBe(13 * 60);
  });

  test("reports a singular or non-finite matrix by the column whose pivot fails (−1 when solved)", () => {
    const s = denseScratch(3);
    s.a.set([1, 2, 3, 2, 4, 6, 0, 1, 1]);
    s.b.set([1, 2, 3]);
    // Rows 1 and 2 are dependent: column 2's pivot is zero after the elimination.
    expect(solveDenseInPlace(s)).toBe(2);
    s.a.set([1, 0, 0, 0, Infinity, 0, 0, 0, 1]);
    s.b.set([1, 2, 3]);
    expect(solveDenseInPlace(s)).toBe(1);
    s.a.set([1, 0, 0, 0, NaN, 0, 0, 0, 1]);
    s.b.set([1, 2, 3]);
    expect(solveDenseInPlace(s)).toBe(1);
  });
});

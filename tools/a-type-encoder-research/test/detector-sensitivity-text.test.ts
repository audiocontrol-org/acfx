import { describe, expect, test } from "bun:test";
import { c3MeanPairLine, c6PairLines, type CheckPair } from "@/detector-sensitivity-text";
import type { CellCheck, CurveCheck } from "@/plausibility-check";

function cell(id: string, error: number | null, tolerance: number | null): CellCheck {
  return { id, acfx: error, fixture: 0, error, tolerance, aboveBandLimit: false, note: "" };
}

function check(cells: CellCheck[]): CurveCheck {
  return { curve: "C", quantity: "q", unit: "dB", cells };
}

describe("the sensitivity report's pairs (the elements plan, Task 11)", () => {
  test("C3 stock mean error per level: base / with the elements and the change, each level's mean over its cells", () => {
    const base = check([cell("stock 1000 Hz -45 dBV", -1, 0.5), cell("stock 2000 Hz -45 dBV", -2, 0.5), cell("stock 1000 Hz -40 dBV", -3, 0.5)]);
    const withElements = check([cell("stock 1000 Hz -45 dBV", -0.5, 0.5), cell("stock 2000 Hz -45 dBV", -0.75, 0.5), cell("stock 1000 Hz -40 dBV", -3.25, 0.5)]);
    const p: CheckPair = { baseId: "block-model", withElementsId: "block-model-with-elements", base, withElements };
    // Means: -45 dBV: base -1.5, with -0.625 (change +0.875); -40 dBV: base -3, with -3.25 (change -0.25).
    expect(c3MeanPairLine(p, [-45, -40])).toBe("  block-model / block-model-with-elements: -45 dBV -1.500 / -0.625 (+0.875); -40 dBV -3.000 / -3.250 (-0.250) dB");
    expect(() => c3MeanPairLine(p, [-30])).toThrow(/no cells with an error at -30 dBV/);
  });

  test("C6 per judged cell: the base's judged cells in its order, base / with the elements per pair", () => {
    const a = check([cell("x t10", 1.5, 10), cell("x t90", 2, null), cell("y t10", null, 10)]);
    const b = check([cell("y t10", -4, 10), cell("x t10", 3.25, 10), cell("x t90", 9, null)]);
    const c = check([cell("x t10", 7, 10), cell("y t10", 8, 10)]);
    const pairs: CheckPair[] = [
      { baseId: "a", withElementsId: "a-with-elements", base: a, withElements: b },
      { baseId: "c", withElementsId: "c-with-elements", base: c, withElements: a },
    ];
    expect(c6PairLines(pairs)).toEqual([
      "  x t10: 1.500 / 3.250, 7.000 / 1.500",
      "  y t10: none / -4.000, 8.000 / none",
    ]);
    expect(() => c6PairLines([{ baseId: "a", withElementsId: "w", base: a, withElements: check([cell("x t10", 0, 10)]) }])).toThrow(/C6 w has no cell y t10/);
    expect(() => c6PairLines([])).toThrow(/no pairs/);
  });
});

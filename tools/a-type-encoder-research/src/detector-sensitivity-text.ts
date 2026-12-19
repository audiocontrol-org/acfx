// Sensitivity only: not scored, not adopted, not used to tune. Text for the detector sensitivity
// report's pairs (scripts/detector-sensitivity.ts; the elements plan
// docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md, Task 11): each variant with
// the detector's omitted elements printed beside its base, C3 stock mean error per level and C6
// error per judged cell. Formatting only: every figure comes from C3 and C6, whose rules are
// unchanged; nothing here scores or reads.
//
// Omitted: nothing is modelled here.
import type { CurveCheck } from "@/plausibility-check";
import { f3 } from "@/plausibility-text";
import { meanAt } from "@/detector-variants";

/** One variant with the elements beside its base: ids and their C3 stock or C6 checks. */
export interface CheckPair {
  baseId: string;
  withElementsId: string;
  base: CurveCheck;
  withElements: CurveCheck;
}

/** C3 stock mean error per level, base / with the elements, then the base-to-counterpart change. */
export function c3MeanPairLine(p: CheckPair, levels: readonly number[]): string {
  const at = levels.map((l) => {
    const b = meanAt(p.base, l);
    const w = meanAt(p.withElements, l);
    const d = w - b;
    return `${l} dBV ${f3(b)} / ${f3(w)} (${d >= 0 ? "+" : ""}${f3(d)})`;
  });
  return `  ${p.baseId} / ${p.withElementsId}: ${at.join("; ")} dB`;
}

/**
 * C6 per judged cell (the base's judged cells, in its order): base / with the elements, per pair.
 * Throws when a pair's check lacks one of those cells.
 */
export function c6PairLines(pairs: readonly CheckPair[]): string[] {
  const first = pairs[0];
  if (first === undefined) throw new Error("c6PairLines: no pairs");
  const cellOf = (check: CurveCheck, id: string, which: string): number | null => {
    const c = check.cells.find((x) => x.id === id);
    if (c === undefined) throw new Error(`C6 ${which} has no cell ${id}`);
    return c.error;
  };
  return first.base.cells.filter((c) => c.tolerance !== null).map((cell) =>
    `  ${cell.id}: ${pairs.map((p) => `${f3(cellOf(p.base, cell.id, p.baseId))} / ${f3(cellOf(p.withElements, cell.id, p.withElementsId))}`).join(", ")}`);
}

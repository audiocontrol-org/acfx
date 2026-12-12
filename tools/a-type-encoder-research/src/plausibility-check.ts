// The common shape of a plausibility check: one cell per fixture value compared, its error
// against the approved tolerance, and a summary. These are agreement checks: no parameter of
// the block model was fitted to C1-C6 (the gain law was fitted to the gain-stage sweep only).
import { column, type Cell, type FixtureSeries, type Tolerance } from "@/fixtures";

export interface CellCheck {
  id: string;
  acfx: number | null;
  fixture: number;
  /** acfx − fixture (wrapped into (−180, 180] for phases); null when acfx has no value. */
  error: number | null;
  /** The approved ± tolerance that applies, or null when the cell is reported only. */
  tolerance: number | null;
  /** Above the 48 kHz filter-share band limit (validation-method.md proposal). */
  aboveBandLimit: boolean;
  note: string;
}

export interface CurveCheck {
  curve: string;
  quantity: string;
  unit: string;
  cells: CellCheck[];
}

export interface CheckSummary {
  judged: number;
  passed: number;
  failed: number;
  /** The judged cell with the largest |error| (a missing acfx value counts as the worst). */
  worst: CellCheck | null;
  reportedOnly: number;
  /** The same counts with the cells above the band limit reported, not judged. */
  withinBandLimit: { judged: number; failed: number; worst: CellCheck | null };
}

export function passes(c: CellCheck): boolean {
  if (c.tolerance === null) throw new Error(`cell ${c.id} has no tolerance`);
  return c.error !== null && Math.abs(c.error) <= c.tolerance;
}

function worstOf(cells: readonly CellCheck[]): CellCheck | null {
  let worst: CellCheck | null = null;
  for (const c of cells) {
    if (worst === null) worst = c;
    else if (c.error === null) worst = worst.error === null ? worst : c;
    else if (worst.error !== null && Math.abs(c.error) > Math.abs(worst.error)) worst = c;
  }
  return worst;
}

export function summarise(check: CurveCheck): CheckSummary {
  const judged = check.cells.filter((c) => c.tolerance !== null);
  const failed = judged.filter((c) => !passes(c));
  const inBand = judged.filter((c) => !c.aboveBandLimit);
  return {
    judged: judged.length,
    passed: judged.length - failed.length,
    failed: failed.length,
    worst: worstOf(judged),
    reportedOnly: check.cells.length - judged.length,
    withinBandLimit: { judged: inBand.length, failed: inBand.filter((c) => !passes(c)).length, worst: worstOf(inBand) },
  };
}

export function wrapDegrees(d: number): number {
  let x = ((d + 180) % 360 + 360) % 360 - 180;
  if (x === -180) x = 180;
  return x;
}

export function numbers(series: FixtureSeries, name: string): number[] {
  return column(series, name).map((c: Cell, i: number) => {
    if (typeof c !== "number") throw new Error(`${series.label}: ${name}[${i}] must be a number, got ${String(c)}`);
    return c;
  });
}

export function plusMinus(t: Tolerance | undefined, what: string): number {
  if (t === undefined || t.plusMinus === null) throw new Error(`no approved ± tolerance for ${what}`);
  return t.plusMinus;
}

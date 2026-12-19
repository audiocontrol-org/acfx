// Text helpers shared by the plausibility report (scripts/plausibility.ts) and the detector
// sensitivity report (scripts/detector-sensitivity.ts).
import type { CurveCheck } from "@/plausibility-check";

/** Three decimals, or "none" for a missing value. */
export function f3(x: number | null): string {
  return x === null ? "none" : x.toFixed(3);
}

/**
 * Mean and worst error per level for a C3 variant's gain cells (where the disagreement lies),
 * as report lines ending with a blank line.
 */
export function c3ByLevelLines(check: CurveCheck, variant: string): string[] {
  const byLevel = new Map<number, number[]>();
  for (const c of check.cells) {
    const m = /^(\S+) (\S+) Hz (\S+) dBV$/.exec(c.id);
    if (m === null || m[1] !== variant || c.error === null) continue;
    const level = Number(m[3]);
    byLevel.set(level, [...(byLevel.get(level) ?? []), c.error]);
  }
  const lines = [`  ${variant} gain error against level (all frequencies): level mean worst`];
  for (const [level, errs] of [...byLevel.entries()].sort((a, b) => a[0] - b[0])) {
    const worst = errs.reduce((a, b) => (Math.abs(b) > Math.abs(a) ? b : a), 0);
    lines.push(`    ${level} ${f3(errs.reduce((a, b) => a + b, 0) / errs.length)} ${f3(worst)}`);
  }
  lines.push("");
  return lines;
}

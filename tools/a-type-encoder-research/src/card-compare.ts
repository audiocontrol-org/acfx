import type { CardValue, Semiconductor } from "@/card-values";

/**
 * Compare our entries with the ones read from audio-circuits. One line per mismatch;
 * a designator absent from `theirs` is a mismatch. Designators only in `theirs` are not.
 */
export function compareValues(
  ours: ReadonlyMap<string, CardValue>,
  theirs: ReadonlyMap<string, CardValue>,
): string[] {
  const lines: string[] = [];
  for (const [designator, mine] of ours) {
    const other = theirs.get(designator);
    if (other === undefined) {
      lines.push(`${designator}: not found in audio-circuits`);
      continue;
    }
    const diffs: string[] = [];
    if (mine.value !== other.value) diffs.push(`value ${mine.value} vs ${other.value}`);
    if (mine.unit !== other.unit) diffs.push(`unit ${mine.unit} vs ${other.unit}`);
    if (mine.tolerance !== other.tolerance) diffs.push(`tolerance ${mine.tolerance} vs ${other.tolerance}`);
    if (mine.evidenceClass !== other.evidenceClass) {
      diffs.push(`evidence class ${mine.evidenceClass} vs ${other.evidenceClass}`);
    }
    if (mine.method !== other.method) diffs.push(`method ${mine.method} vs ${other.method}`);
    if (diffs.length > 0) lines.push(`${designator}: ${diffs.join("; ")}`);
  }
  return lines;
}

export function compareSemiconductors(
  ours: readonly Semiconductor[],
  theirs: readonly Semiconductor[],
): string[] {
  const lines: string[] = [];
  const byDesignator = new Map(theirs.map((s) => [s.designator, s]));
  for (const mine of ours) {
    const other = byDesignator.get(mine.designator);
    if (other === undefined) {
      lines.push(`${mine.designator}: not found in audio-circuits`);
      continue;
    }
    if (mine.type !== other.type) lines.push(`${mine.designator}: type ${mine.type} vs ${other.type}`);
    else if (mine.evidenceClass !== other.evidenceClass) {
      lines.push(`${mine.designator}: evidence class ${mine.evidenceClass} vs ${other.evidenceClass}`);
    }
  }
  return lines;
}

/**
 * The reason to refuse an audit, or null when the checkout is the audited revision and
 * circuits/cat22 has no local changes. `dirty` is the output of
 * `git status --porcelain -- circuits/cat22`.
 */
export function checkRevision(head: string, dirty: string, auditCommit: string): string | null {
  if (head.trim() !== auditCommit) {
    return `checkout HEAD ${head.trim()} is not the audited commit ${auditCommit}`;
  }
  if (dirty.trim() !== "") {
    return `circuits/cat22 has local changes in the checkout:\n${dirty.trim()}`;
  }
  return null;
}

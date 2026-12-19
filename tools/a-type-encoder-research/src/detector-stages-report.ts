// Text formatting for the detector-stages comparison report (scripts/detector-stages-comparison.ts;
// plan docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md, Task 6).
// Formatting, and the plan Task 6 Step 2 check's parser. Every figure, agreement and reading comes
// from the comparison modules (detector-stages-comparison.ts, -rules.ts, -closed-loop.ts); nothing
// here scores or reads. The one computation beyond formatting: the "near the boundary" mark on the
// unscored sizes (the R2 anode-bias gain effect and the R3 omissions' gain effects), within ±50% of
// the 0.25 dB screen they are stated beside (decision 4, "Raw figures"). It marks a size, not a verdict.
import { nearBoundary, type DrivenLevel } from "@/control-voltage-comparison";
import type { Band } from "@/detector";
import {
  DISCRIMINATING_FROM_V,
  eligibleCounts,
  NOT_DISCRIMINATING,
  STAGE_LIMIT_DB,
  type ClosedLoopRow,
  type Counts,
  type IntegratorRow,
  type OmissionRow,
  type ReplayGainRow,
  type ReplayStageRow,
  type RowKind,
  type ScoredRow,
} from "@/detector-stages-comparison";

export const mv = (volts: number): string => (volts * 1e3).toFixed(4);
export const signed = (v: number, d: number): string => `${v >= 0 ? "+" : ""}${v.toFixed(d)}`;
export const smv = (volts: number): string => signed(volts * 1e3, 4);
/** Seam figures, which can be a few µV: mV to 6 decimals. */
export const smv6 = (volts: number): string => signed(volts * 1e3, 6);
export const near = (b: boolean | null): string => (b === true ? " [near the boundary]" : "");
const yn = (b: boolean | null): string => (b === null ? "not scored" : b ? "agrees" : "does not agree");
/** A gain difference in dB as the percentage change of the gain ratio. */
export const dbPercent = (db: number): string => `${signed(100 * (10 ** (db / 20) - 1), 2)} %`;
export const cellName = (r: { band: Band; inputDbv: DrivenLevel }): string => `${r.inputDbv} dBV band ${r.band}`;

/**
 * The lines of a plan section, from the first line starting with startPrefix up to (not including)
 * the first later line starting with endPrefix, trailing blank lines dropped. Throws when either is
 * missing.
 */
export function planSection(planLines: readonly string[], startPrefix: string, endPrefix: string, planPath: string): string[] {
  const start = planLines.findIndex((l) => l.startsWith(startPrefix));
  const endRel = start < 0 ? -1 : planLines.slice(start + 1).findIndex((l) => l.startsWith(endPrefix));
  if (start < 0 || endRel < 0) throw new Error(`plan section ("${startPrefix}" up to "${endPrefix}") not found in ${planPath}`);
  const section = planLines.slice(start, start + 1 + endRel);
  while (section.length > 0 && section[section.length - 1] === "") section.pop();
  return section;
}

/** Each "**Operator, 2026-12-14:**" note in the lines, from its marker to the end of its line. */
export function operatorNotes(lines: readonly string[]): string[] {
  const marker = "**Operator, 2026-12-14:**";
  return lines.flatMap((l) => {
    const i = l.indexOf(marker);
    return i < 0 ? [] : [l.slice(i)];
  });
}

/** R1: one line per splitter output, both model gains, the reading as decision 4 states it. */
export function gainCellLines(rows: readonly ReplayGainRow[]): string[] {
  return (["emitter", "collector"] as const).map((output) => {
    const pair = rows.filter((r) => r.output === output);
    const [first] = pair;
    if (first === undefined) throw new Error(`gainCellLines: no ${output} rows`);
    const parts = pair.map((r) =>
      `${r.model} ${r.modelGainDb.toFixed(4)} dB, difference ${signed(r.differenceDb, 4)} dB (${dbPercent(r.differenceDb)}), ${yn(r.agrees)}${near(r.nearBoundary)}`);
    const tail = first.excluded !== null ? ` (excluded: ${first.excluded})` : `; reading: ${first.reading ?? "none"}`;
    return `      ${output}: card ${first.cardGainDb.toFixed(4)} dB; ${parts.join("; ")}${tail}`;
  });
}

/** R2: one line per replayed node. */
export function rectifierRowLine(r: ReplayStageRow): string {
  const ratio = r.ruleRatio === null ? "null" : r.ruleRatio.toFixed(4);
  const status = r.excluded !== null ? `excluded: ${r.excluded}` : `${yn(r.agrees)}${near(r.nearBoundary)}; reading: ${r.reading ?? "none"}`;
  return `      ${r.node}: model rise ${mv(r.modelRiseVolts)} mV; card rise ${mv(r.cardRiseVolts)} mV; difference ${smv(r.differenceVolts)} mV (${signed(r.differencePercent, 2)} %); ` +
    `model last-window change ${smv(r.modelLastWindowChangeVolts)} mV; line-equivalent ${smv(r.lineEquivalentVolts)} mV; gain effect ${signed(r.gainEffectDb, 4)} dB; ` +
    `rule (ii) ${r.rule}, ratio ${ratio}, ${r.ruleAgrees ? "within" : "outside"} (descriptive); ${status}` +
    (r.omissionNote === null ? "" : `; note: includes the Qn09 base-current omission (R3): line-equivalent ${smv(r.omissionNote.lineEquivalentVolts)} mV, ` +
      `gain effect ${signed(r.omissionNote.gainEffectDb, 4)} dB`);
}

/** R2: the anode-bias estimate beside the cell's rows (the same for both nodes). */
export function anodeBiasLine(r: ReplayStageRow): string {
  return `      anode-bias estimate (unscored): driven ${mv(r.anodeBiasVolts)} mV, zero-signal ${mv(r.anodeBiasZeroSignalVolts)} mV, ` +
    `increment ${smv(r.anodeBiasIncrementVolts)} mV (${signed((100 * r.anodeBiasIncrementVolts) / r.cardRiseVolts, 2)} % of the card's tp67 rise); ` +
    `line-equivalent ${smv(r.anodeBiasLineEquivalentVolts)} mV; gain effect ${signed(r.anodeBiasGainEffectDb, 4)} dB beside the ${STAGE_LIMIT_DB} dB screen${near(nearBoundary(r.anodeBiasGainEffectDb, STAGE_LIMIT_DB))}`;
}

/** R3: one omission, unscored, its gain effect a size beside the screen. */
export function omissionLine(o: OmissionRow): string {
  return `      ${o.omission}: card transfer ${o.cardTransfer.toFixed(6)} (model 1; ${signed(100 * (o.cardTransfer - 1), 3)} %); line-equivalent ${smv(o.lineEquivalentVolts)} mV; ` +
    `gain effect ${signed(o.gainEffectDb, 4)} dB beside the ${STAGE_LIMIT_DB} dB screen (a size, not a verdict)${near(nearBoundary(o.gainEffectDb, STAGE_LIMIT_DB))}`;
}

/** R3: the integrator replay under one law, beside the card's control ripple. No reading. */
export function integratorLines(r: IntegratorRow): string[] {
  const seam = `seam step ${smv6(r.seam.seamStep)} mV, periodic step ${smv6(r.seam.periodicStep)} mV, departure ${(r.seam.departure * 1e3).toFixed(6)} mV` +
    (r.seam.periodicStep === 0 ? "" : ` (${((100 * r.seam.departure) / Math.abs(r.seam.periodicStep)).toFixed(2)} % of the periodic step)`);
  return [
    `      ${r.law}: line rise ${mv(r.lineRiseVolts)} mV (not scored: the control-line leak); ripple min ${smv(r.lineMinVolts)} mV, max ${smv(r.lineMaxVolts)} mV, ` +
      `peak-to-peak ${mv(r.lineRippleVolts)} mV; 2 kHz ${mv(r.line2kHzVolts)} mV; last-window change ${smv(r.lineLastWindowChangeVolts)} mV (${r.lineStable ? "stable" : "not stable"}); ` +
      `Qn09 cut off in ${r.qn09CutOffSamples} of 128000 samples`,
    `        card control: min ${smv(r.cardControlMinRiseVolts)} mV, max ${smv(r.cardControlMaxRiseVolts)} mV (less its zero-signal mean), peak-to-peak ${mv(r.cardControlRippleVolts)} mV; ` +
      `1 kHz ${mv(r.cardControl1kHzVolts)} mV, 2 kHz ${mv(r.cardControl2kHzVolts)} mV; follower trace ${seam}${r.seamFlag === null ? "" : ` [${r.seamFlag}: reported, not excluded]`}`,
  ];
}

/** (C): one line per row. modelLineMeanVolts is the line rise plus the band's baselineControlV, for the line rise row. */
export function closedLoopRowLine(r: ClosedLoopRow, modelLineMeanVolts: number): string {
  const status = r.excluded !== null ? `excluded: ${r.excluded}` : `${yn(r.agrees)}${near(r.nearBoundary)}`;
  switch (r.kind) {
    case "mix":
      return `      Thevenin mix: model ${r.modelDbv.toFixed(4)} dBV (${mv(10 ** (r.modelDbv / 20))} mV); card ${r.cardDbv.toFixed(4)} dBV (${mv(10 ** (r.cardDbv / 20))} mV); ` +
        `difference ${signed(r.differenceDb, 4)} dB (${dbPercent(r.differenceDb)}); ${status} (reported, not read)`;
    case "gain":
      return `      ${r.quantity}: model ${r.modelDb.toFixed(4)} dB (the variant's gain by definition, ${r.definedGainDb.toFixed(4)} dB: drive = gain·mix); ` +
        `card ${r.cardDb.toFixed(4)} dB; difference ${signed(r.differenceDb, 4)} dB (${dbPercent(r.differenceDb)}); ${status} (reported, not read)`;
    case "rise": {
      const ratio = r.ruleRatio === null ? "null" : r.ruleRatio.toFixed(4);
      const mean = r.quantity === "line rise" ? `; model line mean ${modelLineMeanVolts.toFixed(6)} V` : "";
      const mark = r.reading === null ? "" : `; ${r.reading}`;
      return `      ${r.quantity}: model ${mv(r.model)} mV; card ${mv(r.card)} mV; difference ${smv(r.difference)} mV (${signed(r.differencePercent, 2)} %); ` +
        `line-equivalent ${smv(r.lineEquivalentVolts)} mV; gain effect ${signed(r.gainEffectDb, 4)} dB; rule (ii) ${r.rule}, ratio ${ratio}, ` +
        `${r.ruleAgrees ? "within" : "outside"} (descriptive); ${status} (reported, not read)${mark}${mean}`;
    }
    case "constructed":
      return `      ${r.quantity}: model ${r.model.toFixed(6)}; card ${r.card.toFixed(6)}; difference ${signed(r.difference, 6)} (${signed(r.differencePercent, 2)} %); ` +
        `line-equivalent ${smv(r.lineEquivalentVolts)} mV; gain effect ${signed(r.gainEffectDb, 4)} dB; ` +
        (r.excluded !== null ? `excluded: ${r.excluded}` : `reading: ${r.reading ?? "none"}`);
    case "transfer":
      return `      ${r.quantity}: model ${r.model.toFixed(6)}; card ${r.card.toFixed(6)}; difference ${signed(r.difference, 6)} (${signed(r.differencePercent, 2)} %); ` +
        `line-equivalent ${smv(r.lineEquivalentVolts)} mV; gain effect ${signed(r.gainEffectDb, 4)} dB; ${status}; reading: ${r.reading ?? "none"}`;
  }
}

/** Why an eligible row is not discriminating: the law flat over its own difference, the card's rise under 10 mV, or both. */
export function notDiscriminatingReason(gainEffectDb: number, lineEquivalentVolts: number, cardRiseVolts: number): string {
  const reasons: string[] = [];
  if (gainEffectDb === 0) reasons.push(`the gain law is flat over the row's own line-equivalent difference (${smv(lineEquivalentVolts)} mV gives +0.0000 dB)`);
  if (cardRiseVolts < DISCRIMINATING_FROM_V) reasons.push(`the card's rise ${mv(cardRiseVolts)} mV is under ${DISCRIMINATING_FROM_V * 1e3} mV`);
  if (reasons.length === 0) throw new Error(`notDiscriminatingReason: gain effect ${gainEffectDb} dB and card rise ${cardRiseVolts} V meet the rule`);
  return `${NOT_DISCRIMINATING}: ${reasons.join("; ")}`;
}

const KIND_LABEL: Record<RowKind, string> = {
  gain: "gains",
  rectifier: "rectifier-stage nodes",
  mix: "Thevenin mix levels",
  rise: "rises",
  transfer: "the rectifier efficiency",
  constructed: "transfer ratios that are 1 in the model by construction (no reading; not subject to the discriminating rule)",
  elements: "R3 nodes under the elements (tp65 and the line)",
};

/** The (C) transfer quantities in report order: the rectifier efficiency, then the ratios read under the elements (decision 9). */
const TRANSFER_ORDER = ["rectifier efficiency", "tp66/tp67", "tp65/tp66", "line/tp65"] as const;

/**
 * The label of the "transfer" kind for the rows counted. Under the six existing variants the kind
 * holds only the rectifier efficiency, and keeps its label; under the detector elements it also
 * holds the three transfer ratios (the elements plan, decision 9), which the label names.
 */
export function transferKindLabel(quantities: readonly string[]): string {
  const unknown = quantities.filter((q) => !TRANSFER_ORDER.some((t) => t === q));
  if (unknown.length > 0) throw new Error(`transferKindLabel: unknown transfer quantities ${unknown.join(", ")}`);
  const present = TRANSFER_ORDER.filter((t) => quantities.includes(t));
  if (present.length === 1 && present[0] === "rectifier efficiency") return KIND_LABEL.transfer;
  if (present.length === 0) throw new Error("transferKindLabel: no transfer rows");
  return `the transfer quantities read in (C): ${present.join(", ")} (the ratios read under the detector elements, decision 9 of the elements plan)`;
}

function kindLabel(kind: RowKind, rows: readonly ScoredRow[]): string {
  if (kind !== "transfer") return KIND_LABEL[kind];
  return transferKindLabel(rows.flatMap((r) => (r.kind === "transfer" && "quantity" in r && typeof r.quantity === "string" ? [r.quantity] : [])));
}

const countText = (c: Counts, kind: RowKind): string =>
  `eligible ${c.eligible}, discriminating ${c.discriminating}, not subject to the discriminating rule ${c.notSubject}, ` +
  (kind === "constructed" ? "agrees not applicable (no reading)" : `agrees ${c.agrees}${c.reportedOnly ? " (reported, not read)" : ""}`);

/**
 * Counts per row kind, per band and in total (out of the eligible rows), and the excluded rows with
 * their reasons. label names an excluded row.
 */
export function countLines<R extends ScoredRow>(rows: readonly R[], label: (r: R) => string, indent: string): string[] {
  const c = eligibleCounts(rows);
  const out: string[] = [];
  for (const [kind, k] of c.byKind) {
    const ofKind = rows.filter((r) => r.kind === kind);
    out.push(`${indent}${kindLabel(kind, ofKind)} (${ofKind.length} rows):`);
    for (const [band, b] of k.perBand) out.push(`${indent}  band ${band}: ${countText(b, kind)}`);
    out.push(`${indent}  total: ${countText(k.total, kind)}`);
  }
  if (c.excluded.length === 0) out.push(`${indent}excluded rows: none`);
  for (const e of c.excluded) out.push(`${indent}excluded: ${label(e.row)}: ${e.reason}`);
  return out;
}

/**
 * Plan Task 6, Step 2: the model means printed in the control-voltage comparison's "(ii) Rise"
 * section, keyed "<variant> <level> <band>" (6 decimals, as printed). Throws on a missing section or
 * an unexpected line in it.
 */
export function controlVoltageModelMeans(cvLines: readonly string[], what: string): ReadonlyMap<string, string> {
  const riseAt = cvLines.findIndex((l) => l.startsWith("(ii) Rise, per variant"));
  if (riseAt < 0) throw new Error(`${what}: no "(ii) Rise, per variant" section`);
  const printed = new Map<string, string>();
  let variant: string | null = null;
  for (const l of cvLines.slice(riseAt + 1)) {
    if (l === "") break;
    const head = /^ {2}(\S+):$/.exec(l);
    if (head?.[1] !== undefined) {
      variant = head[1];
      continue;
    }
    if (variant === null) continue; // the section's description, before its first variant
    const row = /^ {4}(-\d+) dBV band (\d): model mean (-?\d+\.\d{6}) V;/.exec(l);
    if (row?.[1] === undefined || row[2] === undefined || row[3] === undefined) throw new Error(`${what}: unexpected line in (ii): ${l}`);
    printed.set(`${variant} ${row[1]} ${row[2]}`, row[3]);
  }
  return printed;
}

/** Step 2: this run's line means (same keys, 6 decimals) that differ from the printed ones. Throws when the key sets differ in size. */
export function lineMeanMismatches(
  run: ReadonlyMap<string, string>, printed: ReadonlyMap<string, string>, what: string,
): { key: string; run: string; printed: string }[] {
  if (printed.size !== run.size) throw new Error(`${what}: ${printed.size} model means, this run has ${run.size}`);
  return [...run].flatMap(([key, v]) => {
    const p = printed.get(key);
    return p === v ? [] : [{ key, run: v, printed: p ?? "missing" }];
  });
}

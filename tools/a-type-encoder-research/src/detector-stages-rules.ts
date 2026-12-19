// The detector-stages comparison's rules (plan
// docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md, decisions 3 and 4,
// operator-approved 2026-12-14). The thresholds are screening thresholds: they sort outcomes for
// reading, and none is a measured uncertainty of these nodes. Nothing here is fitted, tuned or
// adopted from an outcome.
//
//   - A stage agrees when |gain effect| ≤ 0.25 dB; a gain agrees within ±0.25 dB; a Thevenin mix
//     level agrees within 0.5 dB (levelAgrees, control-voltage-comparison.ts).
//   - A stage difference (model minus card) is carried to the control line at the card's own
//     downstream transfer: the product of the card's later transfer ratios. A transfer-ratio
//     difference is (model ratio − card ratio) × the card's rise into that stage, carried the same
//     way. The gain effect is riseGainEffectDb at the card's operating point.
//   - Eligibility: every card node the cell reads is stable (|change| and |zero-signal change|
//     under 1 mV; the control line also keeps its riseValid); the model output's last two windows
//     agree within 1 mV; for the time-stepped replays, no trace seam.
//   - Discriminating (operator, 2026-12-14): the law's gain effect of the row's own line-equivalent
//     difference is non-zero at the card's operating point, and the card's rise is at least 10 mV.
//     Whether a row discriminates therefore depends on its own difference; a difference of exactly
//     zero never does. Only discriminating cells give a supports or weakens
//     reading; the others are marked "not discriminating at this level".
//
// Under the detector elements (plan docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md,
// decisions 8-10, operator-approved 2026-12-14) the same thresholds, eligibility and
// discriminating rule apply; R2's configuration rows carry decision 8's heading, and R3's element
// rows read by R3E_READINGS (decision 10).
import { riseGainEffectDb, type CircuitCell, type DrivenLevel } from "@/control-voltage-comparison";
import { BANDS, type Band } from "@/detector";
import type { RectifierConfig } from "@/detector-elements-circuit";
import type { RectifierLaw } from "@/detector-replay";
import type { ReplayForm } from "@/detector-replay-elements";
import { STAGES, type CardStageCell, type Stage } from "@/detector-stages-card";
import type { GainLaw } from "@/gain-law";

/** Decision 4: a stage's gain effect, and a gain inside the detector (R1, (C) running gain). */
export const STAGE_LIMIT_DB = 0.25;
export const GAIN_LIMIT_DB = 0.25;
/** Decision 4: the Thevenin mix level, the control-voltage comparison's rule (iv). */
export const MIX_LIMIT_DB = 0.5;
/** Decision 3: card and model stability. */
export const STABLE_LIMIT_V = 0.001;
/** Decision 3: the card's rise at and above which a cell can discriminate. */
export const DISCRIMINATING_FROM_V = 0.01;

export type StageExclusion = "card node not stable" | "model not stable" | "trace seam";

export const NOT_DISCRIMINATING = "not discriminating at this level";

/** Decision 4, R1: each stated as such. */
export const R1_READINGS = {
  ideal: "the card's gain agrees with the ideal",
  corrected: "the card's gain agrees with the corrected",
  both: "the card's gain agrees with both",
  neither: "the card's gain agrees with neither",
} as const;

/** Decision 4, R2. */
export const R2_READINGS = {
  weakens: "weakens the rectifier stage as modelled, under this law, as a source of the excess",
  supports: "supports the rectifier stage as modelled, under this law, as a source of the excess",
  departsBelow: "the rectifier stage as modelled, under this law, departs below the card",
} as const;

/** Elements plan decision 8: an R2 configuration row's heading, naming the law, configuration and form. */
export type R2ConfigHeading = `the rectifier stage as modelled: ${RectifierLaw}, ${RectifierConfig}, ${ReplayForm}`;
export function R2_CONFIG_HEADING(law: RectifierLaw, config: RectifierConfig, form: ReplayForm): R2ConfigHeading {
  return `the rectifier stage as modelled: ${law}, ${config}, ${form}`;
}

/** Elements plan decision 10: R3 under the elements, by decision 4's 0.25 dB stage rule. */
export const R3E_READINGS = {
  weakens: "weakens the follower and integrator as modelled with the elements, under this law, as a source of the excess",
  supports: "supports the follower and integrator as modelled with the elements, under this law, as a source of the excess",
  departsBelow: "the follower and integrator as modelled with the elements, under this law, depart below the card",
} as const;

/** Decision 4, (C): a transfer ratio or the rectifier efficiency that supports, named by its quantity. */
export type CSupports<Q extends string> = `supports ${Q}, under this variant, as a source of the excess`;
export function cSupports<Q extends string>(stage: Q): CSupports<Q> {
  return `supports ${stage}, under this variant, as a source of the excess`;
}

/** Decision 4, (C): a transfer ratio or the rectifier efficiency that agrees weakens it, named by its quantity. */
export type CWeakens<Q extends string> = `weakens ${Q}, under this variant, as a source of the excess`;
export function cWeakens<Q extends string>(stage: Q): CWeakens<Q> {
  return `weakens ${stage}, under this variant, as a source of the excess`;
}

/** Decision 4, (C) (operator, 2026-12-14): a transfer ratio or the efficiency that departs below the card, named by its quantity. */
export type CDepartsBelow<Q extends string> = `${Q}, under this variant, departs below the card`;
export function cDepartsBelow<Q extends string>(stage: Q): CDepartsBelow<Q> {
  return `${stage}, under this variant, departs below the card`;
}

/** The model's omissions that make a (C) transfer ratio 1 by construction (R3). */
export type ConstructedOmission = "Qn09 base current" | "follower Vbe" | "control-line leak";

/** Decision 4, (C) (operator, 2026-12-14, Task 6 review I1): a ratio that is 1 by construction gives no reading. */
export type ByConstructionReading<O extends ConstructedOmission = ConstructedOmission> =
  `no reading: the model's ratio is 1 by construction; this is R3's omission '${O}', sized there (same in every variant)`;
export function byConstructionReading<O extends ConstructedOmission>(omission: O): ByConstructionReading<O> {
  return `no reading: the model's ratio is 1 by construction; this is R3's omission '${omission}', sized there (same in every variant)`;
}

type ValueOf<T> = T[keyof T];
export type R1Reading = ValueOf<typeof R1_READINGS>;
export type R2Reading = ValueOf<typeof R2_READINGS>;
export type ElementsReading = ValueOf<typeof R3E_READINGS>;
export type CReading<Q extends string = string> = CSupports<Q> | CWeakens<Q> | CDepartsBelow<Q>;
export type StageReading = R1Reading | R2Reading | ElementsReading | CReading | ByConstructionReading | typeof NOT_DISCRIMINATING;

/**
 * The row kinds: R1 and (C) running gains, R2 rectifier nodes, the (C) mix level, (C) rises, the
 * (C) rectifier efficiency and, under the detector elements, the (C) transfer ratios ("transfer"),
 * the (C) transfer ratios that are 1 in the model by construction ("constructed": no reading,
 * operator 2026-12-14, Task 6 review I1), and R3's tp65 and line under the elements ("elements",
 * elements plan decision 10).
 */
export type RowKind = "gain" | "rectifier" | "mix" | "rise" | "transfer" | "constructed" | "elements";
/** Decision 4: "The rises and the mix are reported, not read": their agreement is counted, labelled reported, not read. */
const REPORTED_ONLY: readonly RowKind[] = ["mix", "rise"];

/** What eligibleCounts needs of a row. */
export interface ScoredRow {
  kind: RowKind;
  band: Band;
  inputDbv: DrivenLevel;
  /** Null when eligible. */
  excluded: StageExclusion | null;
  /** Null where the discriminating rule does not apply (a gain or a mix level, not read through the gain law). */
  discriminating: boolean | null;
  /** Null when excluded or not discriminating. */
  agrees: boolean | null;
}

/** |d| ≤ 0.25 dB. */
export function gainAgrees(differenceDb: number): boolean {
  return Math.abs(differenceDb) <= GAIN_LIMIT_DB;
}

/** |e| ≤ 0.25 dB. */
export function stageAgrees(gainEffectDb: number): boolean {
  return Math.abs(gainEffectDb) <= STAGE_LIMIT_DB;
}

/** A stage difference carried to the line by the product of the card's later transfer ratios. */
export function lineEquivalentVolts(stageDifferenceVolts: number, downstream: readonly number[]): number {
  return downstream.reduce((v, ratio) => v * ratio, stageDifferenceVolts);
}

/** (model ratio − card ratio) × the card's rise into the stage, carried by the card's later ratios. */
export function ratioLineEquivalentVolts(modelRatio: number, cardRatio: number, cardRiseIntoStage: number, downstream: readonly number[]): number {
  return lineEquivalentVolts((modelRatio - cardRatio) * cardRiseIntoStage, downstream);
}

/**
 * Decision 3 (operator, 2026-12-14): the law's gain effect of the row's own line-equivalent
 * difference is non-zero at the card's operating point, and the card's rise is at least 10 mV.
 */
export function discriminating(law: GainLaw, cell: CircuitCell, lineEquivalentVolts: number, cardRiseVolts: number): boolean {
  return riseGainEffectDb(law, cell, lineEquivalentVolts) !== 0 && cardRiseVolts >= DISCRIMINATING_FROM_V;
}

const stableChange = (c: { at: number; zeroSignal: number }): boolean =>
  Math.abs(c.at) < STABLE_LIMIT_V && Math.abs(c.zeroSignal) < STABLE_LIMIT_V;

/** The card's splitter outputs are stable (R1, R2 and the (C) drive). */
export function splittersStable(card: CardStageCell): boolean {
  return stableChange(card.splitterChanges.emitter) && stableChange(card.splitterChanges.collector);
}

/** The card's stage nodes given are stable; the control line, if given, also keeps its riseValid. */
export function stagesStable(card: CardStageCell, circuit: CircuitCell, stages: readonly Stage[] = STAGES): boolean {
  checkSameCell(card, circuit);
  return stages.every((s) => stableChange(card.changes[s]) && (s !== "control" || circuit.riseValid));
}

/** Refuses a card cell and a control-voltage cell from different bands or levels. */
export function checkSameCell(card: CardStageCell, circuit: CircuitCell): void {
  if (card.band !== circuit.band || card.inputDbv !== circuit.inputDbv) {
    throw new Error(`card cell band ${card.band} ${card.inputDbv} dBV beside control-voltage cell band ${circuit.band} ${circuit.inputDbv} dBV`);
  }
}

/** Refuses a cell for another band or level than asked. */
export function checkCell(what: string, cell: { band: Band; inputDbv: number }, band: Band, level: DrivenLevel): void {
  if (cell.band !== band || cell.inputDbv !== level) {
    throw new Error(`${what}: the cell is band ${cell.band} at ${cell.inputDbv} dBV, asked for band ${band} at ${level} dBV`);
  }
}

/** Refuses a gain law for another band. */
export function checkLaw(law: GainLaw, band: Band): void {
  if (law.band !== band) throw new Error(`gain law for band ${law.band} applied to band ${band}`);
}

export interface Counts {
  eligible: number;
  /** Eligible rows the discriminating rule applies to and passes. */
  discriminating: number;
  /** Eligible rows the discriminating rule does not apply to (a gain, a mix level: not read through the gain law). */
  notSubject: number;
  /** Eligible rows that agree. */
  agrees: number;
  /** The kind's agreement is reported, not read (the mix, the rises): it gives no reading. */
  reportedOnly: boolean;
}

export interface KindCounts {
  /** Bands with rows of the kind, in band order. */
  perBand: ReadonlyMap<Band, Counts>;
  total: Counts;
}

const emptyCounts = (kind: RowKind): Counts => ({ eligible: 0, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: REPORTED_ONLY.includes(kind) });

/**
 * Counted out of the eligible rows, per row kind (so a gain is never counted as discriminating, and
 * a reported-only agreement is labelled as such, never as a read one), per band and in total; the excluded rows listed
 * with their reasons.
 */
export function eligibleCounts<R extends ScoredRow>(rows: readonly R[]): {
  byKind: ReadonlyMap<RowKind, KindCounts>;
  excluded: readonly { row: R; reason: StageExclusion }[];
} {
  const byKind = new Map<RowKind, { perBand: Map<Band, Counts>; total: Counts }>();
  const excluded: { row: R; reason: StageExclusion }[] = [];
  for (const row of rows) {
    let kind = byKind.get(row.kind);
    if (kind === undefined) {
      kind = { perBand: new Map(), total: emptyCounts(row.kind) };
      byKind.set(row.kind, kind);
    }
    let band = kind.perBand.get(row.band);
    if (band === undefined) {
      band = emptyCounts(row.kind);
      kind.perBand.set(row.band, band);
    }
    if (row.excluded !== null) {
      excluded.push({ row, reason: row.excluded });
      continue;
    }
    for (const c of [band, kind.total]) {
      c.eligible++;
      if (row.discriminating === true) c.discriminating++;
      if (row.discriminating === null) c.notSubject++;
      if (row.agrees === true) c.agrees++;
    }
  }
  for (const k of byKind.values()) k.perBand = new Map(BANDS.flatMap((b): [Band, Counts][] => {
    const c = k.perBand.get(b);
    return c === undefined ? [] : [[b, c]];
  }));
  return { byKind, excluded };
}

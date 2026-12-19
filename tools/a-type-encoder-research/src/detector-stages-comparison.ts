// The detector-stages comparison, open-loop replay (plan
// docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md, decisions 3 and 4,
// operator-approved): R1 the amplifier gain, R2 the rectifier and pre-integrator as modelled, R3
// the model's omissions (unscored) and the integrator's replay (no reading). The rules are in
// detector-stages-rules.ts; the closed loop (C) is in detector-stages-closed-loop.ts. Both are
// re-exported here. Nothing is fitted, tuned or adopted from an outcome.
import { nearBoundary, riseAgreement, riseGainEffectDb, type CircuitCell, type DrivenLevel, type Rule } from "@/control-voltage-comparison";
import type { Band } from "@/detector";
import { modelGainDb, type IntegratorLaw, type RectifierLaw, type replayIntegrator, type replayRectifier } from "@/detector-replay";
import { cardTransfers, replayDrive, seamCheck, seamCheckOf, type CardStageCell, type SeamCheck } from "@/detector-stages-card";
import {
  checkCell,
  checkLaw,
  checkSameCell,
  discriminating,
  gainAgrees,
  GAIN_LIMIT_DB,
  lineEquivalentVolts,
  NOT_DISCRIMINATING,
  R1_READINGS,
  R2_READINGS,
  ratioLineEquivalentVolts,
  splittersStable,
  STABLE_LIMIT_V,
  stageAgrees,
  STAGE_LIMIT_DB,
  stagesStable,
  type R1Reading,
  type R2Reading,
  type ScoredRow,
  type StageExclusion,
} from "@/detector-stages-rules";
import type { StageTrace } from "@/detector-stages-traces";
import { GAIN_CORRECTION } from "@/detector-variants";
import type { GainLaw } from "@/gain-law";
import { harmonicAmplitude } from "@/harmonic";

export * from "@/detector-stages-rules";
export * from "@/detector-stages-closed-loop";

/** detector.md, "Control-line leak": the integrator's predicted DC gain with R110 + R111 ∥ R112. */
export const CONTROL_LINE_LEAK_PREDICTED = 0.983;
/** The traces' and the replay's points per 1 kHz cycle (64 kHz). */
const POINTS_PER_CYCLE = 64;

/** R1: one splitter output's Thevenin gain on the card against one of the model's gains. */
export interface ReplayGainRow extends ScoredRow {
  kind: "gain";
  output: "emitter" | "collector";
  model: "ideal" | "corrected";
  cardGainDb: number;
  modelGainDb: number;
  /** Model minus card. */
  differenceDb: number;
  /** Null when excluded. */
  nearBoundary: boolean | null;
  /** For the splitter output, against both model gains; null when excluded. */
  reading: R1Reading | null;
}

/** R2: one node of the rectifier stage as modelled, replayed under a law. */
export interface ReplayStageRow extends ScoredRow {
  kind: "rectifier";
  law: RectifierLaw;
  node: "tp67" | "tp66";
  modelRiseVolts: number;
  cardRiseVolts: number;
  /** Model minus card. */
  differenceVolts: number;
  differencePercent: number;
  modelLastWindowChangeVolts: number;
  /** The difference carried to the control line at the card's downstream transfer. */
  lineEquivalentVolts: number;
  gainEffectDb: number;
  /** The control-voltage comparison's rule (ii), descriptive only: it gives no reading here. */
  rule: Rule;
  ruleRatio: number | null;
  ruleAgrees: boolean;
  /**
   * The omitted anode bias resistors' drop, unscored: the whole driven estimate
   * (anodeBiasEstimateVolts), its zero-signal value, and the increment between them. The
   * increment is carried to the line as a tp67 difference for the gain effect, because the
   * zero-signal drop cancels in every rise (operator, 2026-12-14).
   */
  anodeBiasVolts: number;
  anodeBiasZeroSignalVolts: number;
  anodeBiasIncrementVolts: number;
  anodeBiasLineEquivalentVolts: number;
  anodeBiasGainEffectDb: number;
  /**
   * tp66 only (null for tp67): the model's tp66 includes R3's Qn09 base-current omission (its
   * tp66/tp67 is 1 by construction); that omission's size for the cell, unscored (operator,
   * 2026-12-14, Task 6 review I1).
   */
  omissionNote: { omission: "Qn09 base current"; lineEquivalentVolts: number; gainEffectDb: number } | null;
  /** Null when excluded or not discriminating. */
  nearBoundary: boolean | null;
  reading: R2Reading | typeof NOT_DISCRIMINATING | null;
}

export type ReplayRow = ReplayGainRow | ReplayStageRow;

/** R3: one of the model's omissions, sized by the card. Unscored and without a reading. */
export interface OmissionRow {
  band: Band;
  inputDbv: DrivenLevel;
  omission: "Qn09 base current" | "follower Vbe" | "control-line leak";
  /** The card's transfer across the omitted element (the model's is 1). */
  cardTransfer: number;
  /** (1 − cardTransfer) × the card's rise into it, carried to the line. */
  lineEquivalentVolts: number;
  gainEffectDb: number;
}

/** R3: the integrator replayed from the card's follower, beside the card's control ripple. No reading. */
export interface IntegratorRow {
  band: Band;
  inputDbv: DrivenLevel;
  law: IntegratorLaw;
  /** The line's mean rise: not scored (it is the control-line leak, an omission). */
  lineRiseVolts: number;
  lineMinVolts: number;
  lineMaxVolts: number;
  lineRippleVolts: number;
  /** The line's 2 kHz peak amplitude over the last 100 cycles. */
  line2kHzVolts: number;
  lineLastWindowChangeVolts: number;
  lineStable: boolean;
  qn09CutOffSamples: number;
  /** The card's control min and max less its zero-signal mean (controlMeanVolts − controlRiseVolts). */
  cardControlMinRiseVolts: number;
  cardControlMaxRiseVolts: number;
  cardControlRippleVolts: number;
  /** The card control trace's 1 kHz and 2 kHz peak amplitudes over its 20 cycles. */
  cardControl1kHzVolts: number;
  cardControl2kHzVolts: number;
  /** The follower trace's seam (the replayed node). */
  seam: SeamCheck;
  /** Operator, 2026-12-14: reported beside the row, not an exclusion. */
  seamFlag: "trace seam" | null;
}

/** Decision 4, R1: each splitter output's Thevenin gain against the ideal and the corrected model gain. */
export function compareReplayGain(band: Band, level: DrivenLevel, card: CardStageCell, cardGain: { emitter: number; collector: number }): ReplayGainRow[] {
  checkCell("compareReplayGain", card, band, level);
  const excluded: StageExclusion | null = splittersStable(card) ? null : "card node not stable";
  const models = { ideal: modelGainDb(band, 1), corrected: modelGainDb(band, GAIN_CORRECTION) };
  const rows: ReplayGainRow[] = [];
  for (const output of ["emitter", "collector"] as const) {
    const cardGainDb = cardGain[output];
    const agreesWith = { ideal: gainAgrees(models.ideal - cardGainDb), corrected: gainAgrees(models.corrected - cardGainDb) };
    const reading = excluded !== null ? null : r1Reading(agreesWith.ideal, agreesWith.corrected);
    for (const model of ["ideal", "corrected"] as const) {
      const differenceDb = models[model] - cardGainDb;
      rows.push({
        kind: "gain",
        band,
        inputDbv: level,
        output,
        model,
        cardGainDb,
        modelGainDb: models[model],
        differenceDb,
        excluded,
        discriminating: null,
        agrees: excluded === null ? agreesWith[model] : null,
        nearBoundary: excluded === null ? nearBoundary(differenceDb, GAIN_LIMIT_DB) : null,
        reading,
      });
    }
  }
  return rows;
}

function r1Reading(ideal: boolean, corrected: boolean): R1Reading {
  if (ideal && corrected) return R1_READINGS.both;
  if (ideal) return R1_READINGS.ideal;
  if (corrected) return R1_READINGS.corrected;
  return R1_READINGS.neither;
}

/** The card's downstream transfer ratios after each node. */
function downstreamOf(card: CardStageCell): { tp67: number[]; tp66: number[]; tp65: number[]; line: number[] } {
  const t = cardTransfers(card);
  return { tp67: [t.tp66OverTp67, t.tp65OverTp66, t.lineOverTp65], tp66: [t.tp65OverTp66, t.lineOverTp65], tp65: [t.lineOverTp65], line: [] };
}

/**
 * Decision 3, R2's seam rule: the nodes checked are the two traced splitter outputs the drive is
 * built from (splitterEmitter, splitterCollector) and the replayed drive a itself (replayDrive);
 * flagged when any is.
 */
export function rectifierDriveSeam(trace: StageTrace): { splitterEmitter: SeamCheck; splitterCollector: SeamCheck; drive: SeamCheck; flagged: boolean } {
  const splitterEmitter = seamCheck(trace, "splitterEmitter");
  const splitterCollector = seamCheck(trace, "splitterCollector");
  const drive = seamCheckOf(replayDrive(trace).a, "drive a");
  return { splitterEmitter, splitterCollector, drive, flagged: splitterEmitter.flagged || splitterCollector.flagged || drive.flagged };
}

/**
 * Decision 4, R2: the replayed tp67 and tp66 rises beside the card's, under the law. A cell is
 * excluded when a card node it reads is not stable (the four stage nodes, the control line's
 * riseValid and the splitter outputs), when the replay's tp67 or tp66 is not stable, or on a trace
 * seam in the replayed drive (seam: rectifierDriveSeam(trace).flagged).
 */
export function compareReplayRectifier(
  band: Band,
  level: DrivenLevel,
  law: RectifierLaw,
  replay: ReturnType<typeof replayRectifier>,
  card: CardStageCell,
  circuit: CircuitCell,
  gainLaw: GainLaw,
  anodeBias: { drivenVolts: number; zeroSignalVolts: number },
  seam: boolean,
): ReplayStageRow[] {
  checkCell("compareReplayRectifier", card, band, level);
  checkSameCell(card, circuit);
  checkLaw(gainLaw, band);
  const excluded: StageExclusion | null = !(stagesStable(card, circuit) && splittersStable(card))
    ? "card node not stable"
    : Math.abs(replay.tp67.lastWindowChangeVolts) >= STABLE_LIMIT_V || Math.abs(replay.tp66.lastWindowChangeVolts) >= STABLE_LIMIT_V
      ? "model not stable"
      : seam
        ? "trace seam"
        : null;
  const down = downstreamOf(card);
  const anodeBiasIncrementVolts = anodeBias.drivenVolts - anodeBias.zeroSignalVolts;
  const anodeBiasLineEquivalentVolts = lineEquivalentVolts(anodeBiasIncrementVolts, down.tp67);
  const t = cardTransfers(card);
  const baseLineEq = ratioLineEquivalentVolts(1, t.tp66OverTp67, card.rises.rectifier, down.tp66);
  const baseNote = { omission: "Qn09 base current" as const, lineEquivalentVolts: baseLineEq, gainEffectDb: riseGainEffectDb(gainLaw, circuit, baseLineEq) };
  const nodes = [
    { node: "tp67" as const, model: replay.tp67, cardRise: card.rises.rectifier, downstream: down.tp67 },
    { node: "tp66" as const, model: replay.tp66, cardRise: card.rises.preIntegrator, downstream: down.tp66 },
  ];
  return nodes.map(({ node, model, cardRise, downstream }) => {
    const rule = riseAgreement(model.meanVolts, cardRise);
    const lineEq = lineEquivalentVolts(rule.differenceVolts, downstream);
    const gainEffectDb = riseGainEffectDb(gainLaw, circuit, lineEq);
    const disc = discriminating(gainLaw, circuit, lineEq, cardRise);
    const scored = excluded === null && disc;
    const agrees = scored ? stageAgrees(gainEffectDb) : null;
    return {
      kind: "rectifier",
      band,
      inputDbv: level,
      law,
      node,
      modelRiseVolts: model.meanVolts,
      cardRiseVolts: cardRise,
      differenceVolts: rule.differenceVolts,
      differencePercent: (100 * rule.differenceVolts) / cardRise,
      modelLastWindowChangeVolts: model.lastWindowChangeVolts,
      lineEquivalentVolts: lineEq,
      gainEffectDb,
      rule: rule.rule,
      ruleRatio: rule.ratio,
      ruleAgrees: rule.agrees,
      anodeBiasVolts: anodeBias.drivenVolts,
      anodeBiasZeroSignalVolts: anodeBias.zeroSignalVolts,
      anodeBiasIncrementVolts,
      anodeBiasLineEquivalentVolts,
      anodeBiasGainEffectDb: riseGainEffectDb(gainLaw, circuit, anodeBiasLineEquivalentVolts),
      omissionNote: node === "tp66" ? baseNote : null,
      excluded,
      discriminating: disc,
      agrees,
      nearBoundary: scored ? nearBoundary(gainEffectDb, STAGE_LIMIT_DB) : null,
      reading: excluded !== null ? null : !disc ? NOT_DISCRIMINATING : r2Reading(agrees === true, rule.differenceVolts),
    };
  });
}

function r2Reading(agrees: boolean, differenceVolts: number): R2Reading {
  if (agrees) return R2_READINGS.weakens;
  return differenceVolts > 0 ? R2_READINGS.supports : R2_READINGS.departsBelow;
}

/** Decision 3, R3: each omission with the card's own transfer, its line-equivalent at the card's rise, and its gain effect. */
export function omissions(band: Band, level: DrivenLevel, card: CardStageCell, circuit: CircuitCell, gainLaw: GainLaw): OmissionRow[] {
  checkCell("omissions", card, band, level);
  checkSameCell(card, circuit);
  checkLaw(gainLaw, band);
  const t = cardTransfers(card);
  const down = downstreamOf(card);
  const row = (omission: OmissionRow["omission"], cardTransfer: number, riseInto: number, downstream: readonly number[]): OmissionRow => {
    const lineEq = ratioLineEquivalentVolts(1, cardTransfer, riseInto, downstream);
    return { band, inputDbv: level, omission, cardTransfer, lineEquivalentVolts: lineEq, gainEffectDb: riseGainEffectDb(gainLaw, circuit, lineEq) };
  };
  return [
    row("Qn09 base current", t.tp66OverTp67, card.rises.rectifier, down.tp66),
    row("follower Vbe", t.tp65OverTp66, card.rises.preIntegrator, down.tp65),
    row("control-line leak", t.lineOverTp65, card.rises.follower, down.line),
  ];
}

/**
 * Decision 3, R3: the integrator replayed from the card's follower trace (replayIntegrator),
 * beside the card's control ripple. The seam of the follower trace is reported, with the flag,
 * not as an exclusion (operator, 2026-12-14); the row carries no reading.
 */
export function integratorRow(
  band: Band,
  level: DrivenLevel,
  law: IntegratorLaw,
  replay: ReturnType<typeof replayIntegrator>,
  trace: StageTrace,
  circuit: CircuitCell,
): IntegratorRow {
  if (trace.band !== band || trace.inputDbv !== level) {
    throw new Error(`integratorRow: the trace is band ${trace.band} ${trace.run} at ${trace.inputDbv} dBV, asked for band ${band} at ${level} dBV`);
  }
  checkCell("integratorRow control-voltage cell", circuit, band, level);
  const zero = circuit.controlMeanVolts - circuit.controlRiseVolts;
  const seam = seamCheck(trace, "follower");
  return {
    band,
    inputDbv: level,
    law,
    lineRiseVolts: replay.line.meanVolts,
    lineMinVolts: replay.lineMinVolts,
    lineMaxVolts: replay.lineMaxVolts,
    lineRippleVolts: replay.lineMaxVolts - replay.lineMinVolts,
    line2kHzVolts: harmonicAmplitude(replay.lineWindowVolts, 2, POINTS_PER_CYCLE),
    lineLastWindowChangeVolts: replay.line.lastWindowChangeVolts,
    lineStable: Math.abs(replay.line.lastWindowChangeVolts) < STABLE_LIMIT_V,
    qn09CutOffSamples: replay.qn09CutOffSamples,
    cardControlMinRiseVolts: circuit.controlMinVolts - zero,
    cardControlMaxRiseVolts: circuit.controlMaxVolts - zero,
    cardControlRippleVolts: circuit.controlMaxVolts - circuit.controlMinVolts,
    cardControl1kHzVolts: harmonicAmplitude(trace.volts.control, 1, POINTS_PER_CYCLE),
    cardControl2kHzVolts: harmonicAmplitude(trace.volts.control, 2, POINTS_PER_CYCLE),
    seam,
    seamFlag: seam.flagged ? "trace seam" : null,
  };
}

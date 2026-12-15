// Sensitivity only: not scored, not adopted, not used to tune. The detector-stages comparison's
// rows for the detector elements (plan docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md,
// decisions 4(b), 8-11 and 17, operator-approved 2026-12-14; the parent plan's decisions 3 and 4,
// which stay in force except where those decisions say a row now reads):
//   - R2 under the rectifier configurations (decision 8): one row per node (tp67, tp66) per law,
//     configuration and form, read by decision 4's R2 rule, unchanged in thresholds, eligibility
//     and discriminating, under the heading R2_CONFIG_HEADING. The row's labels (law,
//     configuration, form) are the requested ones, never the replay rest's effective topology
//     (configuration 1 under an exponential law is solved as configuration 2, decision 6);
//   - beside them, unscored and without a reading: the tested anode-bias increment (configuration 3
//     less configuration 2, carried to the line from tp67) with the parent's card-side estimate,
//     and the loading effect (loaded less isolated);
//   - decision 17's counting: duplicate circuits are printed with their readings but counted once;
//   - R3 under the elements (decision 10): tp65 and the line replayed from the card's tp66, read by
//     decision 4's 0.25 dB stage rule (R3E_READINGS); the pre-integrator trace's seam excludes;
//   - the rest diagnostic (decision 11): the solved absolute rest beside the card's zero-signal
//     means, with no reading;
//   - under decision 4(b): a rest-only control's (C) rows, with no reading and no count, and the
//     two step differences (base to rest-only, rest-only to counterpart) beside each base row.
//
// Omitted: nothing is modelled here; every figure comes from the replays, the probe and the card.
import type { DiodeLaw } from "@/compressor-sim";
import { nearBoundary, riseAgreement, riseGainEffectDb, type CircuitCell, type CircuitCells, type DrivenLevel, type Rule } from "@/control-voltage-comparison";
import type { Band } from "@/detector";
import { CARD_ELEMENTS, elementsCircuit, type RectifierConfig } from "@/detector-elements-circuit";
import type { RectifierLaw } from "@/detector-replay";
import type { ElementsFromTp66Replay, RectifierConfigReplay, ReplayForm } from "@/detector-replay-elements";
import type { DetectorRest } from "@/detector-rest";
import { anodeBiasEstimateVolts, anodeBiasZeroSignalVolts, cardTransfers, type CardStageCell, type Stage } from "@/detector-stages-card";
import { closedLoopRowsOf, type CardDriveCell, type ClosedLoopRow } from "@/detector-stages-closed-loop";
import {
  checkCell,
  checkLaw,
  checkSameCell,
  discriminating,
  lineEquivalentVolts,
  NOT_DISCRIMINATING,
  R2_CONFIG_HEADING,
  R2_READINGS,
  R3E_READINGS,
  ratioLineEquivalentVolts,
  splittersStable,
  STABLE_LIMIT_V,
  stageAgrees,
  STAGE_LIMIT_DB,
  stagesStable,
  type ElementsReading,
  type R2ConfigHeading,
  type R2Reading,
  type ScoredRow,
  type StageExclusion,
} from "@/detector-stages-rules";
import { detectorCircuit } from "@/detector-step";
import { baseVariantOf, REST_ONLY_CONTROLS, type BandStages } from "@/detector-variants";
import type { GainLaw } from "@/gain-law";

/** The card's downstream transfer ratios after each node. */
function downstreamOf(card: CardStageCell): Record<"tp67" | "tp66" | "tp65" | "line", readonly number[]> {
  const t = cardTransfers(card);
  return { tp67: [t.tp66OverTp67, t.tp65OverTp66, t.lineOverTp65], tp66: [t.tp65OverTp66, t.lineOverTp65], tp65: [t.lineOverTp65], line: [] };
}

/** A rise beside the card's, by decision 4: raw figures, gain effect, discriminating, agreement and the near-the-boundary mark. */
interface ScoredRise {
  modelRiseVolts: number;
  cardRiseVolts: number;
  differenceVolts: number;
  differencePercent: number;
  modelLastWindowChangeVolts: number;
  lineEquivalentVolts: number;
  gainEffectDb: number;
  /** The control-voltage comparison's rule (ii), descriptive only. */
  rule: Rule;
  ruleRatio: number | null;
  ruleAgrees: boolean;
  excluded: StageExclusion | null;
  discriminating: boolean;
  /** Null when excluded or not discriminating. */
  agrees: boolean | null;
  nearBoundary: boolean | null;
}

function scoredRise(
  model: { meanVolts: number; lastWindowChangeVolts: number }, cardRise: number, downstream: readonly number[],
  excluded: StageExclusion | null, gainLaw: GainLaw, circuit: CircuitCell,
): ScoredRise {
  const rule = riseAgreement(model.meanVolts, cardRise);
  const lineEq = lineEquivalentVolts(rule.differenceVolts, downstream);
  const gainEffectDb = riseGainEffectDb(gainLaw, circuit, lineEq);
  const disc = discriminating(gainLaw, circuit, lineEq, cardRise);
  const scored = excluded === null && disc;
  return {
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
    excluded,
    discriminating: disc,
    agrees: scored ? stageAgrees(gainEffectDb) : null,
    nearBoundary: scored ? nearBoundary(gainEffectDb, STAGE_LIMIT_DB) : null,
  };
}

/** Decision 4's reading: agrees weakens; otherwise the model above the card supports, below departs below. */
function readingOf<T extends string>(s: ScoredRise, readings: { weakens: T; supports: T; departsBelow: T }): T | typeof NOT_DISCRIMINATING | null {
  if (s.excluded !== null) return null;
  if (!s.discriminating) return NOT_DISCRIMINATING;
  if (s.agrees === true) return readings.weakens;
  return s.differenceVolts > 0 ? readings.supports : readings.departsBelow;
}

/** R2 under a configuration (decision 8): one node's row. */
export interface ConfigRow extends Omit<ScoredRow, "discriminating">, ScoredRise {
  kind: "rectifier";
  /** The requested law, configuration and form (never the rest's effective topology). */
  law: RectifierLaw;
  config: RectifierConfig;
  form: ReplayForm;
  heading: R2ConfigHeading;
  node: "tp67" | "tp66";
  /**
   * Every isolated tp66 row, in each configuration (decision 8; operator, 2026-12-15: Qn09 is
   * absent in each): the parent's note that the model's tp66 includes Qn09's base-current
   * omission, with its size for the cell, unscored. Null on tp67 and on every loaded row.
   */
  omissionNote: { omission: "Qn09 base current"; lineEquivalentVolts: number; gainEffectDb: number } | null;
  reading: R2Reading | typeof NOT_DISCRIMINATING | null;
}

/**
 * Decision 8: the configuration's replayed tp67 and tp66 rises beside the card's, by decision 4's R2
 * rule. Excluded when a card node it reads is not stable (the four stage nodes, the control line's
 * riseValid and the splitter outputs), when the replay's tp67 or tp66 is not stable, or on a seam
 * in the replayed drive (seam: rectifierDriveSeam(trace).flagged), as the parent's R2.
 */
export function compareReplayConfig(
  band: Band, level: DrivenLevel, law: RectifierLaw, config: RectifierConfig, form: ReplayForm,
  replay: Pick<RectifierConfigReplay, "tp67" | "tp66">, card: CardStageCell, circuit: CircuitCell, gainLaw: GainLaw, seam: boolean,
): ConfigRow[] {
  checkCell("compareReplayConfig", card, band, level);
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
  const t = cardTransfers(card);
  const noteLineEq = ratioLineEquivalentVolts(1, t.tp66OverTp67, card.rises.rectifier, down.tp66);
  const note = form === "isolated"
    ? { omission: "Qn09 base current" as const, lineEquivalentVolts: noteLineEq, gainEffectDb: riseGainEffectDb(gainLaw, circuit, noteLineEq) }
    : null;
  const nodes = [
    { node: "tp67" as const, model: replay.tp67, cardRise: card.rises.rectifier, downstream: down.tp67 },
    { node: "tp66" as const, model: replay.tp66, cardRise: card.rises.preIntegrator, downstream: down.tp66 },
  ];
  return nodes.map(({ node, model, cardRise, downstream }): ConfigRow => {
    const s = scoredRise(model, cardRise, downstream, excluded, gainLaw, circuit);
    return {
      kind: "rectifier", band, inputDbv: level, law, config, form, heading: R2_CONFIG_HEADING(law, config, form), node, ...s,
      omissionNote: node === "tp66" ? note : null,
      reading: readingOf(s, R2_READINGS),
    };
  });
}

function checkPair(what: string, a: ConfigRow, b: ConfigRow, same: readonly ("law" | "config" | "form" | "node")[]): void {
  if (a.band !== b.band || a.inputDbv !== b.inputDbv) throw new Error(`${what}: band ${a.band} ${a.inputDbv} dBV beside band ${b.band} ${b.inputDbv} dBV`);
  for (const k of same) if (a[k] !== b[k]) throw new Error(`${what}: ${k} ${a[k]} beside ${b[k]}`);
}

function checkCellOf(what: string, row: ConfigRow, card: CardStageCell, circuit: CircuitCell, gainLaw: GainLaw): void {
  checkCell(what, card, row.band, row.inputDbv);
  checkSameCell(card, circuit);
  checkLaw(gainLaw, row.band);
}

/**
 * Decision 8: the tested anode-bias increment, beside the parent's card-side estimate. Unscored, no
 * reading. Sign convention (operator, 2026-12-15): both are changes in tp67's rise, negative when
 * the bias path lowers tp67's rise. The estimate (a drop, positive) is therefore printed negated
 * as the tp67 rise change it predicts, and carried to the line the same way, so that agreement
 * reads as equal figures.
 */
export interface AnodeBiasTested {
  band: Band;
  inputDbv: DrivenLevel;
  law: RectifierLaw;
  form: ReplayForm;
  /** Configuration 3's tp67 rise less configuration 2's (same law and form); negative: the bias path lowers tp67's rise. */
  incrementVolts: number;
  /** The increment carried to the line from tp67 at the card's downstream transfer. */
  lineEquivalentVolts: number;
  gainEffectDb: number;
  /** The parent's card-side estimate of the drop's increment (anodeBiasEstimateVolts less anodeBiasZeroSignalVolts), positive. */
  estimateIncrementVolts: number;
  /** −estimateIncrementVolts: the tp67 rise change the estimate predicts (negative: the bias path lowers tp67's rise). */
  estimateAsRiseChangeVolts: number;
  /** estimateAsRiseChangeVolts carried to the line from tp67 at the card's downstream transfer, and its gain effect. */
  estimateLineEquivalentVolts: number;
  estimateGainEffectDb: number;
}

/**
 * Decision 8: configuration 3's tp67 rise less configuration 2's, carried to the line from tp67;
 * beside it the card-side estimate, computed here from the same card cell and the band's
 * zero-signal means (anodeBiasEstimateVolts, anodeBiasZeroSignalVolts), negated as a rise change.
 */
export function anodeBiasTested(
  config3: ConfigRow, config2: ConfigRow, card: CardStageCell, zeroMeans: Record<Stage, number>, circuit: CircuitCell, gainLaw: GainLaw,
): AnodeBiasTested {
  const what = "anodeBiasTested";
  if (config3.config !== "two-diodes-bias-path" || config2.config !== "two-diodes") {
    throw new Error(`${what}: needs configuration two-diodes-bias-path less two-diodes, got ${config3.config} less ${config2.config}`);
  }
  if (config3.node !== "tp67" || config2.node !== "tp67") throw new Error(`${what}: the increment is carried from tp67, got ${config3.node} and ${config2.node}`);
  checkPair(what, config3, config2, ["law", "form", "node"]);
  checkCellOf(what, config3, card, circuit, gainLaw);
  const incrementVolts = config3.modelRiseVolts - config2.modelRiseVolts;
  const down = downstreamOf(card).tp67;
  const lineEq = lineEquivalentVolts(incrementVolts, down);
  const estimateIncrementVolts = anodeBiasEstimateVolts(card, config3.band) - anodeBiasZeroSignalVolts(zeroMeans, config3.band);
  const estimateAsRiseChangeVolts = -estimateIncrementVolts;
  const estimateLineEq = lineEquivalentVolts(estimateAsRiseChangeVolts, down);
  return {
    band: config3.band, inputDbv: config3.inputDbv, law: config3.law, form: config3.form,
    incrementVolts, lineEquivalentVolts: lineEq, gainEffectDb: riseGainEffectDb(gainLaw, circuit, lineEq),
    estimateIncrementVolts, estimateAsRiseChangeVolts, estimateLineEquivalentVolts: estimateLineEq,
    estimateGainEffectDb: riseGainEffectDb(gainLaw, circuit, estimateLineEq),
  };
}

/** Decision 8: the loading effect at a node, the base current's effect at the card's drive. Unscored, no reading. */
export interface LoadingEffect {
  band: Band;
  inputDbv: DrivenLevel;
  law: RectifierLaw;
  config: RectifierConfig;
  node: "tp67" | "tp66";
  /** The loaded rise less the isolated rise (same law, configuration and node). */
  differenceVolts: number;
  lineEquivalentVolts: number;
  gainEffectDb: number;
}

/** Decision 8: loaded less isolated, carried to the line from the node at the card's downstream transfer. */
export function loadingEffect(loaded: ConfigRow, isolated: ConfigRow, card: CardStageCell, circuit: CircuitCell, gainLaw: GainLaw): LoadingEffect {
  const what = "loadingEffect";
  if (loaded.form !== "loaded" || isolated.form !== "isolated") throw new Error(`${what}: needs loaded less isolated, got ${loaded.form} less ${isolated.form}`);
  checkPair(what, loaded, isolated, ["law", "config", "node"]);
  checkCellOf(what, loaded, card, circuit, gainLaw);
  const differenceVolts = loaded.modelRiseVolts - isolated.modelRiseVolts;
  const lineEq = lineEquivalentVolts(differenceVolts, downstreamOf(card)[loaded.node]);
  return {
    band: loaded.band, inputDbv: loaded.inputDbv, law: loaded.law, config: loaded.config, node: loaded.node,
    differenceVolts, lineEquivalentVolts: lineEq, gainEffectDb: riseGainEffectDb(gainLaw, circuit, lineEq),
  };
}

export const ALREADY_COUNTED = "already counted in the parent R2 table";
export const SAME_CIRCUIT = "same circuit as configuration 1, not counted again";

/**
 * Decision 17 (a): configuration-1 isolated rows are the parent's R2 rows; exponential-law
 * configuration-2 rows are configuration 1's circuit (decision 6). Both are printed with their
 * figures and readings, and left out of the counts.
 */
export function countedOnce(row: ConfigRow): { counted: boolean; note: typeof ALREADY_COUNTED | typeof SAME_CIRCUIT | null } {
  if (row.config === "single-source" && row.form === "isolated") return { counted: false, note: ALREADY_COUNTED };
  if (row.config === "two-diodes" && row.law !== "pwl") return { counted: false, note: SAME_CIRCUIT };
  return { counted: true, note: null };
}

/** The rows decision 17 counts: give these to eligibleCounts. */
export function countedConfigRows(rows: readonly ConfigRow[]): ConfigRow[] {
  return rows.filter((r) => countedOnce(r).counted);
}

/** R3 under the elements (decision 10): tp65 or the line beside the card's follower or control. */
export interface ElementsR3Row extends Omit<ScoredRow, "discriminating">, ScoredRise {
  kind: "elements";
  law: DiodeLaw;
  node: "tp65" | "line";
  /** Descriptive only: the model's tp65/tp66 and line/tp65 (rises) beside the card's. */
  modelTp65OverTp66: number;
  modelLineOverTp65: number;
  cardTp65OverTp66: number;
  cardLineOverTp65: number;
  reading: ElementsReading | typeof NOT_DISCRIMINATING | null;
}

/**
 * Decision 10: the replayed tp65 rise beside the card's follower rise (carried at the card's
 * line/tp65) and the line rise beside the card's control rise, by decision 4's 0.25 dB stage rule.
 * Excluded when the card's pre-integrator, follower or control is not stable (the control also
 * keeps its riseValid), when the model's tp65 or line is not stable, or on a seam of the
 * pre-integrator trace (seam: seamCheck(trace, "preIntegrator").flagged).
 */
export function compareElementsR3(
  band: Band, level: DrivenLevel, law: DiodeLaw, replay: Pick<ElementsFromTp66Replay, "tp65" | "line" | "tp66">,
  card: CardStageCell, circuit: CircuitCell, gainLaw: GainLaw, seam: boolean,
): ElementsR3Row[] {
  checkCell("compareElementsR3", card, band, level);
  checkSameCell(card, circuit);
  checkLaw(gainLaw, band);
  const excluded: StageExclusion | null = !stagesStable(card, circuit, ["preIntegrator", "follower", "control"])
    ? "card node not stable"
    : Math.abs(replay.tp65.lastWindowChangeVolts) >= STABLE_LIMIT_V || Math.abs(replay.line.lastWindowChangeVolts) >= STABLE_LIMIT_V
      ? "model not stable"
      : seam
        ? "trace seam"
        : null;
  const down = downstreamOf(card);
  const t = cardTransfers(card);
  const ratios = {
    modelTp65OverTp66: replay.tp65.meanVolts / replay.tp66.meanVolts,
    modelLineOverTp65: replay.line.meanVolts / replay.tp65.meanVolts,
    cardTp65OverTp66: t.tp65OverTp66,
    cardLineOverTp65: t.lineOverTp65,
  };
  const nodes = [
    { node: "tp65" as const, model: replay.tp65, cardRise: card.rises.follower, downstream: down.tp65 },
    { node: "line" as const, model: replay.line, cardRise: card.rises.control, downstream: down.line },
  ];
  return nodes.map(({ node, model, cardRise, downstream }): ElementsR3Row => {
    const s = scoredRise(model, cardRise, downstream, excluded, gainLaw, circuit);
    return { kind: "elements", band, inputDbv: level, law, node, ...s, ...ratios, reading: readingOf(s, R3E_READINGS) };
  });
}

/** Decision 11's model columns: the new variants' solved absolute rest. A diagnostic: no reading, no score. */
export interface RestModelColumns {
  band: Band;
  law: DiodeLaw;
  /** Absolute volts (CARD_ELEMENTS: every node present). */
  volts: { anode1: number; anode2: number; tp67: number; tp66: number; tp65: number; line: number };
  d0: number;
  iE0: number;
  iB0: number;
  vbe0: number;
  anodeDrops: { anode1: number; anode2: number };
  /** Every quiescent branch current (DetectorRest.currents). */
  currents: DetectorRest["currents"];
  maxResidualA: number;
  /**
   * Decision 4: Qn09's rest current and cut-off margin, the base variant's beside the counterpart's.
   * The base's current is (baselineControlV − theveninEb)/rb (no leak). The cut-off margin
   * (operator, 2026-12-15) is tp65's rest less theveninEb: baselineControlV − theveninEb for the
   * base, the solved tp65 − theveninEb for the counterpart; it is the
   * tp66 fall at which the classic step's cut-off check ((tp66 − eb)/rb + i ≥ 0, at i = 0) trips,
   * i.e. −eb under the base and under the rest-only placement.
   */
  base: { qn09RestCurrentA: number; cutOffMarginVolts: number };
  counterpart: { qn09RestCurrentA: number; cutOffMarginVolts: number };
}

/** Decision 11: the model columns beside the card's zero-signal means. A diagnostic: no reading, no score. */
export interface RestDiagnosticRow extends RestModelColumns {
  card: {
    zeroMeans: Record<Stage, number>;
    /** The card's zero-signal follower less control. */
    tp65LessLineVolts: number;
    /** The parent's card-side anode-drop estimate at zero signal (anodeBiasZeroSignalVolts). */
    anodeBiasZeroSignalVolts: number;
  };
}

function present(v: number | null, name: string, band: Band, law: DiodeLaw): number {
  if (v === null) throw new Error(`restDiagnostic: the rest has no ${name} (band ${band}, law ${law})`);
  return v;
}

/** Decision 11, per band and diode law, from the CARD_ELEMENTS rest. */
export function restDiagnostic(
  band: Band, law: DiodeLaw, rest: DetectorRest, zeroMeans: Record<Stage, number>, anodeBiasZeroSignal: number, baselineControlV: number,
): RestDiagnosticRow {
  return {
    ...restModelColumns(band, law, rest, baselineControlV),
    card: { zeroMeans: { ...zeroMeans }, tp65LessLineVolts: zeroMeans.follower - zeroMeans.control, anodeBiasZeroSignalVolts: anodeBiasZeroSignal },
  };
}

/** Decision 11's model columns, per band and diode law, from the CARD_ELEMENTS rest. */
export function restModelColumns(band: Band, law: DiodeLaw, rest: DetectorRest, baselineControlV: number): RestModelColumns {
  const t = rest.topology;
  if (rest.band !== band || rest.law !== law) throw new Error(`restDiagnostic: the rest is band ${rest.band} ${rest.law}, asked for band ${band} ${law}`);
  if (t.rectifier !== CARD_ELEMENTS.rectifier || t.downstream !== CARD_ELEMENTS.downstream || t.drive !== CARD_ELEMENTS.drive) {
    throw new Error(`restDiagnostic: needs the CARD_ELEMENTS rest, got ${t.rectifier}/${t.downstream}/${t.drive}`);
  }
  const p = (v: number | null, name: string): number => present(v, name, band, law);
  const classic = detectorCircuit(band, baselineControlV);
  const theveninEb = elementsCircuit(band, law, CARD_ELEMENTS, baselineControlV).theveninEb;
  const tp65 = p(rest.volts.tp65, "tp65");
  if (rest.anodeDrops === null) throw new Error(`restDiagnostic: the rest has no anode drops (band ${band}, law ${law})`);
  return {
    band,
    law,
    volts: {
      anode1: p(rest.volts.anode1, "anode1"), anode2: p(rest.volts.anode2, "anode2"), tp67: p(rest.volts.tp67, "tp67"),
      tp66: rest.volts.tp66, tp65, line: p(rest.volts.line, "line"),
    },
    d0: p(rest.d0, "d0"),
    iE0: p(rest.iE0, "I_E0"),
    iB0: p(rest.iB0, "I_B0"),
    vbe0: p(rest.vbe0, "Vbe0"),
    anodeDrops: { ...rest.anodeDrops },
    currents: { ...rest.currents },
    maxResidualA: rest.maxResidualA,
    base: { qn09RestCurrentA: -classic.eb / classic.rb, cutOffMarginVolts: -classic.eb },
    counterpart: { qn09RestCurrentA: p(rest.iE0, "I_E0"), cutOffMarginVolts: tp65 - theveninEb },
  };
}

/** Under decision 4(b): a rest-only control's (C) row. Not a ScoredRow: it is never counted and gives no reading. */
export interface RestOnlyRow {
  control: string;
  base: string;
  /** compareClosedLoop's figures for the control, with reading and agrees null. */
  figures: ClosedLoopRow;
  counted: false;
}

/** Under decision 4(b): the (C) rows of the rest-only control `control` (an id in REST_ONLY_CONTROLS). */
export function restOnlyRows(
  control: string, stages: readonly BandStages[], level: DrivenLevel, card: readonly CardStageCell[],
  drives: readonly CardDriveCell[], circuits: CircuitCells, laws: ReadonlyMap<Band, GainLaw>,
): RestOnlyRow[] {
  const v = REST_ONLY_CONTROLS.find((x) => x.id === control);
  if (v === undefined) throw new Error(`restOnlyRows: "${control}" is not a rest-only control`);
  const base = control.slice(0, -"-rest-only".length);
  return closedLoopRowsOf(v, stages, level, card, drives, circuits, laws).map((r): RestOnlyRow => ({
    control, base, figures: { ...r, reading: null, agrees: null }, counted: false,
  }));
}

/** Under decision 4(b): one quantity's model value under the base, the rest-only control and the counterpart. */
export interface RestOnlyStep {
  band: Band;
  inputDbv: DrivenLevel;
  quantity: ClosedLoopRow["quantity"];
  base: number;
  restOnly: number;
  counterpart: number;
  /** The rest placement. */
  baseToRestOnly: number;
  /** The elements. */
  restOnlyToCounterpart: number;
  baseToCounterpart: number;
}

/** A row's model value in its own unit: dBV for the mix, dB for a running gain, the stage figure otherwise. */
function modelValue(r: ClosedLoopRow): number {
  switch (r.kind) {
    case "mix":
      return r.modelDbv;
    case "gain":
      return r.modelDb;
    default:
      return r.model;
  }
}

/** Under decision 4(b): beside each base row, base to rest-only and rest-only to counterpart, by band, level and quantity. */
export function restOnlySteps(baseRows: readonly ClosedLoopRow[], restOnly: readonly RestOnlyRow[], counterpartRows: readonly ClosedLoopRow[]): RestOnlyStep[] {
  return baseRows.map((b): RestOnlyStep => {
    const key = (r: ClosedLoopRow): boolean => r.band === b.band && r.inputDbv === b.inputDbv && r.quantity === b.quantity;
    const where = `restOnlySteps band ${b.band} ${b.inputDbv} dBV ${b.quantity}`;
    const ro = restOnly.filter((r) => key(r.figures));
    const cp = counterpartRows.filter(key);
    const [r] = ro;
    const [c] = cp;
    if (ro.length !== 1 || r === undefined) throw new Error(`${where}: ${ro.length} rest-only rows`);
    if (cp.length !== 1 || c === undefined) throw new Error(`${where}: ${cp.length} counterpart rows`);
    if (r.base !== b.variant) throw new Error(`${where}: rest-only control ${r.control} beside base ${b.variant}`);
    if (baseVariantOf(c.variant).id !== b.variant) throw new Error(`${where}: counterpart ${c.variant} beside base ${b.variant}`);
    const base = modelValue(b);
    const restOnlyValue = modelValue(r.figures);
    const counterpart = modelValue(c);
    return {
      band: b.band, inputDbv: b.inputDbv, quantity: b.quantity, base, restOnly: restOnlyValue, counterpart,
      baseToRestOnly: restOnlyValue - base, restOnlyToCounterpart: counterpart - restOnlyValue, baseToCounterpart: counterpart - base,
    };
  });
}

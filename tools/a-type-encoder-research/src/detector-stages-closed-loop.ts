// The detector-stages comparison, closed loop (plan
// docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md, decisions 3 (C)
// and 4, operator-approved): the running model's stages (detectorStagesAt) under a detector
// variant beside the card's, over the last 100 ms. The loop is closed, so every stage sees the
// compressor output the whole loop sets; no stage is named as where an excess arises.
//
// Readings come only from the rectifier efficiency: agrees weakens; a positive gain effect
// supports; a negative one "<quantity>, under this variant, departs below the card" (operator,
// 2026-12-14). Under the six existing variants the transfer ratios tp66/tp67, tp65/tp66 and
// line/tp65 are 1 in the model by construction: they give no reading, each naming R3's omission
// that sizes it (operator, 2026-12-14, Task 6 review I1); their raw figures are still given. Under
// the six variants with the detector elements (detectorElementsOf(options) === "card") the three
// ratios are no longer 1 by construction, and each reads by the same rule as the rectifier
// efficiency (the elements plan docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md,
// decision 9, operator-approved 2026-12-14). The rises, the mix and the running gain are reported,
// not read.
//
// Eligibility is per row, on the nodes the row reads (decision 3, "every card node the cell
// reads"). A card node is stable when |change| and |zero-signal change| are under 1 mV (the control
// line also keeps its riseValid); a model node when its last two 100 ms means differ by under 1 mV.
//   - mix: no card node (the card's mix comes from the compressor input and output traces, which
//     carry no change columns); the model's line, the loop state that sets the compressor output
//     and so the mix (the probe keeps no window means of the mix itself).
//   - running gain: the card's splitter outputs; the model's line, as for the mix (the drive is
//     gain·mix).
//   - a rise: that node on the card and in the model.
//   - a transfer ratio: both of its nodes, on the card and in the model.
//   - the rectifier efficiency: the card's tp67 and splitter outputs; the model's tp67 and line.
// The card's later transfer ratios that carry a difference to the line size it; they are not
// gated.
import { acRms } from "@/ac-rms";
import { detectorElementsOf, detectorGainScaleOf } from "@/compressor-sim";
import { levelAgrees, nearBoundary, riseAgreement, riseGainEffectDb, type CircuitCell, type CircuitCells, type DrivenLevel, type Rule } from "@/control-voltage-comparison";
import { BANDS, type Band } from "@/detector";
import { modelGainDb } from "@/detector-replay";
import { cardTheveninGainDb, cardTransfers, circuitCellFor, replayDrive, theveninMix, type CardStageCell, type Stage } from "@/detector-stages-card";
import {
  cDepartsBelow,
  cSupports,
  cWeakens,
  checkSameCell,
  discriminating,
  gainAgrees,
  GAIN_LIMIT_DB,
  lineEquivalentVolts,
  MIX_LIMIT_DB,
  NOT_DISCRIMINATING,
  ratioLineEquivalentVolts,
  splittersStable,
  STABLE_LIMIT_V,
  stageAgrees,
  STAGE_LIMIT_DB,
  stagesStable,
  byConstructionReading,
  type ByConstructionReading,
  type ConstructedOmission,
  type CReading,
  type ScoredRow,
  type StageExclusion,
} from "@/detector-stages-rules";
import type { StageTrace } from "@/detector-stages-traces";
import { DETECTOR_VARIANTS, type BandStages, type DetectorVariant, type StageNode } from "@/detector-variants";
import type { GainLaw } from "@/gain-law";
import { lawFor } from "@/gain-law-file";

/** What (C) needs of the card's traces at a driven level. */
export interface CardDriveCell {
  band: Band;
  inputDbv: DrivenLevel;
  /** AC RMS of the Thevenin mix w_in·compressorInput + w_out·compressorOutput. */
  theveninMixRms: number;
  theveninGainDb: { emitter: number; collector: number };
  /** AC RMS of a = (emitter − collector)/2, the replay drive. */
  differentialRms: number;
}

const isDrivenLevel = (x: number | null): x is DrivenLevel => x === -45 || x === -40 || x === -30;

/** The card's Thevenin mix level, Thevenin gains and drive at a driven trace. */
export function cardDriveCell(trace: StageTrace): CardDriveCell {
  const level = trace.inputDbv;
  if (trace.run !== "driven" || !isDrivenLevel(level)) {
    throw new Error(`cardDriveCell needs a driven trace at -45, -40 or -30 dBV; band ${trace.band} is ${trace.run} at ${level} dBV`);
  }
  return {
    band: trace.band,
    inputDbv: level,
    theveninMixRms: acRms(theveninMix(trace)),
    theveninGainDb: cardTheveninGainDb(trace),
    differentialRms: replayDrive(trace).differentialRms,
  };
}

interface ClosedLoopBase extends ScoredRow {
  variant: string;
}

export interface ClosedLoopMixRow extends ClosedLoopBase {
  kind: "mix";
  quantity: "thevenin mix";
  modelDbv: number;
  cardDbv: number;
  /** Model minus card. */
  differenceDb: number;
  nearBoundary: boolean | null;
  reading: null;
}

export interface ClosedLoopGainRow extends ClosedLoopBase {
  kind: "gain";
  quantity: "running gain (emitter)" | "running gain (collector)";
  /** Drive RMS over Thevenin-mix RMS. */
  modelDb: number;
  cardDb: number;
  /** Model minus card. */
  differenceDb: number;
  /** The variant's amplifier gain by definition: the running gain duplicates it (drive = gain·mix). */
  definedGainDb: number;
  nearBoundary: boolean | null;
  reading: null;
}

interface ClosedLoopStageBase extends ClosedLoopBase {
  model: number;
  card: number;
  /** Model minus card, in the quantity's own unit. */
  difference: number;
  differencePercent: number;
  lineEquivalentVolts: number;
  gainEffectDb: number;
  nearBoundary: boolean | null;
}

export interface ClosedLoopRiseRow extends ClosedLoopStageBase {
  kind: "rise";
  quantity: "tp67 rise" | "tp66 rise" | "tp65 rise" | "line rise";
  /** The control-voltage comparison's rule (ii), descriptive only. */
  rule: Rule;
  ruleRatio: number | null;
  ruleAgrees: boolean;
  /** Rises are reported, not read: only the not-discriminating mark. */
  reading: typeof NOT_DISCRIMINATING | null;
}

export interface ClosedLoopTransferRow extends ClosedLoopStageBase {
  kind: "transfer";
  /** The ratios read only under the detector elements (decision 9 of the elements plan). */
  quantity: "rectifier efficiency" | "tp66/tp67" | "tp65/tp66" | "line/tp65";
  /** The card's rise the discriminating rule takes (the rise into the stage, for a ratio under the elements too: operator, 2026-12-15; for the efficiency, the card's tp67 rise). */
  cardRiseVolts: number;
  reading: CReading<ClosedLoopTransferRow["quantity"]> | typeof NOT_DISCRIMINATING | null;
}

/** Decision 4, (C) (operator, 2026-12-14): agrees weakens; otherwise a positive gain effect supports, a negative one departs below. */
function transferReading(agrees: boolean, gainEffectDb: number, quantity: ClosedLoopTransferRow["quantity"]): ClosedLoopTransferRow["reading"] {
  if (agrees) return cWeakens(quantity);
  return gainEffectDb > 0 ? cSupports(quantity) : cDepartsBelow(quantity);
}

/** A transfer ratio that is 1 in the model by construction: raw figures, no reading (operator, 2026-12-14, Task 6 review I1). */
export interface ClosedLoopConstructedRow extends ClosedLoopStageBase {
  kind: "constructed";
  quantity: "tp66/tp67" | "tp65/tp66" | "line/tp65";
  /** R3's omission that sizes it. */
  omission: ConstructedOmission;
  /** The card's rise into the stage. */
  cardRiseVolts: number;
  /** Null when excluded. */
  reading: ByConstructionReading | null;
}

export type ClosedLoopRow = ClosedLoopMixRow | ClosedLoopGainRow | ClosedLoopRiseRow | ClosedLoopTransferRow | ClosedLoopConstructedRow;

function only<T extends { band: Band; inputDbv: number }>(cells: readonly T[], band: Band, level: DrivenLevel, what: string): T {
  const found = cells.filter((c) => c.band === band && c.inputDbv === level);
  const [first] = found;
  if (found.length > 1) throw new Error(`compareClosedLoop: ${found.length} ${what} for band ${band} at ${level} dBV`);
  if (first === undefined) throw new Error(`compareClosedLoop: no ${what} for band ${band} at ${level} dBV`);
  return first;
}

function stagesFor(stages: readonly BandStages[], band: Band): BandStages {
  const found = stages.filter((s) => s.band === band);
  const [first] = found;
  if (found.length > 1) throw new Error(`compareClosedLoop: ${found.length} model stage entries for band ${band}`);
  if (first === undefined) throw new Error(`compareClosedLoop: no model stages for band ${band}`);
  return first;
}

function variantOf(variant: string): DetectorVariant {
  const v = DETECTOR_VARIANTS.find((x) => x.id === variant);
  if (v === undefined) throw new Error(`compareClosedLoop: unknown detector variant "${variant}"`);
  return v;
}

const dbv = (rms: number): number => 20 * Math.log10(rms);

/** One row per quantity per band for a variant's detectorStagesAt result at a driven level. */
export function compareClosedLoop(
  variant: string,
  stages: readonly BandStages[],
  level: DrivenLevel,
  card: readonly CardStageCell[],
  drives: readonly CardDriveCell[],
  circuits: CircuitCells,
  laws: ReadonlyMap<Band, GainLaw>,
): ClosedLoopRow[] {
  return closedLoopRowsOf(variantOf(variant), stages, level, card, drives, circuits, laws);
}

/**
 * compareClosedLoop's rows for a variant given whole: its gain scale and detectorElementsOf come
 * from its options. compareClosedLoop looks the variant up in DETECTOR_VARIANTS; the rest-only
 * controls (REST_ONLY_CONTROLS, not variants) come through here (detector-stages-elements.ts).
 */
export function closedLoopRowsOf(
  variant: DetectorVariant,
  stages: readonly BandStages[],
  level: DrivenLevel,
  card: readonly CardStageCell[],
  drives: readonly CardDriveCell[],
  circuits: CircuitCells,
  laws: ReadonlyMap<Band, GainLaw>,
): ClosedLoopRow[] {
  const scale = detectorGainScaleOf(variant.options);
  const elements = detectorElementsOf(variant.options);
  return BANDS.flatMap((band) => {
    const c = only(card, band, level, "card stage cells");
    const circuit = circuitCellFor(circuits, band, level);
    checkSameCell(c, circuit);
    return bandRows(variant.id, scale, elements, stagesFor(stages, band), level, c, only(drives, band, level, "card drive cells"), circuit, lawFor(laws, band));
  });
}

function bandRows(
  variant: string, scale: number, elements: "none" | "card", m: BandStages, level: DrivenLevel, c: CardStageCell, d: CardDriveCell, circuit: CircuitCell, law: GainLaw,
): ClosedLoopRow[] {
  const band = c.band;
  const exclusionOf = (cardStages: readonly Stage[], splitters: boolean, modelNodes: readonly StageNode[]): StageExclusion | null => {
    if (!stagesStable(c, circuit, cardStages) || (splitters && !splittersStable(c))) return "card node not stable";
    if (modelNodes.some((k) => Math.abs(m.lastWindowChanges[k]) >= STABLE_LIMIT_V)) return "model not stable";
    return null;
  };
  const base = { variant, band, inputDbv: level };
  const rows: ClosedLoopRow[] = [];

  const mixDiff = dbv(m.theveninMixRms) - dbv(d.theveninMixRms);
  const mixExcluded = exclusionOf([], false, ["line"]);
  rows.push({
    ...base, excluded: mixExcluded, kind: "mix", quantity: "thevenin mix", modelDbv: dbv(m.theveninMixRms), cardDbv: dbv(d.theveninMixRms), differenceDb: mixDiff,
    discriminating: null, agrees: mixExcluded === null ? levelAgrees(mixDiff) : null,
    nearBoundary: mixExcluded === null ? nearBoundary(mixDiff, MIX_LIMIT_DB) : null, reading: null,
  });
  const runningDb = 20 * Math.log10(m.driveRms / m.theveninMixRms);
  const gainExcluded = exclusionOf([], true, ["line"]);
  for (const output of ["emitter", "collector"] as const) {
    const differenceDb = runningDb - d.theveninGainDb[output];
    rows.push({
      ...base, excluded: gainExcluded, kind: "gain", quantity: output === "emitter" ? "running gain (emitter)" : "running gain (collector)",
      modelDb: runningDb, cardDb: d.theveninGainDb[output], differenceDb, definedGainDb: modelGainDb(band, scale),
      discriminating: null, agrees: gainExcluded === null ? gainAgrees(differenceDb) : null,
      nearBoundary: gainExcluded === null ? nearBoundary(differenceDb, GAIN_LIMIT_DB) : null, reading: null,
    });
  }

  const t = cardTransfers(c);
  const down = { tp67: [t.tp66OverTp67, t.tp65OverTp66, t.lineOverTp65], tp66: [t.tp65OverTp66, t.lineOverTp65], tp65: [t.lineOverTp65], line: [] };
  const scoredStage = (lineEq: number, cardRise: number, excluded: StageExclusion | null) => {
    const gainEffectDb = riseGainEffectDb(law, circuit, lineEq);
    const disc = discriminating(law, circuit, lineEq, cardRise);
    const scored = excluded === null && disc;
    return {
      excluded, lineEquivalentVolts: lineEq, gainEffectDb, discriminating: disc,
      agrees: scored ? stageAgrees(gainEffectDb) : null,
      nearBoundary: scored ? nearBoundary(gainEffectDb, STAGE_LIMIT_DB) : null,
    };
  };
  type Gate = { cardStages: readonly Stage[]; splitters: boolean; modelNodes: readonly StageNode[] };
  const rises: ({ quantity: ClosedLoopRiseRow["quantity"]; model: number; card: number; downstream: readonly number[] } & Gate)[] = [
    { quantity: "tp67 rise", model: m.rises.tp67, card: c.rises.rectifier, downstream: down.tp67, cardStages: ["rectifier"], splitters: false, modelNodes: ["tp67"] },
    { quantity: "tp66 rise", model: m.rises.tp66, card: c.rises.preIntegrator, downstream: down.tp66, cardStages: ["preIntegrator"], splitters: false, modelNodes: ["tp66"] },
    { quantity: "tp65 rise", model: m.rises.tp65, card: c.rises.follower, downstream: down.tp65, cardStages: ["follower"], splitters: false, modelNodes: ["tp65"] },
    { quantity: "line rise", model: m.rises.line, card: c.rises.control, downstream: down.line, cardStages: ["control"], splitters: false, modelNodes: ["line"] },
  ];
  for (const r of rises) {
    const rule = riseAgreement(r.model, r.card);
    const excluded = exclusionOf(r.cardStages, r.splitters, r.modelNodes);
    const s = scoredStage(lineEquivalentVolts(rule.differenceVolts, r.downstream), r.card, excluded);
    rows.push({
      ...base, kind: "rise", quantity: r.quantity, model: r.model, card: r.card, difference: rule.differenceVolts,
      differencePercent: (100 * rule.differenceVolts) / r.card, ...s,
      rule: rule.rule, ruleRatio: rule.ratio, ruleAgrees: rule.agrees,
      reading: excluded === null && !s.discriminating ? NOT_DISCRIMINATING : null,
    });
  }

  // The rectifier efficiency: tp67's rise over the drive's AC RMS (the card's: over a's), its
  // difference carried from the drive into the rectifier at the card's a.
  {
    const model = m.rises.tp67 / m.driveRms;
    const cardEff = c.rises.rectifier / d.differentialRms;
    const excluded = exclusionOf(["rectifier"], true, ["tp67", "line"]);
    const s = scoredStage(ratioLineEquivalentVolts(model, cardEff, d.differentialRms, down.tp67), c.rises.rectifier, excluded);
    const difference = model - cardEff;
    rows.push({
      ...base, kind: "transfer", quantity: "rectifier efficiency", model, card: cardEff, difference, cardRiseVolts: c.rises.rectifier,
      differencePercent: (100 * difference) / cardEff, ...s,
      reading: excluded !== null ? null : !s.discriminating ? NOT_DISCRIMINATING : transferReading(s.agrees === true, s.gainEffectDb, "rectifier efficiency"),
    });
  }

  // The three transfer ratios. Without the elements they are 1 by construction: raw figures and
  // gain effect, no reading. With them (decision 9) each reads as the rectifier efficiency does.
  const constructed: ({ quantity: ClosedLoopConstructedRow["quantity"]; omission: ConstructedOmission; model: number; card: number; riseInto: number; downstream: readonly number[] } & Gate)[] = [
    {
      quantity: "tp66/tp67", omission: "Qn09 base current", model: m.rises.tp66 / m.rises.tp67, card: t.tp66OverTp67, riseInto: c.rises.rectifier,
      downstream: down.tp66, cardStages: ["rectifier", "preIntegrator"], splitters: false, modelNodes: ["tp67", "tp66"],
    },
    {
      quantity: "tp65/tp66", omission: "follower Vbe", model: m.rises.tp65 / m.rises.tp66, card: t.tp65OverTp66, riseInto: c.rises.preIntegrator,
      downstream: down.tp65, cardStages: ["preIntegrator", "follower"], splitters: false, modelNodes: ["tp66", "tp65"],
    },
    {
      quantity: "line/tp65", omission: "control-line leak", model: m.rises.line / m.rises.tp65, card: t.lineOverTp65, riseInto: c.rises.follower,
      downstream: down.line, cardStages: ["follower", "control"], splitters: false, modelNodes: ["tp65", "line"],
    },
  ];
  for (const r of constructed) {
    const excluded = exclusionOf(r.cardStages, r.splitters, r.modelNodes);
    const lineEq = ratioLineEquivalentVolts(r.model, r.card, r.riseInto, r.downstream);
    const difference = r.model - r.card;
    if (elements === "card") {
      // The discriminating test takes the card's rise into the stage (operator, 2026-12-15).
      const s = scoredStage(lineEq, r.riseInto, excluded);
      rows.push({
        ...base, kind: "transfer", quantity: r.quantity, model: r.model, card: r.card, difference, cardRiseVolts: r.riseInto,
        differencePercent: (100 * difference) / r.card, ...s,
        reading: excluded !== null ? null : !s.discriminating ? NOT_DISCRIMINATING : transferReading(s.agrees === true, s.gainEffectDb, r.quantity),
      });
      continue;
    }
    rows.push({
      ...base, kind: "constructed", quantity: r.quantity, omission: r.omission, model: r.model, card: r.card, difference, cardRiseVolts: r.riseInto,
      differencePercent: (100 * difference) / r.card, excluded, lineEquivalentVolts: lineEq, gainEffectDb: riseGainEffectDb(law, circuit, lineEq),
      discriminating: null, agrees: null, nearBoundary: null,
      reading: excluded !== null ? null : byConstructionReading(r.omission),
    });
  }
  return rows;
}

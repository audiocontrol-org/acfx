// The control-voltage comparison (plan decisions 2 and 3, operator-approved): the block model's
// control voltages under each detector variant beside the CAT22 card's (the vendored diagnostic
// fixture, read by control-voltage-circuit.ts). The thresholds are screening thresholds that sort
// outcomes for reading; none is a measured uncertainty of these nodes. Nothing here is fitted,
// tuned or adopted from the outcome.
//
//   (i)   baseline: the model's rest (the law's baselineControlV, by construction) minus the
//         circuit's zero-signal mean; agrees under 1 mV;
//   (ii)  rise: the model's 2 s probe mean minus baselineControlV, beside the circuit's rise;
//         scored only for eligible cells; ±10% of the circuit's rise where |rise| ≥ 10 mV, else
//         ±1 mV absolute; its gain effect in dB is given beside it;
//   (iii) the law's gain at the circuit's own operating point minus the circuit's compressor
//         gain (an operating-point proxy), with the law's gain spread across the circuit's ripple;
//   (iv)  the compressor input level in the running model beside the circuit's, within 0.5 dB;
//         the analog design's level is a diagnostic and scores nothing.
import { abs, mul, response } from "@/analog";
import { inputLowPass } from "@/band-filters";
import { bandFilter } from "@/block-sim";
import type { CircuitCell, CircuitCells, CircuitZero, DrivenLevel } from "@/control-voltage-circuit";
import { BANDS, type Band } from "@/detector";
import type { BandControl } from "@/detector-variants";
import { gainDb, type GainLaw } from "@/gain-law";
import { lawFor } from "@/gain-law-file";

export { circuitCells, DRIVEN_LEVELS } from "@/control-voltage-circuit";
export type { CircuitCell, CircuitCells, CircuitZero, DrivenLevel } from "@/control-voltage-circuit";

const COMPARISON_HZ = 1000;
/** (i): the circuit's own settling scale. */
const BASELINE_LIMIT_V = 0.001;
/** (iii), (iv): C3's tolerance on total encoder gain. */
const LEVEL_LIMIT_DB = 0.5;
/** (ii): the circuit's |rise| at and above which the relative rule applies. */
const RELATIVE_RULE_FROM_V = 0.01;
/** (ii): C6's timing tolerance, as a fraction of the circuit's rise. */
const RELATIVE_LIMIT = 0.1;
/** (ii): the absolute limit for small rises. */
const ABSOLUTE_LIMIT_V = 0.001;
/** Eligibility: the model's last two 100 ms means agree within 1 mV (the circuit's control rule). */
const STABLE_LIMIT_V = 0.001;
/** (iii): the ripple spread under which a residual supports the gain law (half the level limit). */
const RIPPLE_LIMIT_DB = 0.25;

export type Rule = "absolute-1mV" | "relative-10pct";
export type Exclusion = "circuit rise not valid" | "model not stable";
export type GainLawReading = "agrees" | "supports gain law" | "unresolved";

function dbv(rms: number): number {
  return 20 * Math.log10(rms);
}

function checkBand(law: GainLaw, cell: CircuitCell): void {
  if (law.band !== cell.band) throw new Error(`gain law for band ${law.band} applied to a band ${cell.band} cell`);
}

/** The analog design's compressor input level in dBV: |inputLowPass · bandFilter(n)| at f, plus the pin-10 level. Diagnostic only. */
export function analogCompressorInputDbv(band: Band, pin10Dbv: number, frequencyHz: number): number {
  return dbv(abs(mul(response(inputLowPass(), frequencyHz), response(bandFilter(band), frequencyHz)))) + pin10Dbv;
}

/** (iii): the law's gain at the circuit's mean control voltage and input level, minus the circuit's compressor gain. */
export function gainLawResidualDb(law: GainLaw, cell: CircuitCell): number {
  checkBand(law, cell);
  return gainDb(law, cell.controlMeanVolts, dbv(cell.compressorInputRms), COMPARISON_HZ) - cell.compressorGainDb;
}

/** (iii): the law's gain at the circuit's minimum control voltage minus at its maximum, at the cell's input level. */
export function rippleGainSpreadDb(law: GainLaw, cell: CircuitCell): number {
  checkBand(law, cell);
  const inDbv = dbv(cell.compressorInputRms);
  return gainDb(law, cell.controlMinVolts, inDbv, COMPARISON_HZ) - gainDb(law, cell.controlMaxVolts, inDbv, COMPARISON_HZ);
}

/**
 * (ii), plan decision 2: what a rise difference d (model minus circuit, volts) means in gain: the
 * law's gain at the circuit's mean control voltage minus at that voltage plus d, at the circuit's
 * input level. Sign: the result is the gain the model loses relative to the card at that
 * operating point. The law's gain falls as the control voltage rises, so a positive d (the model
 * rising more than the card) gives a positive effect.
 */
export function riseGainEffectDb(law: GainLaw, cell: CircuitCell, riseDifferenceVolts: number): number {
  checkBand(law, cell);
  const inDbv = dbv(cell.compressorInputRms);
  return gainDb(law, cell.controlMeanVolts, inDbv, COMPARISON_HZ) - gainDb(law, cell.controlMeanVolts + riseDifferenceVolts, inDbv, COMPARISON_HZ);
}

/**
 * (ii): the relative rule where the circuit's |rise| ≥ 10 mV (agrees within ±10% of it, ratio
 * model/circuit), else the absolute rule (agrees within 1 mV; the ratio is null).
 */
export function riseAgreement(
  modelRiseVolts: number,
  circuitRiseVolts: number,
): { rule: Rule; differenceVolts: number; ratio: number | null; agrees: boolean } {
  const differenceVolts = modelRiseVolts - circuitRiseVolts;
  if (Math.abs(circuitRiseVolts) < RELATIVE_RULE_FROM_V) {
    return { rule: "absolute-1mV", differenceVolts, ratio: null, agrees: Math.abs(differenceVolts) <= ABSOLUTE_LIMIT_V };
  }
  return {
    rule: "relative-10pct",
    differenceVolts,
    ratio: modelRiseVolts / circuitRiseVolts,
    agrees: Math.abs(differenceVolts) <= RELATIVE_LIMIT * Math.abs(circuitRiseVolts),
  };
}

/** (i): under 1 mV. */
export function baselineAgrees(differenceVolts: number): boolean {
  return Math.abs(differenceVolts) < BASELINE_LIMIT_V;
}

/** (iii), (iv): within 0.5 dB. */
export function levelAgrees(differenceDb: number): boolean {
  return Math.abs(differenceDb) <= LEVEL_LIMIT_DB;
}

/** Within ±50% of the threshold: 0.5·threshold ≤ |value| ≤ 1.5·threshold. */
export function nearBoundary(value: number, threshold: number): boolean {
  const v = Math.abs(value);
  return v >= 0.5 * threshold && v <= 1.5 * threshold;
}

/** (iii): "unresolved" when the residual exceeds 0.5 dB and the ripple spread is at least 0.25 dB. */
export function gainLawReading(residualDb: number, rippleSpreadDb: number): GainLawReading {
  if (levelAgrees(residualDb)) return "agrees";
  return Math.abs(rippleSpreadDb) < RIPPLE_LIMIT_DB ? "supports gain law" : "unresolved";
}

export interface ComparisonRow {
  variant: string;
  band: Band;
  inputDbv: DrivenLevel;
  /** (i): the model's rest (baselineControlV) minus the circuit's zero-signal mean. */
  baselineDifferenceVolts: number;
  baselineAgrees: boolean;
  excluded: Exclusion | null;
  modelRiseVolts: number;
  circuitRiseVolts: number;
  /** Model minus circuit. */
  riseDifferenceVolts: number;
  riseRatio: number | null;
  riseRule: Rule;
  /** Null when the cell is excluded: an excluded cell is never scored. */
  riseAgrees: boolean | null;
  riseGainEffectDb: number;
  gainLawResidualDb: number;
  rippleGainSpreadDb: number;
  gainLawReading: GainLawReading;
  gainLawAgrees: boolean;
  modelInputDbv: number;
  circuitInputDbv: number;
  /** Model minus circuit. */
  inputLevelDifferenceDb: number;
  inputLevelAgrees: boolean;
  /** The analog design's level: a diagnostic beside (iv), scoring nothing. */
  analogInputDbv: number;
  nearBoundary: {
    baseline: boolean;
    /** Null when the cell is excluded. */
    rise: boolean | null;
    gainLaw: boolean;
    rippleSpread: boolean;
    inputLevel: boolean;
  };
}

function modelFor(model: readonly BandControl[], band: Band): BandControl {
  const found = model.filter((m) => m.band === band);
  if (found.length !== 1) throw new Error(`model control: expected one entry for band ${band}, got ${found.length}`);
  const m = found[0];
  if (m === undefined) throw new Error(`model control: no entry for band ${band}`);
  return m;
}

function circuitFor(circuit: CircuitCells, band: Band, level: DrivenLevel): { cell: CircuitCell; zero: CircuitZero } {
  const cell = circuit.driven.find((c) => c.band === band && c.inputDbv === level);
  if (cell === undefined) throw new Error(`circuit: no driven cell for band ${band} at ${level} dBV`);
  const zero = circuit.zero.find((z) => z.band === band);
  if (zero === undefined) throw new Error(`circuit: no zero-signal mean for band ${band}`);
  return { cell, zero };
}

/** Circuit rise not valid takes precedence; then a model whose last two 100 ms means differ by 1 mV or more. */
function exclusionOf(cell: CircuitCell, m: BandControl): Exclusion | null {
  if (!cell.riseValid) return "circuit rise not valid";
  if (Math.abs(m.lastWindowChangeVolts) >= STABLE_LIMIT_V) return "model not stable";
  return null;
}

function compareBand(variant: string, m: BandControl, level: DrivenLevel, cell: CircuitCell, zero: CircuitZero, law: GainLaw): ComparisonRow {
  const baseline = law.context.baselineControlV;
  const baselineDifferenceVolts = baseline - zero.controlMeanVolts;
  const excluded = exclusionOf(cell, m);
  const modelRiseVolts = m.meanVolts - baseline;
  const rise = riseAgreement(modelRiseVolts, cell.controlRiseVolts);
  const riseLimit = rise.rule === "absolute-1mV" ? ABSOLUTE_LIMIT_V : RELATIVE_LIMIT * Math.abs(cell.controlRiseVolts);
  const residual = gainLawResidualDb(law, cell);
  const spread = rippleGainSpreadDb(law, cell);
  const modelInputDbv = dbv(m.compressorInputRms);
  const circuitInputDbv = dbv(cell.compressorInputRms);
  const inputLevelDifferenceDb = modelInputDbv - circuitInputDbv;
  return {
    variant,
    band: cell.band,
    inputDbv: level,
    baselineDifferenceVolts,
    baselineAgrees: baselineAgrees(baselineDifferenceVolts),
    excluded,
    modelRiseVolts,
    circuitRiseVolts: cell.controlRiseVolts,
    riseDifferenceVolts: rise.differenceVolts,
    riseRatio: rise.ratio,
    riseRule: rise.rule,
    riseAgrees: excluded === null ? rise.agrees : null,
    riseGainEffectDb: riseGainEffectDb(law, cell, rise.differenceVolts),
    gainLawResidualDb: residual,
    rippleGainSpreadDb: spread,
    gainLawReading: gainLawReading(residual, spread),
    gainLawAgrees: levelAgrees(residual),
    modelInputDbv,
    circuitInputDbv,
    inputLevelDifferenceDb,
    inputLevelAgrees: levelAgrees(inputLevelDifferenceDb),
    analogInputDbv: analogCompressorInputDbv(cell.band, level, COMPARISON_HZ),
    nearBoundary: {
      baseline: nearBoundary(baselineDifferenceVolts, BASELINE_LIMIT_V),
      rise: excluded === null ? nearBoundary(rise.differenceVolts, riseLimit) : null,
      gainLaw: nearBoundary(residual, LEVEL_LIMIT_DB),
      rippleSpread: nearBoundary(spread, RIPPLE_LIMIT_DB),
      inputLevel: nearBoundary(inputLevelDifferenceDb, LEVEL_LIMIT_DB),
    },
  };
}

/** One row per band for a variant's controlVoltsAt result at a driven level. */
export function compareVariant(
  variant: string,
  model: readonly BandControl[],
  level: DrivenLevel,
  circuit: CircuitCells,
  laws: ReadonlyMap<Band, GainLaw>,
): ComparisonRow[] {
  return BANDS.map((band) => {
    const { cell, zero } = circuitFor(circuit, band, level);
    return compareBand(variant, modelFor(model, band), level, cell, zero, lawFor(laws, band));
  });
}

/** Rise agreement counted out of the eligible cells; the excluded cells listed with their reasons. */
export function eligibleCounts(rows: readonly ComparisonRow[]): {
  eligible: number;
  agrees: number;
  excluded: readonly { row: ComparisonRow; reason: Exclusion }[];
} {
  const excluded: { row: ComparisonRow; reason: Exclusion }[] = [];
  let eligible = 0;
  let agrees = 0;
  for (const row of rows) {
    if (row.excluded !== null) {
      excluded.push({ row, reason: row.excluded });
      continue;
    }
    eligible++;
    if (row.riseAgrees === true) agrees++;
  }
  return { eligible, agrees, excluded };
}

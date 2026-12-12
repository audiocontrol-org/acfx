// The two sums of the CAT22 block model.
//
// Correction sum: the four mixing resistors Rn09 run from the compressor outputs (taken as
// ideal voltage sources) to the common line at Q530's base. With a load conductance G_L on
// the line, band n's weight is G_n / (sum of G_k over bands on + G_L). The band-off rule
// removes Rn09, so the remaining weights rise.
//
// Output sum: the Output 2 amplifier's summing node (Q541's base). The direct path enters
// through R541 from tp33; the correction path enters as Q540's collector current, Q540 being
// a common-base stage driven from pin 7 through C540 and R542 into its emitter (tp61, R543
// to ground). Q541-Q542 is a series-feedback pair, gain 1 + R548/R547, so the summing node
// is a voltage node, not a virtual earth: the record path's weight against the direct path
// is the collector current times R541, per volt at pin 7.
import { cardValue } from "@/card-values";
import { THERMAL_VOLTAGE } from "@/diode";

export type Band = 1 | 2 | 3 | 4;
export const BANDS: readonly Band[] = [1, 2, 3, 4];

export function mixingResistor(band: Band): number {
  return cardValue(`R${band}09`);
}

function onConductance(bandsOn: readonly Band[]): number {
  return bandsOn.reduce((sum, b) => sum + 1 / mixingResistor(b), 0);
}

/** Weight of band `band` at the common line, with the line loaded by loadSiemens. */
export function correctionWeight(band: Band, bandsOn: readonly Band[], loadSiemens: number): number {
  if (!bandsOn.includes(band)) throw new Error(`band ${band} is off: it has no weight at the common line`);
  return 1 / mixingResistor(band) / (onConductance(bandsOn) + loadSiemens);
}

/**
 * The load conductance on the common line implied by a measured (or simulated) line/drive
 * ratio for one band, with every band on the line held at 0 V except the driven one.
 */
export function impliedLineLoad(band: Band, bandsOn: readonly Band[], lineOverDrive: number): number {
  if (!(lineOverDrive > 0 && lineOverDrive < 1)) throw new Error(`line/drive ratio must lie in (0, 1): ${lineOverDrive}`);
  return 1 / mixingResistor(band) / lineOverDrive - onConductance(bandsOn);
}

export function riseDb(before: number, after: number): number {
  return 20 * Math.log10(after / before);
}

export interface RecordPath {
  emitterCurrentA: number;
  reOhm: number;
  alpha: number;
  /** Q540 collector current per volt at pin 7. */
  transconductanceS: number;
  /** Record-path weight at the summing node against the direct path's 1 (both via R541). */
  weightAtSum: number;
  /** Small-signal input impedance at pin 7: R544 || (R542 + re || R543). */
  pin7InputOhm: number;
}

/**
 * The record path through Q540, from its emitter operating point (the tp61 DC voltage).
 * re = VT / Ie; alpha = BF / (1 + BF) with Q540's stand-in BF (BC169.BF).
 */
export function recordPath(tp61Volts: number): RecordPath {
  const r541 = cardValue("R541");
  const r542 = cardValue("R542");
  const r543 = cardValue("R543");
  const r544 = cardValue("R544");
  const bf = cardValue("BC169.BF");
  if (!(tp61Volts > 0)) throw new Error(`tp61 must be positive for Q540 to conduct: ${tp61Volts}`);
  const emitterCurrentA = tp61Volts / r543;
  const reOhm = THERMAL_VOLTAGE / emitterCurrentA;
  const alpha = bf / (1 + bf);
  const reParallel = (reOhm * r543) / (reOhm + r543);
  const emitterShare = r543 / (r543 + reOhm);
  const transconductanceS = (alpha * emitterShare) / (r542 + reParallel);
  const branch = r542 + reParallel;
  return {
    emitterCurrentA,
    reOhm,
    alpha,
    transconductanceS,
    weightAtSum: transconductanceS * r541,
    pin7InputOhm: (r544 * branch) / (r544 + branch),
  };
}

/** The idealised record weight R541 / R542 (re = 0, alpha = 1, R543 open). */
export function idealRecordWeight(): number {
  return cardValue("R541") / cardValue("R542");
}

/** The Output 2 amplifier's feedback-pair gain, 1 + R548/R547. */
export function output2Gain(): number {
  return 1 + cardValue("R548") / cardValue("R547");
}

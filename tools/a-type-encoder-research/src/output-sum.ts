// The output sum of the CAT22 block model: the Output 2 amplifier's summing node (Q541's
// base).
//
// The direct path enters through R541 from tp33. The correction path enters as Q540's
// collector current. Q540 is common-base: R540 (to the 10 V rail) and R545 (to ground) bias
// its base with no bypass capacitor, so the base sees Rb = R540 || R545. Pin 7 drives its
// emitter (tp61, R543 to ground) through C540 and R542. Looking into the emitter, the
// resistance is re' = re + Rb/(BF + 1).
//
// Q541-Q542 is a series-feedback pair, gain 1 + R548/R547, so the summing node is a voltage
// node, not a virtual earth. The record path's weight against the direct path is the
// collector current times R541, per volt at pin 7.
import { cardValue } from "@/card-values";
import { THERMAL_VOLTAGE } from "@/diode";

export interface RecordPath {
  emitterCurrentA: number;
  reOhm: number;
  /** Rb = R540 || R545, Q540's unbypassed base resistance. */
  baseResistanceOhm: number;
  /** re' = re + Rb / (BF + 1). */
  emitterInputOhm: number;
  alpha: number;
  /** Q540 collector current per volt at pin 7 (in band, C540 a short). */
  transconductanceS: number;
  /** Record-path weight at the summing node against the direct path's 1 (both via R541). */
  weightAtSum: number;
  /** Small-signal input impedance at pin 7 in band: R544 || (R542 + re' || R543). */
  pin7InputOhm: number;
  /** The high-pass corner of C540 against R542 + re' || R543. */
  c540CornerHz: number;
}

function parallel(a: number, b: number): number {
  return (a * b) / (a + b);
}

/**
 * The record path through Q540, from its emitter operating point (the tp61 DC voltage).
 * re = VT / Ie; alpha = BF / (1 + BF), with Q540's stand-in BF (BC169.BF; Q540 is a BC169C).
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
  const baseResistanceOhm = parallel(cardValue("R540"), cardValue("R545"));
  const emitterInputOhm = reOhm + baseResistanceOhm / (bf + 1);
  const alpha = bf / (1 + bf);
  const branch = r542 + parallel(emitterInputOhm, r543);
  const emitterShare = r543 / (r543 + emitterInputOhm);
  const transconductanceS = (alpha * emitterShare) / branch;
  return {
    emitterCurrentA,
    reOhm,
    baseResistanceOhm,
    emitterInputOhm,
    alpha,
    transconductanceS,
    weightAtSum: transconductanceS * r541,
    pin7InputOhm: parallel(r544, branch),
    c540CornerHz: 1 / (2 * Math.PI * cardValue("C540") * branch),
  };
}

/** The idealised record weight R541 / R542 (re' = 0, alpha = 1, R543 open). */
export function idealRecordWeight(): number {
  return cardValue("R541") / cardValue("R542");
}

/** The Output 2 amplifier's feedback-pair gain, 1 + R548/R547. */
export function output2Gain(): number {
  return 1 + cardValue("R548") / cardValue("R547");
}

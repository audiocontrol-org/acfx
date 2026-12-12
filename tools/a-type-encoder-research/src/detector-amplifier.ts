// Corrections to the ideal detector model (Estimated): Qn07's finite open-loop gain, the
// phase splitter's emitter resistance, the coupling corners and the rectifier's rest
// point. Each rests on an Estimated base-emitter drop and the BC169 stand-in beta.
import { cardValue } from "@/card-values";
import { detectorWeights, isBand, type Band } from "@/detector";
import { THERMAL_VOLTAGE, pwlDiode } from "@/diode";

/** Qn07's and Qn08's base-emitter drop at about 1-4 mA (Estimated). */
export const VBE_ESTIMATE = 0.65;

const par = (a: number, b: number): number => (a * b) / (a + b);

function band(n: number): Band {
  if (!isBand(n)) throw new Error(`No CAT22 compressor band ${n}: bands are 1-4`);
  return n;
}

const r = (b: Band, num: string): number => cardValue(`R${b}${num}`);
const c = (b: Band, num: string): number => cardValue(`C${b}${num}`);

export interface AmplifierOperatingPoint {
  /** Qn07 collector (DC), base current neglected. */
  collectorV: number;
  collectorCurrentA: number;
  gmS: number;
  rpiOhm: number;
  /** Qn08 emitter current and its small-signal emitter resistance. */
  splitterCurrentA: number;
  splitterReOhm: number;
  /** Qn07's collector load: Rn29 || Rn30 || Qn08's base input. */
  loadOhm: number;
}

/**
 * DC: Qn07's base sits one Vbe up, Rn27 carries Vbe/Rn27 and Rn28 the same current, so the
 * collector is Vbe·(1 + Rn28/Rn27); Rn29 from 18 V supplies the collector, Rn30 and Rn28.
 * Qn08's emitter is one Vbe below that, across Rn31.
 */
export function amplifierOperatingPoint(
  bandNumber: number,
  vbe: number = VBE_ESTIMATE,
  beta: number = cardValue("BC169.BF"),
): AmplifierOperatingPoint {
  const b = band(bandNumber);
  if (!(beta > 0)) throw new Error(`transistor beta must be positive, got ${beta}`);
  const vc = vbe * (1 + r(b, "28") / r(b, "27"));
  const ic = (cardValue("rail_18v") - vc) / r(b, "29") - vc / r(b, "30") - vbe / r(b, "27");
  if (!(ic > 0)) throw new Error(`band ${b}: Qn07 has no collector current at Vbe ${vbe}`);
  const ie = (vc - vbe) / r(b, "31");
  const re = THERMAL_VOLTAGE / ie;
  const gm = ic / THERMAL_VOLTAGE;
  const splitterIn = beta * (re + par(r(b, "31"), r(b, "34")));
  return {
    collectorV: vc,
    collectorCurrentA: ic,
    gmS: gm,
    rpiOhm: beta / gm,
    splitterCurrentA: ie,
    splitterReOhm: re,
    loadOhm: par(par(r(b, "29"), r(b, "30")), splitterIn),
  };
}

/**
 * Gain from the Thevenin mix to the splitter's emitter drive with a finite transistor:
 * nodal solution of the shunt-feedback stage (source Rn25 || Rn26, Rn27 and rpi to ground,
 * Rn28 collector to base, gm into the load), times the emitter gain (Rn31 || Rn34)/(that + re).
 */
export function finiteAmplifierGain(
  bandNumber: number,
  vbe: number = VBE_ESTIMATE,
  beta: number = cardValue("BC169.BF"),
): number {
  const b = band(bandNumber);
  const op = amplifierOperatingPoint(b, vbe, beta);
  const rs = detectorWeights(b).sourceOhm;
  const r28 = r(b, "28");
  const k = (op.gmS - 1 / r28) / (1 / op.loadOhm + 1 / r28);
  const g = 1 / rs + 1 / r(b, "27") + 1 / op.rpiOhm + 1 / r28;
  const stage = k / (rs * (g + k / r28));
  const re31 = par(r(b, "31"), r(b, "34"));
  return stage * (re31 / (re31 + op.splitterReOhm));
}

export interface CouplingCorners {
  /** Cn07 with the mix source and the amplifier's input resistance. */
  c07Hz: number;
  /** Cn08 between the collector (Rn32) and Rn33. */
  c08Hz: number;
  /** Cn09 between the emitter (re) and Rn34. */
  c09Hz: number;
}

export function couplingCorners(bandNumber: number, vbe: number = VBE_ESTIMATE): CouplingCorners {
  const b = band(bandNumber);
  const op = amplifierOperatingPoint(b, vbe);
  const r28 = r(b, "28");
  const k = (op.gmS - 1 / r28) / (1 / op.loadOhm + 1 / r28);
  const rin = 1 / (1 / r(b, "27") + 1 / op.rpiOhm + (1 + k) / r28);
  const corner = (cap: number, ohm: number): number => 1 / (2 * Math.PI * cap * ohm);
  return {
    c07Hz: corner(c(b, "07"), detectorWeights(b).sourceOhm + rin),
    c08Hz: corner(c(b, "08"), r(b, "32") + r(b, "33")),
    c09Hz: corner(c(b, "09"), op.splitterReOhm + r(b, "34")),
  };
}

export interface RectifierRest {
  referenceCurrentA: number;
  thresholdV: number;
  /** Bias across Dn02/Dn03 at rest: 3.8 V rail less 3.2 V rail. */
  biasV: number;
  /** Signal needed before the rectifier output moves: max(0, threshold - bias). */
  deadZoneV: number;
  /** Rest cathode (tp67 in band 1) with the PWL diodes. */
  restCathodeV: number;
}

/**
 * At rest both rectifier diodes see the 3.8 V rail through Rn33 and Rn34 (in parallel) and
 * the 3.2 V rail through Rn35; Cn10 blocks DC into the pre-integrator and Qn09's base current
 * is neglected.
 */
export function rectifierRest(bandNumber: number, referenceCurrentA: number): RectifierRest {
  const b = band(bandNumber);
  const d = pwlDiode("1N914", referenceCurrentA);
  const hi = cardValue("rail_3v8");
  const lo = cardValue("rail_3v2");
  const bias = hi - lo;
  const rSrc = par(r(b, "33"), r(b, "34")) + d.onResistanceOhm / 2;
  const i = Math.max(0, (bias - d.thresholdV) / (rSrc + r(b, "35")));
  return {
    referenceCurrentA,
    thresholdV: d.thresholdV,
    biasV: bias,
    deadZoneV: Math.max(0, d.thresholdV - bias),
    restCathodeV: lo + i * r(b, "35"),
  };
}

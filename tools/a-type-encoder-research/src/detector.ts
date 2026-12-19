// The CAT22 compressor detector, rectifier and integrators of each band, from card values.
// The derivation and its assumptions are in docs/a-type-encoder/research/detector.md.
//
// Signal path (band n): the compressor input (through Rn26) and output (through Rn25) mix
// into Cn07 and the shunt-feedback amplifier Qn07 (Rn27 base to ground, Rn28 collector to
// base); the phase splitter Qn08 (Rn32 collector load, Rn31 emitter load) drives the
// full-wave rectifier Dn02/Dn03 through Cn08/Cn09 (anodes biased by Rn33/Rn34 from 3.8 V,
// cathodes pulled by Rn35 toward 3.2 V); the pre-integrator Rn36 (bypassed by Dn04-Dn05)
// into Rn37 and Cn10; the follower Qn09; the non-linear integrator Rn40 (bypassed by
// Dn06-Dn07 for attack and Dn08 for release) into Cn06 on the control line.
import { polyMul, type TransferFunction } from "@/analog";
import { cardValue } from "@/card-values";
import { pwlDiode, seriesPwl, type PwlDiode } from "@/diode";

export type Band = 1 | 2 | 3 | 4;
export const BANDS: readonly Band[] = [1, 2, 3, 4];

export interface DetectorBand {
  band: Band;
  inputWeight: number;
  outputWeight: number;
  amplifierGain: number;
  attackSeconds: number;
  releaseSeconds: number;
  evidence: string;
}

/**
 * Reference currents of the PWL diode tangents (Estimated). The rectifier and
 * pre-integrator diodes work into the pre-integrator's tens of kilohms (Rn36 + Rn37 is
 * 40K in bands 1-2, 20K in bands 3-4) with swings of volts: 0.1 mA. The integrator diodes
 * charge and discharge Cn06 (microfarads) by volts within milliseconds: 1 mA.
 */
export const DIODE_REFERENCE_CURRENTS = { rectifier: 1e-4, preIntegrator: 1e-4, integrator: 1e-3 } as const;

export type DiodeReferenceCurrents = { rectifier: number; preIntegrator: number; integrator: number };

export function isBand(n: number): n is Band {
  return n === 1 || n === 2 || n === 3 || n === 4;
}

function toBand(n: number): Band {
  if (!isBand(n)) throw new Error(`No CAT22 compressor band ${n}: bands are 1-4`);
  return n;
}

const v = (band: Band, prefix: "R" | "C", num: string): number => cardValue(`${prefix}${band}${num}`);
const par = (a: number, b: number): number => (a * b) / (a + b);

/**
 * The resistive mix at the Cn07 node. Qn07's base is held near AC ground by its shunt
 * feedback, so the node sums currents: i = vOut/Rn25 + vIn/Rn26, the same as a Thevenin
 * source (Rn25·vIn + Rn26·vOut)/(Rn25 + Rn26) behind Rn25 || Rn26.
 */
export function detectorWeights(band: number): { input: number; output: number; sourceOhm: number } {
  const b = toBand(band);
  const r25 = v(b, "R", "25");
  const r26 = v(b, "R", "26");
  return { input: r25 / (r25 + r26), output: r26 / (r25 + r26), sourceOhm: par(r25, r26) };
}

/**
 * The phase splitter's two drives into the rectifier, ideal transistor (re = 0, alpha = 1):
 * the emitter follows the base (gain 1); the collector gives -(Rn32 || Rn33)/(Rn31 || Rn34),
 * Rn33 and Rn34 being the anode bias resistors each output sees through Cn08 or Cn09.
 * Magnitudes are returned.
 */
export function splitterGains(band: number): { emitter: number; collector: number } {
  const b = toBand(band);
  const collector = par(v(b, "R", "32"), v(b, "R", "33")) / par(v(b, "R", "31"), v(b, "R", "34"));
  return { emitter: 1, collector };
}

/**
 * Gain from the Thevenin mix to each rectifier drive, ideal feedback: Rn28/(Rn25 || Rn26)
 * through Qn07, times the splitter's emitter gain. detector-amplifier.ts gives the
 * correction for Qn07's finite open-loop gain (Estimated).
 */
export function amplifierGain(band: number): number {
  const b = toBand(band);
  return (v(b, "R", "28") / detectorWeights(b).sourceOhm) * splitterGains(b).emitter;
}

export interface DetectorTimeConstants {
  band: Band;
  diodes: {
    rectifier: PwlDiode;
    preIntegrator: { thresholdV: number; onResistanceOhm: number };
    integratorAttack: { thresholdV: number; onResistanceOhm: number };
    integratorRelease: PwlDiode;
  };
  /** Pre-integrator zero, Rn37·Cn10. */
  preZeroSeconds: number;
  /** Pre-integrator pole while the rectifier conducts and Dn04-Dn05 are off. */
  preChargeSeconds: number;
  /** The same pole with Dn04-Dn05 conducting across Rn36. */
  preFastChargeSeconds: number;
  /** Rectifier off: Cn10 decays through Rn37, Rn36 and Rn35 toward the 3.2 V rail. */
  preReleaseSeconds: number;
  /** Rn40·Cn06. */
  integratorSlowSeconds: number;
  /** (Rn40 || (r(Dn06) + r(Dn07)))·Cn06. */
  integratorFastAttackSeconds: number;
  /** Qn09 cut off, Dn08 conducting: (Rn38 || Rn39 + Rn40 || r(Dn08))·Cn06. */
  integratorFastReleaseSeconds: number;
  /** Elmore delay of the chain with every bypass diode off. */
  smallSignalAttackSeconds: number;
  /** Elmore delay with Dn04-Dn05 and Dn06-Dn07 conducting. */
  attackSeconds: number;
  /** Elmore delay with the rectifier off and Qn09 following. */
  releaseSeconds: number;
}

export function detectorTimeConstants(
  band: number,
  refs: DiodeReferenceCurrents = DIODE_REFERENCE_CURRENTS,
): DetectorTimeConstants {
  const b = toBand(band);
  const rectifier = pwlDiode("1N914", refs.rectifier);
  const pre1 = pwlDiode("1N914", refs.preIntegrator);
  const preIntegrator = seriesPwl(pre1, pre1);
  const integratorAttack = seriesPwl(pwlDiode("1N914", refs.integrator), pwlDiode("SFD108", refs.integrator));
  const integratorRelease = pwlDiode("1N914", refs.integrator);

  const r35 = v(b, "R", "35");
  const r36 = v(b, "R", "36");
  const r37 = v(b, "R", "37");
  const c10 = v(b, "C", "10");
  const r40 = v(b, "R", "40");
  const c06 = v(b, "C", "06");
  const rSrc = rectifier.onResistanceOhm;
  const r36Fast = par(r36, preIntegrator.onResistanceOhm);

  const preZeroSeconds = r37 * c10;
  const preChargeSeconds = (rSrc + r36 + r37) * c10;
  const preFastChargeSeconds = (rSrc + r36Fast + r37) * c10;
  const preReleaseSeconds = (r35 + r36 + r37) * c10;
  const integratorSlowSeconds = r40 * c06;
  const integratorFastAttackSeconds = par(r40, integratorAttack.onResistanceOhm) * c06;
  const follower = par(v(b, "R", "38"), v(b, "R", "39"));
  const integratorFastReleaseSeconds = (follower + par(r40, integratorRelease.onResistanceOhm)) * c06;

  return {
    band: b,
    diodes: { rectifier, preIntegrator, integratorAttack, integratorRelease },
    preZeroSeconds,
    preChargeSeconds,
    preFastChargeSeconds,
    preReleaseSeconds,
    integratorSlowSeconds,
    integratorFastAttackSeconds,
    integratorFastReleaseSeconds,
    smallSignalAttackSeconds: preChargeSeconds - preZeroSeconds + integratorSlowSeconds,
    attackSeconds: preFastChargeSeconds - preZeroSeconds + integratorFastAttackSeconds,
    releaseSeconds: preReleaseSeconds + integratorSlowSeconds,
  };
}

export type DetectorState = "slow" | "fast-attack";

/**
 * The linearised chain from the rectifier output to the control line while the rectifier
 * conducts, normalised to unity DC gain: the pre-integrator lag-lead times the integrator
 * pole. "slow": every bypass diode off; "fast-attack": Dn04-Dn05 and Dn06-Dn07 on.
 */
export function detectorChain(band: number, state: DetectorState, refs?: DiodeReferenceCurrents): TransferFunction {
  const t = detectorTimeConstants(band, refs);
  const prePole = state === "slow" ? t.preChargeSeconds : t.preFastChargeSeconds;
  const intPole = state === "slow" ? t.integratorSlowSeconds : t.integratorFastAttackSeconds;
  return { num: [1, t.preZeroSeconds], den: polyMul([1, prePole], [1, intPole]) };
}

function evidenceText(b: Band): string {
  const d = (p: string, n: string): string => `${p}${b}${n}`;
  const ma = (a: number): string => `${a * 1e3} mA`;
  const refs = DIODE_REFERENCE_CURRENTS;
  if (refs.rectifier !== refs.preIntegrator) throw new Error("evidenceText assumes one rectifier/pre-integrator current");
  return [
    `weights and gain Derived (${d("R", "25")}, ${d("R", "26")}, ${d("R", "28")}; splitter ${d("R", "31")}-${d("R", "34")})`,
    `attack Derived from ${d("R", "36")}, ${d("R", "37")}, ${d("C", "10")}, ${d("R", "40")}, ${d("C", "06")} ` +
      `plus Estimated PWL diodes (${d("D", "02")}, ${d("D", "04")}, ${d("D", "05")} at ${ma(refs.rectifier)}; ` +
      `${d("D", "06")}, ${d("D", "07")} at ${ma(refs.integrator)})`,
    `release Derived (${d("R", "35")}, ${d("R", "36")}, ${d("R", "37")}, ${d("C", "10")}, ${d("R", "40")}, ${d("C", "06")})`,
  ].join("; ");
}

export function detectorBand(band: number): DetectorBand {
  const b = toBand(band);
  const w = detectorWeights(b);
  const t = detectorTimeConstants(b);
  return {
    band: b,
    inputWeight: w.input,
    outputWeight: w.output,
    amplifierGain: amplifierGain(b),
    attackSeconds: t.attackSeconds,
    releaseSeconds: t.releaseSeconds,
    evidence: evidenceText(b),
  };
}

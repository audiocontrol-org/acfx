// The gain law of each band's FET gain stage, fitted to the vendored gain-stage sweep and to
// nothing else (write-up design §5b; ruling R11). gain-law.md gives the derivation.
//
// Static part (the brief's default form, gain-element.ts): two shunt FETs as
// voltage-controlled resistors, Rds = r0 / (1 − Vgs/Vp), clamped at pinch-off, in the
// Rn06/Rn07/Rn08 divider; Vgs from the control voltage through the gate scaling (Qn01 at the
// line, Qn02 through Rn10 / (Rn10 + Rn11 ∥ Rn12)) less the FETs' source DC. r0 and Vp are
// fitted; both FETs share them (one SPF321_SHUNT model).
//
// The adopted form departs from the default in three places, each shown by the sweep:
//   - an effective series resistance in each channel, Rds = Rs + r0 / (1 − Vgs/Vp), fitted
//     with r0 and Vp. Without it the default shape misses the sweep by up to 1.3 dB at
//     -60 dBV (gain-law.md); its physical origin is not identified (Estimated);
//   - G0, the stage's small-signal gain at the baseline, is the sweep's own
//     baselineSmallSignalGainDb at 1 kHz (Simulated), shaped over frequency by the card's
//     make-up amplifier M(s). The default takes it from card values (Rn15-Rn18 and the Rn19
//     divider), which sits about 0.8 dB above the sweep (gain-law.md);
//   - the in-band limiter (limiter-table.ts) acts on the law's output, so the fit runs
//     through the clipper: the sweep's compression below the limiter flag is the clipper's.
//
// Levels are dBV RMS at the band's stimulus node (the sweep's inputDbv).
import { attenuatorGain, attenuatorParts, cardMakeupGainDb, channelResistance, makeupShapeDb } from "@/gain-element";
import { contextOf, type GainStageContext, type GainStageSweep, type SweepPoint } from "@/gain-stage-data";
import { limiterTable, sineCompressionDb } from "@/limiter-table";
import { levenbergMarquardt } from "@/lm-fit";
import type { Band } from "@/detector";

export type { GainStageContext } from "@/gain-stage-data";

export interface GainLaw {
  band: Band;
  r0Ohm: number;
  pinchOffV: number;
  /** The effective series resistance Rs in each channel (0 in the default form). */
  seriesOhm: number;
  residualDb: { max: number; rms: number };
  context: GainStageContext;
  /** Vgs = gateScale·Vc − sourceVolts, per FET. */
  gateScale: { qn01: number; qn02: number };
  sourceVolts: { qn01: number; qn02: number };
}

export interface LevelResidual {
  inputDbv: number;
  count: number;
  maxAbsDb: number;
  rmsDb: number;
  meanDb: number;
}

export interface GainLawFit extends GainLaw {
  fitPoints: number;
  /** Points left out: the swing flag, the absolute flag alone, and unsettled points. */
  excluded: { limiterActive: number; absoluteOnly: number; unsettled: number };
  residualByLevel: LevelResidual[];
}

/** A law from given parameters, with the band's gate scaling and its baseline sources. */
export function gainLawFromParameters(
  context: GainStageContext,
  r0Ohm: number,
  pinchOffV: number,
  seriesOhm: number = 0,
): GainLaw {
  const parts = attenuatorParts(context.band);
  const gateScale = { qn01: 1, qn02: parts.gateScaleQn02 };
  return {
    band: context.band,
    r0Ohm,
    pinchOffV,
    seriesOhm,
    residualDb: { max: NaN, rms: NaN },
    context,
    gateScale,
    sourceVolts: {
      qn01: gateScale.qn01 * context.baselineControlV - context.baselineVgs.qn01,
      qn02: gateScale.qn02 * context.baselineControlV - context.baselineVgs.qn02,
    },
  };
}

export function gateSourceVolts(law: GainLaw, controlV: number): { qn01: number; qn02: number } {
  return {
    qn01: law.gateScale.qn01 * controlV - law.sourceVolts.qn01,
    qn02: law.gateScale.qn02 * controlV - law.sourceVolts.qn02,
  };
}

function rawAttenuator(law: GainLaw, controlV: number): number {
  const v = gateSourceVolts(law, controlV);
  return attenuatorGain(
    attenuatorParts(law.band),
    channelResistance(law.r0Ohm, law.pinchOffV, v.qn01, law.seriesOhm),
    channelResistance(law.r0Ohm, law.pinchOffV, v.qn02, law.seriesOhm),
  );
}

/** The attenuator's gain at controlV against its gain at the baseline control voltage (<= 1 above it). */
export function attenuatorFactor(law: GainLaw, controlV: number): number {
  return rawAttenuator(law, controlV) / rawAttenuator(law, law.context.baselineControlV);
}

/** Small-signal stage gain in dB at controlV and frequencyHz (G0 from the sweep, shaped by M). */
export function smallSignalGainDb(law: GainLaw, controlV: number, frequencyHz: number): number {
  return law.context.baselineGainDb1k + makeupShapeDb(law.band, frequencyHz) + 20 * Math.log10(attenuatorFactor(law, controlV));
}

/** The sweep-referred stage gain at a level: the small-signal gain less the limiter's compression of a sine. */
function gainWithLimiter(band: Band, smallDb: number, inputDbv: number): number {
  const table = limiterTable(band);
  const peakVth = (Math.SQRT2 * 10 ** (inputDbv / 20) * 10 ** (smallDb / 20)) / table.smallSignalGain;
  return smallDb - sineCompressionDb(table, peakVth);
}

/**
 * The gain stage's gain in dB from the stimulus node to the compressor output, as the sweep
 * measures it: a sine of inputDbv at the stimulus node, the control line held at controlV.
 */
export function gainDb(law: GainLaw, controlV: number, inputDbv: number, frequencyHz: number): number {
  return gainWithLimiter(law.band, smallSignalGainDb(law, controlV, frequencyHz), inputDbv);
}

/** The model of one sweep point, with the series' own baseline gain as G0. */
function pointModelDb(law: GainLaw, p: SweepPoint): number {
  return gainWithLimiter(law.band, p.baselineGainDb + 20 * Math.log10(attenuatorFactor(law, p.controlVolts)), p.inputDbv);
}

function stats(r: readonly number[]): { max: number; rms: number } {
  let max = 0;
  let sq = 0;
  for (const x of r) {
    max = Math.max(max, Math.abs(x));
    sq += x * x;
  }
  return { max, rms: Math.sqrt(sq / Math.max(1, r.length)) };
}

export function partitionPoints(sweep: GainStageSweep, band: Band): {
  fit: SweepPoint[];
  excluded: GainLawFit["excluded"];
} {
  const all = sweep.points.filter((p) => p.band === band);
  if (all.length === 0) throw new Error(`the gain-stage sweep has no points for band ${band}`);
  const excluded = { limiterActive: 0, absoluteOnly: 0, unsettled: 0 };
  const fit: SweepPoint[] = [];
  for (const p of all) {
    if (p.limiterActive) excluded.limiterActive++;
    else if (p.limiterAbsoluteActive) excluded.absoluteOnly++;
    else if (!p.settled) excluded.unsettled++;
    else fit.push(p);
  }
  return { fit, excluded };
}

function byLevel(points: readonly SweepPoint[], residuals: readonly number[]): LevelResidual[] {
  const levels = [...new Set(points.map((p) => p.inputDbv))].sort((a, b) => a - b);
  return levels.map((inputDbv) => {
    const r = residuals.filter((_, i) => points[i]?.inputDbv === inputDbv);
    const s = stats(r);
    return { inputDbv, count: r.length, maxAbsDb: s.max, rmsDb: s.rms, meanDb: r.reduce((a, b) => a + b, 0) / r.length };
  });
}

/** Starting points for the fit: r0 from 300 ohm to 10 kohm, Vp from −2 to −4.5 V, Rs 0 to 900 ohm. */
const STARTS: readonly (readonly [number, number, number])[] = [
  [1000, -3, 0], [1000, -3, 500], [300, -3, 100], [3000, -3, 300], [10000, -3, 0], [1000, -2.5, 300],
  [1000, -3.4, 300], [2000, -4.5, 0], [500, -2, 900],
];

/** Parameters are [ln r0, Vp] (default form) or [ln r0, Vp, sqrt(Rs)] (adopted form). */
function bestFit(residual: (p: readonly number[]) => number[], withSeries: boolean): number[] {
  let best: { p: number[]; s: number } | undefined;
  for (const [r0, vp, rs] of STARTS) {
    if (!withSeries && rs !== 0) continue;
    const start = withSeries ? [Math.log(r0), vp, Math.sqrt(rs)] : [Math.log(r0), vp];
    const res = levenbergMarquardt(residual, start);
    if (best === undefined || res.sumSquares < best.s) best = { p: res.parameters, s: res.sumSquares };
  }
  if (best === undefined) throw new Error("gain-law fit found no solution");
  return best.p;
}

function fitThroughClipper(sweep: GainStageSweep, band: Band, withSeries: boolean): GainLawFit {
  const context = contextOf(sweep, band);
  const { fit, excluded } = partitionPoints(sweep, band);
  const lawOf = (q: readonly number[]): GainLaw =>
    gainLawFromParameters(context, Math.exp(q[0] ?? NaN), q[1] ?? NaN, withSeries ? (q[2] ?? NaN) ** 2 : 0);
  const residual = (q: readonly number[]): number[] => {
    const law = lawOf(q);
    return fit.map((p) => pointModelDb(law, p) - p.gainDb);
  };
  const p = bestFit(residual, withSeries);
  const law = lawOf(p);
  const r = residual(p);
  return { ...law, residualDb: stats(r), fitPoints: fit.length, excluded, residualByLevel: byLevel(fit, r) };
}

/** Fits r0, Vp and Rs (adopted form) to the band's unflagged, settled sweep points, least squares in dB. */
export function fitGainLaw(sweep: GainStageSweep, band: Band): GainLawFit {
  return fitThroughClipper(sweep, band, true);
}

/**
 * The intermediate form behind Rs (gain-law.md): the adopted composition (sweep G0, card M
 * shape, through the clipper) with Rs fixed at 0, fitting r0 and Vp only. Its residual is the
 * evidence that the series term is needed.
 */
export function fitIntermediateForm(sweep: GainStageSweep, band: Band): GainLawFit {
  return fitThroughClipper(sweep, band, false);
}

/** The adopted law's residual (model − sweep, dB) at every unflagged, settled point of the band. */
export function sweepResiduals(law: GainLaw, sweep: GainStageSweep): { point: SweepPoint; residualDb: number }[] {
  return partitionPoints(sweep, law.band).fit.map((point) => ({ point, residualDb: pointModelDb(law, point) - point.gainDb }));
}

export interface DefaultFormFit {
  band: Band;
  r0Ohm: number;
  pinchOffV: number;
  makeupGainDb: number;
  residualDb: { max: number; rms: number };
  residualByLevel: LevelResidual[];
}

/**
 * The brief's default form, fitted on gainDb as written: card make-up gain (with M's shape)
 * plus the FET divider, no limiter and no level term. Reported beside the adopted form.
 */
export function fitDefaultForm(sweep: GainStageSweep, band: Band): DefaultFormFit {
  const context = contextOf(sweep, band);
  const { fit } = partitionPoints(sweep, band);
  const makeupGainDb = cardMakeupGainDb(band);
  const lawOf = (q: readonly number[]): GainLaw => gainLawFromParameters(context, Math.exp(q[0] ?? NaN), q[1] ?? NaN);
  const residual = (q: readonly number[]): number[] => {
    const law = lawOf(q);
    return fit.map(
      (p) => makeupGainDb + makeupShapeDb(band, p.frequencyHz) + 20 * Math.log10(rawAttenuator(law, p.controlVolts)) - p.gainDb,
    );
  };
  const p = bestFit(residual, false);
  const r = residual(p);
  return {
    band,
    r0Ohm: Math.exp(p[0] ?? NaN),
    pinchOffV: p[1] ?? NaN,
    makeupGainDb,
    residualDb: stats(r),
    residualByLevel: byLevel(fit, r),
  };
}

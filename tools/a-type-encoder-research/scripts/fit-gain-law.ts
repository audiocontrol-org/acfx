// Usage: bun scripts/fit-gain-law.ts
// Fits each band's gain law to the vendored gain-stage sweep (and to nothing else), writes
// docs/a-type-encoder/research/data/gain-law-fit.json and prints the report gain-law.md quotes
// (also written to data/gain-law-report.txt). Every check against the sweep is a fit residual.
import { writeFileSync } from "node:fs";
import { resolve } from "node:path";
import { cardValue } from "@/card-values";
import { BANDS, detectorChain, detectorWeights, type Band } from "@/detector";
import { loopResolutionBound } from "@/detector-loop";
import { cardMakeupGainDb, makeupShapeDb } from "@/gain-element";
import {
  attenuatorFactor, fitDefaultForm, fitGainLaw, fitIntermediateForm, gateSourceVolts, smallSignalGainDb, sweepResiduals, type GainLawFit,
} from "@/gain-law";
import { GAIN_LAW_FIT_PATH } from "@/gain-law-file";
import { loadGainStageSweep, type GainStageSweep } from "@/gain-stage-data";
import { limiterTable } from "@/limiter-table";

const lines: string[] = [];
const out = (s: string = ""): void => {
  lines.push(s);
  console.log(s);
};
const f = (x: number, d: number = 4): string => x.toFixed(d);

const sweep: GainStageSweep = loadGainStageSweep();

function rangeCheck(law: GainLawFit): { maxVgsDev: number; maxAttDb: number; rmsAttDb: number } {
  const rows = (sweep.range ?? []).filter((r) => r.band === law.band);
  if (rows.length === 0) throw new Error(`no range series for band ${law.band}`);
  let maxVgsDev = 0;
  let maxAttDb = 0;
  let sq = 0;
  for (const r of rows) {
    const v = gateSourceVolts(law, r.controlVolts);
    maxVgsDev = Math.max(maxVgsDev, Math.abs(v.qn01 - r.vgsQn01), Math.abs(v.qn02 - r.vgsQn02));
    const e = -20 * Math.log10(attenuatorFactor(law, r.controlVolts)) - r.attenuationDb;
    maxAttDb = Math.max(maxAttDb, Math.abs(e));
    sq += e * e;
  }
  return { maxVgsDev, maxAttDb, rmsAttDb: Math.sqrt(sq / rows.length) };
}

function byFrequency(law: GainLawFit): { frequencyHz: number; count: number; maxAbsDb: number; rmsDb: number }[] {
  const res = sweepResiduals(law, sweep);
  const fs = [...new Set(res.map((r) => r.point.frequencyHz))].sort((a, b) => a - b);
  return fs.map((frequencyHz) => {
    const r = res.filter((x) => x.point.frequencyHz === frequencyHz).map((x) => x.residualDb);
    return {
      frequencyHz,
      count: r.length,
      maxAbsDb: Math.max(...r.map(Math.abs)),
      rmsDb: Math.sqrt(r.reduce((a, b) => a + b * b, 0) / r.length),
    };
  });
}

function shapeCheck(band: Band): { frequencyHz: number; sweepDb: number; modelDb: number }[] {
  const bases = new Map<number, number>();
  for (const p of sweep.points) if (p.band === band) bases.set(p.frequencyHz, p.baselineGainDb);
  const at1k = bases.get(1000);
  if (at1k === undefined) throw new Error(`band ${band} has no 1 kHz sweep series`);
  return [...bases.entries()]
    .filter(([hz]) => hz !== 1000)
    .map(([frequencyHz, db]) => ({ frequencyHz, sweepDb: db - at1k, modelDb: makeupShapeDb(band, frequencyHz) }));
}

/**
 * The static loop transmission T0 = k·beta along the law (detector.md, "Loop resolution"):
 * k = −d ln G / d ln D with the detector level D taken as the control line's rise above the
 * baseline (the chain's DC gain is 1), and beta = w_out·G / (w_in + w_out·G).
 */
function loopGains(law: GainLawFit): { controlV: number; t0: number }[] {
  const w = detectorWeights(law.band);
  const outRows: { controlV: number; t0: number }[] = [];
  const top = Math.max(...sweep.points.filter((p) => p.band === law.band).map((p) => p.controlVolts));
  for (let vc = law.context.baselineControlV + 0.01; vc <= top; vc += 0.01) {
    const dv = 1e-5;
    const dlnG = (Math.log(attenuatorFactor(law, vc + dv)) - Math.log(attenuatorFactor(law, vc - dv))) / (2 * dv);
    const k = -dlnG * (vc - law.context.baselineControlV);
    const g = 10 ** (smallSignalGainDb(law, vc, 1000) / 20);
    const beta = (w.output * g) / (w.input + w.output * g);
    outRows.push({ controlV: vc, t0: k * beta });
  }
  return outRows;
}

const bandsJson: Record<string, unknown>[] = [];
out("Gain law fitted to the vendored gain-stage sweep (fitting data; every figure below is a fit residual)");
out("Sweep: tests/fixtures/a-type-encoder/gain-stage/ (audio-circuits 2848952e; fixtures approved at 98d5423a)");
out("Form: Rds = Rs + r0/(1 - Vgs/Vp) (infinite at or below pinch-off) in the Rn06/Rn07/Rn08 divider;");
out("      gain = G0(1 kHz, sweep baselineSmallSignalGainDb) + M shape (card) + 20 log10 H(Vc)/H(Vc0), then the limiter clipper.");
out("Fit: least squares in dB on gainDb, every unflagged, settled point (both limiter flags excluded).");
out("SPF321_SHUNT (Estimated) implies r0 = 1/(2 BETA |VTO|) = " + f(1 / (2 * cardValue("SPF321_SHUNT.BETA") * Math.abs(cardValue("SPF321_SHUNT.VTO"))), 1) +
  " ohm, Vp = VTO = " + f(cardValue("SPF321_SHUNT.VTO"), 3) + " V");
out();
for (const band of BANDS) {
  const law = fitGainLaw(sweep, band);
  const def = fitDefaultForm(sweep, band);
  const mid = fitIntermediateForm(sweep, band);
  const range = rangeCheck(law);
  const freq = byFrequency(law);
  const shape = shapeCheck(band);
  const t0 = loopGains(law);
  const t0Max = t0.reduce((a, b) => (b.t0 > a.t0 ? b : a));
  const card = cardMakeupGainDb(band);
  out(`Band ${band}`);
  out(`  adopted: r0 ${f(law.r0Ohm, 1)} ohm, Vp ${f(law.pinchOffV)} V, Rs ${f(law.seriesOhm, 1)} ohm`);
  out(`  residual (model - sweep gainDb): max ${f(law.residualDb.max)} dB, rms ${f(law.residualDb.rms)} dB over ${law.fitPoints} points`);
  out(`  excluded: limiterActive ${law.excluded.limiterActive}, limiterAbsoluteActive only ${law.excluded.absoluteOnly}, unsettled ${law.excluded.unsettled}`);
  out("  residual against level (dBV at the stimulus node): level count max|r| rms mean");
  for (const l of law.residualByLevel) out(`    ${l.inputDbv} ${l.count} ${f(l.maxAbsDb)} ${f(l.rmsDb)} ${f(l.meanDb)}`);
  out("  residual against frequency: Hz count max|r| rms");
  for (const r of freq) out(`    ${r.frequencyHz} ${r.count} ${f(r.maxAbsDb)} ${f(r.rmsDb)}`);
  out(`  default form (card make-up gain ${f(card, 3)} dB, no Rs, no limiter): r0 ${f(def.r0Ohm, 1)} ohm, Vp ${f(def.pinchOffV)} V, ` +
    `max ${f(def.residualDb.max)} dB, rms ${f(def.residualDb.rms)} dB`);
  out(`  intermediate form (sweep G0, through the clipper, no Rs): r0 ${f(mid.r0Ohm, 1)} ohm, Vp ${f(mid.pinchOffV)} V, ` +
    `max ${f(mid.residualDb.max)} dB, rms ${f(mid.residualDb.rms)} dB`);
  out("    its residual against level: level count max|r| rms mean");
  for (const l of mid.residualByLevel) out(`      ${l.inputDbv} ${l.count} ${f(l.maxAbsDb)} ${f(l.rmsDb)} ${f(l.meanDb)}`);
  out(`  G0 at 1 kHz: sweep ${f(law.context.baselineGainDb1k)} dB, card ${f(card)} dB, card - sweep ${f(card - law.context.baselineGainDb1k)} dB`);
  for (const s of shape) out(`  M shape at ${s.frequencyHz} Hz against 1 kHz: card ${f(s.modelDb)} dB, sweep ${f(s.sweepDb)} dB, difference ${f(s.modelDb - s.sweepDb)} dB`);
  out(`  range file (1 kHz small signal): Vgs mapping max deviation ${range.maxVgsDev.toExponential(2)} V; attenuation residual max ${f(range.maxAttDb)} dB, rms ${f(range.rmsAttDb)} dB`);
  out(`  limiter small-signal gain ${limiterTable(band).smallSignalGain.toFixed(6)} (folded into G0)`);
  out(`  loop transmission T0 along the law: max ${f(t0Max.t0, 2)} at ${f(t0Max.controlV, 2)} V`);
  const bounds = (["fast-attack", "slow"] as const).flatMap((state) => [44100, 48000].map((fs) => {
    const b = loopResolutionBound("instantaneous", { loopGain: t0Max.t0, chain: detectorChain(band, state), sampleRateHz: fs });
    out(`    instantaneous solve at T0 ${f(t0Max.t0, 2)}, ${state}, ${fs} Hz: total ${b.errorDb === null ? `e ${f(b.relativeError)}` : `${f(b.errorDb)} dB`}, ` +
      `resolution ${b.resolutionErrorDb.toExponential(2)} dB, worst at ${f(b.worstFrequencyHz, 0)} Hz`);
    return { state, sampleRateHz: fs, relativeError: b.relativeError, errorDb: b.errorDb, resolutionErrorDb: b.resolutionErrorDb };
  }));
  out();
  bandsJson.push({
    band,
    r0Ohm: law.r0Ohm,
    pinchOffV: law.pinchOffV,
    seriesOhm: law.seriesOhm,
    residualDb: law.residualDb,
    context: law.context,
    gateScale: law.gateScale,
    sourceVolts: law.sourceVolts,
    fitPoints: law.fitPoints,
    excluded: law.excluded,
    residualByLevel: law.residualByLevel,
    residualByFrequency: freq,
    defaultForm: def,
    intermediateForm: { r0Ohm: mid.r0Ohm, pinchOffV: mid.pinchOffV, residualDb: mid.residualDb, residualByLevel: mid.residualByLevel },
    g0: { sweepDb1k: law.context.baselineGainDb1k, cardDb: card },
    makeupShapeCheck: shape,
    rangeCheck: range,
    loopGainMax: { t0: t0Max.t0, controlV: t0Max.controlV, bounds },
  });
}

const json = {
  description: "Gain laws of the CAT22 FET gain stages, fitted to the vendored gain-stage sweep only (fitting data). " +
    "Rds = seriesOhm + r0Ohm/(1 - Vgs/pinchOffV), Vgs = gateScale*Vc - sourceVolts; gain = G0 (context.baselineGainDb1k, " +
    "Simulated) + make-up shape (card values) + 20 log10 H(Vc)/H(baseline), then the in-band limiter. Levels are dBV at the stimulus node.",
  fittedOn: "gainDb of every point with limiterActive and limiterAbsoluteActive false and settled true",
  sweepSource: { repository: "oletizi/audio-circuits", sourceCommit: "2848952edb07809e540f6d26083f8ea7a6ec9987", approvedAt: "98d5423a1ce92606e3a393d813c2c4dc72734bf0" },
  evidenceClass: "Estimated (fitted to Simulated data that include Estimated devices)",
  bands: bandsJson,
};
writeFileSync(GAIN_LAW_FIT_PATH, `${JSON.stringify(json, null, 2)}\n`);
writeFileSync(resolve(GAIN_LAW_FIT_PATH, "../gain-law-report.txt"), `${lines.join("\n")}\n`);
console.log(`wrote ${GAIN_LAW_FIT_PATH}`);

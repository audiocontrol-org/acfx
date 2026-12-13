// Usage: bun scripts/detector-sensitivity.ts
// Runs the six fixed detector variants (src/detector-variants.ts) against C3 stock gain and C6 at
// 48 kHz, and probes the control voltage at stock, 1 kHz, -45, -40 and -30 dBV. Writes
// docs/a-type-encoder/research/data/detector-sensitivity-report.txt.
// Sensitivities only: not scored, not adopted, and not used to tune.
// Runs are cached in .plausibility-cache/ (resumable); the block model's runs reuse the caches of
// scripts/plausibility.ts ("settled" and "c6"), so run that first.
import { writeFileSync } from "node:fs";
import { resolve } from "node:path";
import { inputLowPass } from "@/band-filters";
import { DIODE_REFERENCE_CURRENTS } from "@/detector";
import { rectifierRest } from "@/detector-amplifier";
import { exponentialRectifier } from "@/detector-exp";
import { controlVoltsAt, DETECTOR_VARIANTS, meanAt, stockGain, stockOnly, type DetectorVariant } from "@/detector-variants";
import { GAIN_LAW_FIT_PATH } from "@/gain-law-file";
import { checkC6, type C6Result } from "@/plausibility-c6";
import { summarise, type CurveCheck } from "@/plausibility-check";
import { checkC3, settledRunner } from "@/plausibility-settled";
import { c3ByLevelLines, f3 } from "@/plausibility-text";
import { bandLimitHz } from "@/realisation";
import { modelFingerprint } from "@/run-cache";
import { BANDS } from "@/summation";

const FS = 48000;
const LEVELS = [-45, -40, -35, -30];
const PROBE_LEVELS = [-45, -40, -30];
const lines: string[] = [];
const out = (s: string = ""): void => {
  lines.push(s);
};
const log = (s: string): void => console.error(`[${new Date().toISOString()}] ${s}`);

const t0 = Date.now();
const limit = bandLimitHz(inputLowPass(), FS, 0.1, 1);
out("Detector sensitivity: the block model's Estimated detector elements, one replacement at a time and combined");
out("Sensitivities: not scored, not adopted, and not used to tune. No variant's parameters were chosen or adjusted");
out("to fit C1-C6. Each variant reruns C3 (stock gain) and C6 at 48 kHz, and probes the control voltage.");
out("Studio-trick C3 cells reuse the block model's runs, since only stock is reported; direct-path runs have no compressor.");
out(`Model fingerprint ${modelFingerprint()}; time domain at ${FS} Hz; input low-pass band limit ${limit.toFixed(0)} Hz.`);
out();
out("Variants:");
for (const v of DETECTOR_VARIANTS) out(`  ${v.id}: ${v.label}`);
out();
out("SFD108 restriction (audio-circuits docs/cat22/devices.md, \"SFD108\"): Dn07's SFD108 law in the exponential-all");
out("variants is a stand-in model. No claim about the detector's absolute threshold may rest on it.");
out();
out("Exponential-rectifier rest point (relative coordinates are taken from it; the mapping uses only the rise):");
for (const band of BANDS) {
  const r = exponentialRectifier(band);
  out(`  band ${band}: rest cathode ${r.restCathodeV.toFixed(4)} V (PWL ${rectifierRest(band, DIODE_REFERENCE_CURRENTS.rectifier).restCathodeV.toFixed(4)} V), ` +
    `rest current through Rn35 ${(r.restCurrentA * 1e6).toFixed(3)} uA (PWL tangent at ${(DIODE_REFERENCE_CURRENTS.rectifier * 1e3).toFixed(1)} mA)`);
}
out();

const baseline = DETECTOR_VARIANTS[0];
if (baseline === undefined || baseline.id !== "block-model") throw new Error("the first detector variant must be the block model");
const baseRunner = settledRunner(FS, baseline.options, baseline.settledCacheLabel);

function c3Stock(v: DetectorVariant): CurveCheck {
  const runner = v === baseline ? baseRunner : stockOnly(settledRunner(FS, v.options, v.settledCacheLabel), baseRunner);
  return stockGain(checkC3(runner, limit, (n) => { if (n % 100 === 0) log(`C3 ${v.id} ${n} cells`); })[0]);
}

const c3s = new Map<string, CurveCheck>();
const c6s = new Map<string, C6Result>();
for (const v of DETECTOR_VARIANTS) {
  log(`C3 ${v.id}`);
  c3s.set(v.id, c3Stock(v));
  log(`C6 ${v.id}`);
  c6s.set(v.id, checkC6("48000 Hz", () => FS, v.options, v.c6CacheLabel));
}

out(`C3 stock gain: variant, failed of judged, failed within the band limit of judged, mean error at ${LEVELS.join("/")} dBV, worst`);
for (const v of DETECTOR_VARIANTS) {
  const check = c3s.get(v.id);
  if (check === undefined) throw new Error(`no C3 result for ${v.id}`);
  const s = summarise(check);
  out(`  ${v.id}: failed ${s.failed} of ${s.judged}; within the band limit ${s.withinBandLimit.failed} of ${s.withinBandLimit.judged}; ` +
    `mean ${LEVELS.map((l) => f3(meanAt(check, l))).join(" / ")} dB; worst ${s.worst?.id ?? "-"} ${f3(s.worst?.error ?? null)} dB`);
}
out();
for (const v of DETECTOR_VARIANTS) {
  const check = c3s.get(v.id);
  if (check === undefined) throw new Error(`no C3 result for ${v.id}`);
  out(`C3 stock gain by level, ${v.id}:`);
  for (const l of c3ByLevelLines(check, "stock")) out(l);
}

const base6 = c6s.get(baseline.id);
if (base6 === undefined) throw new Error("no C6 result for the block model");
out("C6 at 48 kHz: variant, judged cells within ±10%");
for (const v of DETECTOR_VARIANTS) {
  const r = c6s.get(v.id);
  if (r === undefined) throw new Error(`no C6 result for ${v.id}`);
  const s = summarise(r.check);
  out(`  ${v.id}: ${s.passed} of ${s.judged}`);
}
out();
const others = DETECTOR_VARIANTS.filter((v) => v !== baseline);
out(`C6 at 48 kHz per judged cell: error (%) of block-model, then ${others.map((v) => v.id).join(", ")}`);
for (const cell of base6.check.cells.filter((c) => c.tolerance !== null)) {
  const errs = others.map((v) => {
    const e = c6s.get(v.id)?.check.cells.find((c) => c.id === cell.id);
    if (e === undefined) throw new Error(`C6 ${v.id} has no cell ${cell.id}`);
    return f3(e.error);
  });
  out(`  ${cell.id}: ${[f3(cell.error), ...errs].join(", ")}`);
}
out();

out("Control voltage at stock, 1 kHz, after 2 s: per band, mean over the last 100 ms (V) and its change from the 100 ms before (V)");
for (const v of DETECTOR_VARIANTS) {
  log(`control ${v.id}`);
  out(`  ${v.id}:`);
  for (const level of PROBE_LEVELS) {
    const bands = controlVoltsAt(v.options, 1000, level, FS);
    out(`    ${level} dBV: ${bands.map((b) => `band ${b.band} ${b.meanVolts.toFixed(6)} (${b.lastWindowChangeVolts.toExponential(2)})`).join("; ")}`);
  }
}
out();

out(`Run time ${((Date.now() - t0) / 1000).toFixed(0)} s.`);
const path = resolve(GAIN_LAW_FIT_PATH, "../detector-sensitivity-report.txt");
writeFileSync(path, `${lines.join("\n")}\n`);
log(`wrote ${path}`);
console.error("DETECTOR SENSITIVITY DONE");

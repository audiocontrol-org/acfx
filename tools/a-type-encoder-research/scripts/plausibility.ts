// Usage: bun scripts/plausibility.ts
// Runs the block model (src/block-sim.ts, on the gain law fitted to the gain-stage sweep)
// against the stimuli of C1-C6 and writes docs/a-type-encoder/research/data/plausibility-report.txt.
// These are agreement checks, not fit residuals: no block-model parameter was fitted to C1-C6.
// Runs are cached in .plausibility-cache/ (resumable; a changed model starts afresh).
import { writeFileSync } from "node:fs";
import { resolve } from "node:path";
import { band4, inputLowPass } from "@/band-filters";
import { createBlockModel } from "@/block-sim";
import { BANDS_ON, runKey } from "@/c3-measure";
import { GAIN_LAW_FIT_PATH } from "@/gain-law-file";
import { checkC1, checkC2, checkC5 } from "@/plausibility-ac";
import { checkC6, type C6Result } from "@/plausibility-c6";
import { summarise, type CellCheck, type CurveCheck } from "@/plausibility-check";
import { checkC3, checkC4, settledRunner } from "@/plausibility-settled";
import { bandLimitHz } from "@/realisation";
import { modelFingerprint } from "@/run-cache";
import { testSineVolts } from "@/settled-run";

const FS = 48000;
const lines: string[] = [];
const out = (s: string = ""): void => {
  lines.push(s);
};
const log = (s: string): void => console.error(`[${new Date().toISOString()}] ${s}`);
const f3 = (x: number | null): string => (x === null ? "none" : x.toFixed(3));

function cellLine(c: CellCheck, unit: string): string {
  const acfx = c.acfx === null ? "none" : c.acfx.toPrecision(6);
  return `    ${c.id}: acfx ${acfx}, fixture ${Number.isNaN(c.fixture) ? "-" : c.fixture.toPrecision(6)}, error ${f3(c.error)} ${unit}` +
    `${c.tolerance === null ? " (reported only)" : ` (tolerance ±${c.tolerance})`}${c.aboveBandLimit ? " [above the 48 kHz band limit]" : ""}` +
    `${c.note === "" ? "" : `; ${c.note}`}`;
}

function report(check: CurveCheck, listAll: boolean): { failed: number; judged: number } {
  const s = summarise(check);
  out(`${check.curve}: ${check.quantity}`);
  out(`  judged ${s.judged}, passed ${s.passed}, failed ${s.failed}, reported only ${s.reportedOnly}`);
  if (s.worst !== null) out(`  worst judged:${cellLine(s.worst, check.unit).slice(3)}`);
  const above = check.cells.filter((c) => c.aboveBandLimit && c.tolerance !== null).length;
  if (above > 0) {
    out(`  with the ${above} cells above the 48 kHz band limit reported, not judged (validation-method.md proposal): ` +
      `judged ${s.withinBandLimit.judged}, failed ${s.withinBandLimit.failed}` +
      `${s.withinBandLimit.worst === null ? "" : `, worst ${s.withinBandLimit.worst.id} ${f3(s.withinBandLimit.worst.error)} ${check.unit}`}`);
  }
  const failing = check.cells.filter((c) => c.tolerance !== null && (c.error === null || Math.abs(c.error) > c.tolerance));
  const shown = listAll ? check.cells : failing;
  if (shown.length > 0) out(listAll ? "  every cell:" : "  failing cells:");
  for (const c of shown) out(cellLine(c, check.unit));
  out();
  return { failed: s.failed, judged: s.judged };
}

/** Mean and worst error per level for a C3 variant's gain cells (where the disagreement lies). */
function c3ByLevel(check: CurveCheck, variant: string): void {
  const byLevel = new Map<number, number[]>();
  for (const c of check.cells) {
    const m = /^(\S+) (\S+) Hz (\S+) dBV$/.exec(c.id);
    if (m === null || m[1] !== variant || c.error === null) continue;
    const level = Number(m[3]);
    byLevel.set(level, [...(byLevel.get(level) ?? []), c.error]);
  }
  out(`  ${variant} gain error against level (all frequencies): level mean worst`);
  for (const [level, errs] of [...byLevel.entries()].sort((a, b) => a[0] - b[0])) {
    const worst = errs.reduce((a, b) => (Math.abs(b) > Math.abs(a) ? b : a), 0);
    out(`    ${level} ${f3(errs.reduce((a, b) => a + b, 0) / errs.length)} ${f3(worst)}`);
  }
  out();
}

function c6Section(r: C6Result): void {
  out(`C6 at ${r.rateLabel}: eligible ${r.comparison.eligible.away} away, ${r.comparison.eligible.back} back; ` +
    `${r.comparison.errors.length} compared, ${r.comparison.mismatches.length} mismatches, ${r.comparison.excluded.length} excluded`);
  report(r.check, true);
  out("  acfx afterDrive times of every run (seconds, status), with its settling:");
  for (const [k, run] of r.runs) {
    out(`    ${k}: t10 ${run.times.t10.seconds?.toExponential(4) ?? "null"} ${run.times.t10.status}, ` +
      `t90 ${run.times.t90.seconds?.toExponential(4) ?? "null"} ${run.times.t90.status}, preSettled ${run.preSettled}, settled ${run.settled}`);
  }
  out();
}

const t0 = Date.now();
const limit = bandLimitHz(inputLowPass(), FS, 0.1, 1);
out("Block-model plausibility against C1-C6 (agreement checks, not fit residuals)");
out("The block model's only fitted parameters are the gain law's, fitted to the gain-stage sweep");
out(`(${GAIN_LAW_FIT_PATH.split("/docs/")[1] ?? GAIN_LAW_FIT_PATH}); G_L is fitted to the Simulated full-node run (Task 6).`);
out("No parameter was fitted or tuned to C1-C6.");
out(`Model fingerprint ${modelFingerprint()}; time domain at ${FS} Hz; input low-pass band limit at ${FS} Hz: ${limit.toFixed(0)} Hz.`);
out(`Band 4 band limit at ${FS} Hz, for reference: ${bandLimitHz(band4(), FS, 0.1, 1).toFixed(0)} Hz.`);
out("C1, C2 and C5 use smallSignal (analog domain); C3, C4 and C6 use simulate.");
out();

const summary: string[] = [];
const keep = (name: string, r: { failed: number; judged: number }): void => {
  summary.push(`  ${name}: ${r.failed === 0 ? "PASS" : "FAIL"} (${r.judged - r.failed}/${r.judged} judged cells within tolerance)`);
};

log("C1, C2, C5");
for (const c of checkC1()) keep(`C1 ${c.quantity}`, report(c, false));
for (const c of checkC2()) keep(`C2 ${c.quantity}`, report(c, false));
for (const c of checkC5()) keep(`C5 ${c.quantity}`, report(c, false));

log("C3");
const runner = settledRunner(FS);
const c3 = checkC3(runner, limit, (n) => { if (n % 100 === 0) log(`C3 ${n} cells`); });
for (const c of c3) keep(`C3 ${c.quantity}`, report(c, false));
const c3Gain = c3[0];
if (c3Gain !== undefined) for (const v of ["stock", "studio-trick", "direct-path"]) c3ByLevel(c3Gain, v);

log("C4");
for (const c of checkC4(runner, limit, (n) => { if (n % 50 === 0) log(`C4 ${n} cells`); })) keep(`C4 ${c.quantity}`, report(c, false));

log("C6 at 48 kHz");
const c648 = checkC6("48000 Hz", () => FS);
c6Section(c648);
keep("C6 at 48 kHz", summarise(c648.check));
log("C6 at 64 samples per cycle");
const c664 = checkC6("64 samples per cycle", (hz) => 64 * hz);
c6Section(c664);
keep("C6 at 64 samples per cycle", summarise(c664.check));

log("sensitivity");
out("Sensitivity, not scored and not used to tune: C3 stock gain with the Estimated finite detector-amplifier");
out("gain (-0.97 dB, detector.md, 'Corrections not in the record') in place of the ideal gain.");
const sens = settledRunner(FS, { detectorGainScale: 10 ** (-0.97 / 20) }, "settled-detector-corrected");
// Studio-trick cells reuse the ideal-gain runs (only stock is reported); they are copied into the
// sensitivity runner's map so its boosts find them.
const sensC3 = checkC3({
  ...sens,
  run: (cfg, hz, lvl) => {
    if (cfg !== "studio-trick") return sens.run(cfg, hz, lvl);
    const r = runner.run(cfg, hz, lvl);
    sens.runs.set(runKey(cfg, hz, lvl), r);
    return r;
  },
}, limit);
const sensGain = sensC3[0];
if (sensGain !== undefined) {
  const s = summarise({ ...sensGain, cells: sensGain.cells.filter((c) => c.id.startsWith("stock")) });
  out(`  stock gain cells: judged ${s.judged}, failed ${s.failed}, worst ${s.worst?.id ?? "-"} ${f3(s.worst?.error ?? null)} dB`);
  c3ByLevel(sensGain, "stock");
}

log("loop solve");
out("Loop solve (instantaneous, bracketed secant to 1e-12 V): iterations per sample, stock at 1 kHz, 1 s");
for (const level of [-60, -40, -30, -20, 0, 9.5]) {
  const model = createBlockModel({ bandsOn: BANDS_ON.stock }, FS);
  model.process(testSineVolts(level, 1000, FS, 0, FS));
  const st = model.compressors.map((c) => `band ${c.band} max ${c.stats.maxIterations} mean ${(c.stats.totalIterations / c.stats.samples).toFixed(2)}`);
  out(`  ${level} dBV: ${st.join("; ")}`);
}
out();

out("Summary (approved tolerances; every judged cell, including those above the band limit)");
for (const s of summary) out(s);
out(`Run time ${((Date.now() - t0) / 1000).toFixed(0)} s.`);
const path = resolve(GAIN_LAW_FIT_PATH, "../plausibility-report.txt");
writeFileSync(path, `${lines.join("\n")}\n`);
log(`wrote ${path}`);
console.log("PLAUSIBILITY DONE");

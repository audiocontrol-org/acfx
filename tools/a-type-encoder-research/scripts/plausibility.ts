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
import { DIODE_REFERENCE_CURRENTS } from "@/detector";
import { rectifierRest } from "@/detector-amplifier";
import { exponentialRectifier } from "@/detector-exp";
import { GAIN_LAW_FIT_PATH } from "@/gain-law-file";
import { checkC1, checkC2, checkC5 } from "@/plausibility-ac";
import { checkC6, type C6Result } from "@/plausibility-c6";
import { summarise, type CellCheck, type CurveCheck } from "@/plausibility-check";
import { checkC3, checkC4, settledRunner, type SettledRunner } from "@/plausibility-settled";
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
out(`Model fingerprint ${modelFingerprint()}; time domain at ${FS} Hz; input low-pass band limit at ${FS} Hz: ${(limit / 1000).toFixed(2)} kHz (${limit.toFixed(0)} Hz).`);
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
out("Sensitivities: not scored, not adopted, and not used to tune. Each replaces one Estimated element of the");
out("detector and reruns C3 (stock gain) and, for the rectifier, C6 at 48 kHz. Studio-trick C3 cells reuse");
out("the block model's runs, since only stock is reported; direct-path runs have no compressor.");
out();
/** A runner for a sensitivity: stock and all-off run with the options, studio trick reuses the baseline. */
function stockOnly(sens: SettledRunner): SettledRunner {
  return {
    ...sens,
    run: (cfg, hz, lvl) => {
      if (cfg !== "studio-trick") return sens.run(cfg, hz, lvl);
      const r = runner.run(cfg, hz, lvl);
      sens.runs.set(runKey(cfg, hz, lvl), r);
      return r;
    },
  };
}
const stockGain = (check: CurveCheck | undefined): CurveCheck => {
  if (check === undefined) throw new Error("C3 produced no gain check");
  return { ...check, cells: check.cells.filter((c) => c.id.startsWith("stock ")) };
};
const meanAt = (check: CurveCheck, level: number): number => {
  const errs = check.cells.filter((c) => c.id.endsWith(` ${level} dBV`) && c.error !== null).map((c) => c.error ?? NaN);
  if (errs.length === 0) throw new Error(`no stock cells at ${level} dBV`);
  return errs.reduce((x, y) => x + y, 0) / errs.length;
};
const baseStock = stockGain(c3[0]);
const detectorScaled = stockGain(checkC3(stockOnly(settledRunner(FS, { detectorGainScale: 10 ** (-0.97 / 20) }, "settled-detector-corrected")), limit)[0]);
const expRect = stockGain(checkC3(stockOnly(settledRunner(FS, { diodeLaw: "exponential-rectifier" }, "settled-exponential-rectifier")), limit)[0]);
out("C3 stock gain (568 judged cells): configuration, failed cells, failed within the band limit, mean error at -45/-40/-35/-30 dBV, worst");
for (const [name, check] of [
  ["block model (PWL rectifier at 0.1 mA, ideal detector gain)", baseStock],
  ["detector amplifier gain -0.97 dB (Estimated finite gain)", detectorScaled],
  ["exponential rectifier diodes (1N914 junction law)", expRect],
] as const) {
  const s = summarise(check);
  out(`  ${name}: failed ${s.failed} of ${s.judged}; within the band limit ${s.withinBandLimit.failed} of ${s.withinBandLimit.judged}; ` +
    `mean ${[-45, -40, -35, -30].map((l) => f3(meanAt(check, l))).join(" / ")} dB; worst ${s.worst?.id ?? "-"} ${f3(s.worst?.error ?? null)} dB`);
}
out();
out("Exponential-rectifier rest point (relative coordinates are taken from it; the mapping uses only the rise):");
for (const band of [1, 2, 3, 4] as const) {
  const r = exponentialRectifier(band);
  out(`  band ${band}: rest cathode ${r.restCathodeV.toFixed(4)} V (PWL ${rectifierRest(band, DIODE_REFERENCE_CURRENTS.rectifier).restCathodeV.toFixed(4)} V), ` +
    `rest current through Rn35 ${(r.restCurrentA * 1e6).toFixed(3)} uA (PWL tangent at ${(DIODE_REFERENCE_CURRENTS.rectifier * 1e3).toFixed(1)} mA)`);
}
out();
c3ByLevel({ ...expRect, quantity: "exponential rectifier" }, "stock");
log("sensitivity C6");
const c6Exp = checkC6("48000 Hz", () => FS, { diodeLaw: "exponential-rectifier" }, "c6-exponential-rectifier");
const expSummary = summarise(c6Exp.check);
out(`C6 at 48 kHz with the exponential rectifier: ${expSummary.passed} of ${expSummary.judged} judged cells within ±10% ` +
  `(block model: ${summarise(c648.check).passed} of ${summarise(c648.check).judged}). Cell: block model error, exponential-rectifier error (%)`);
for (const cell of c648.check.cells.filter((c) => c.tolerance !== null)) {
  const e = c6Exp.check.cells.find((c) => c.id === cell.id);
  if (e === undefined) throw new Error(`C6 sensitivity has no cell ${cell.id}`);
  out(`  ${cell.id}: ${f3(cell.error)}, ${f3(e.error)}`);
}
out();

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

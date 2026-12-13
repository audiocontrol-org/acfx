// Usage: bun scripts/control-voltage-comparison.ts
// The block model's control voltage beside the CAT22 card's measured control voltage (the vendored
// diagnostic fixture), for each of the six detector variants (src/detector-variants.ts), at 48 kHz,
// 1 kHz, and -45, -40 and -30 dBV. Writes docs/a-type-encoder/research/data/control-voltage-comparison.txt.
// Diagnostic only: the thresholds are the operator's screening thresholds (plan decision 3); nothing is
// fitted, tuned or adopted from the outcome. Each controlVoltsAt call renders 2 s; the exponential
// variants are slower.
import { createHash } from "node:crypto";
import { readFileSync, writeFileSync } from "node:fs";
import { resolve } from "node:path";
import {
  circuitCells,
  compareVariant,
  DRIVEN_LEVELS,
  eligibleCounts,
  type ComparisonRow,
} from "@/control-voltage-comparison";
import { controlVoltsAt, DETECTOR_VARIANTS } from "@/detector-variants";
import { BANDS } from "@/detector";
import { GAIN_LAW_FIT_PATH, loadGainLaws } from "@/gain-law-file";
import { CONTROL_VOLTAGE_DIR, loadFixture } from "@/fixtures";
import { modelFingerprint } from "@/run-cache";

const FS = 48000;
const lines: string[] = [];
const out = (s: string = ""): void => {
  lines.push(s);
};
const log = (s: string): void => console.error(`[${new Date().toISOString()}] ${s}`);

const fx = (v: number, d: number): string => v.toFixed(d);
const mv = (volts: number): string => (volts * 1e3).toFixed(4);
const signed = (v: number, d: number): string => `${v >= 0 ? "+" : ""}${v.toFixed(d)}`;
const near = (b: boolean | null): string => (b === true ? " [near the boundary]" : "");
const yn = (b: boolean | null): string => (b === null ? "not scored" : b ? "agrees" : "does not agree");

const t0 = Date.now();
const fixturePath = resolve(CONTROL_VOLTAGE_DIR, "control-voltage.json");
const sha = createHash("sha256").update(readFileSync(fixturePath)).digest("hex");
const vendored = readFileSync(resolve(CONTROL_VOLTAGE_DIR, "VENDORED.md"), "utf8");
const commitMatch = /Source commit:\s*`([0-9a-f]{40})`/.exec(vendored);
if (commitMatch === null || commitMatch[1] === undefined) throw new Error("VENDORED.md: no 'Source commit: `<sha>`' line");
const sourceCommit = commitMatch[1];
const shaLine = new RegExp(`\\|\\s*control-voltage\\.json\\s*\\|[^\\n]*\\|\\s*([0-9a-f]{64})\\s*\\|`).exec(vendored);
if (shaLine === null || shaLine[1] === undefined) throw new Error("VENDORED.md: no sha256 for control-voltage.json");
if (shaLine[1] !== sha) throw new Error(`control-voltage.json sha256 ${sha} differs from VENDORED.md ${shaLine[1]}`);

const circuit = circuitCells(loadFixture(fixturePath));
const laws = loadGainLaws();

out("Control voltage: the block model beside the CAT22 card, per detector variant");
out("Diagnostic only. The card's control voltage is a diagnostic fixture (not fitting data, not an acceptance curve).");
out("Nothing is fitted, tuned or adopted from these outcomes; no variant is adopted. What follows is the operator's call.");
out(`Model fingerprint ${modelFingerprint()}; time domain at ${FS} Hz; comparison at 1000 Hz, ${DRIVEN_LEVELS.join(", ")} dBV.`);
out(`Vendored fixture: tests/fixtures/a-type-encoder/control-voltage/control-voltage.json, source commit ${sourceCommit}, sha256 ${sha}.`);
out(`Gain laws: ${GAIN_LAW_FIT_PATH.split("/docs/")[1] ?? GAIN_LAW_FIT_PATH}.`);
out();
out("Comparison rules (plan decision 3, operator-approved, quoted). These are screening thresholds: they sort outcomes for");
out("reading, and none is a measured uncertainty of these nodes.");
out("  Why each limit: the 1 mV figure is the circuit's own settling scale, not an error bound. The 0.5 dB figure is C3's");
out("  tolerance on total encoder gain, not on the compressor's internal gain. The 10% figure is C6's tolerance on timing,");
out("  not on the detector's rise.");
out("  Raw figures: every raw difference is reported. Any cell within +/-50% of its threshold is marked \"near the boundary\".");
out("  (i) agrees when the difference is under 1 mV.");
out("  (iii) and (iv) agree within 0.5 dB.");
out("  (ii) agrees, for an eligible cell, within +/-10% of the circuit's rise where its |rise| is at least 10 mV; within 1 mV");
out("  absolute where its |rise| is under 10 mV.");
out("  Eligibility: a cell is scored only when the circuit's riseValid is true and the model is stable on comparable windows");
out("  (its last two 100 ms means agree within 1 mV, |lastWindowChangeVolts| < 0.001). An ineligible cell is never scored.");
out("  Readings (the loop is closed, so these support or weaken a hypothesis; they do not prove a cause):");
out("    (iii) and (iv) agree but (ii) does not, for a variant: supports the detector, under that variant, as a cause of A1.");
out("    (iii) does not agree: supports the gain law in the running loop as a cause only when the law's gain spread across the");
out("    circuit's ripple is under 0.25 dB (half the threshold). Otherwise the attribution is reported as unresolved: the");
out("    fixture cannot separate the law from the ripple and correlation effects.");
out("    (iv) does not agree: supports the level path ahead of the compressor.");
out("    (i) does not agree: weakens A3's mapping assumption.");
out("  No variant is adopted, and no parameter is tuned, from any outcome.");
out();

// Model runs: per variant, per level.
const rowsByVariant = new Map<string, ComparisonRow[]>();
for (const v of DETECTOR_VARIANTS) {
  const rows: ComparisonRow[] = [];
  for (const level of DRIVEN_LEVELS) {
    log(`control ${v.id} ${level} dBV`);
    rows.push(...compareVariant(v.id, controlVoltsAt(v.options, 1000, level, FS), level, circuit, laws));
  }
  rowsByVariant.set(v.id, rows);
}
const rowsOf = (id: string): ComparisonRow[] => {
  const r = rowsByVariant.get(id);
  if (r === undefined) throw new Error(`no rows for variant ${id}`);
  return r;
};
const baselineOf = (r: ComparisonRow): number => {
  const law = laws.get(r.band);
  if (law === undefined) throw new Error(`no gain law for band ${r.band}`);
  return law.context.baselineControlV;
};
const first = DETECTOR_VARIANTS[0];
if (first === undefined) throw new Error("no detector variants");

// (i) per band: independent of the variant (the model's rest is the law's baselineControlV by construction).
out("(i) Baseline, per band: the model's rest (the gain law's baselineControlV) minus the circuit's zero-signal mean");
out("    Independent of the detector variant. A3's assumption: the sweep's held operating point is the running card's zero-signal state.");
for (const band of BANDS) {
  const row = rowsOf(first.id).find((r) => r.band === band);
  if (row === undefined) throw new Error(`no row for band ${band}`);
  out(`  band ${band}: difference ${signed(row.baselineDifferenceVolts * 1e3, 4)} mV, (i) ${yn(row.baselineAgrees)}${near(row.nearBoundary.baseline)}`);
}
out();

// (iii) per band and level: the circuit's columns only, the same for every variant.
out("(iii) Gain law at the circuit's own operating point, per band and level: the law's gainDb(law, controlMeanVolts, 20*log10(compressorInputRms), 1000)");
out("      minus the circuit's compressorGainDb. An operating-point proxy, not an isolation of the gain law: the open-loop law at the mean");
out("      control voltage need not reproduce a closed-loop RMS ratio, since the control voltage ripples and is correlated with the audio.");
out("      The law's gain spread across the circuit's ripple (gainDb at controlMinVolts minus at controlMaxVolts) is reported beside the residual.");
out("      Computed from the circuit's columns only; the same for every variant.");
for (const level of DRIVEN_LEVELS) {
  for (const band of BANDS) {
    const row = rowsOf(first.id).find((r) => r.band === band && r.inputDbv === level);
    if (row === undefined) throw new Error(`no row for band ${band} at ${level} dBV`);
    out(`  ${level} dBV band ${band}: residual ${signed(row.gainLawResidualDb, 4)} dB${near(row.nearBoundary.gainLaw)}; ` +
      `ripple spread ${signed(row.rippleGainSpreadDb, 4)} dB${near(row.nearBoundary.rippleSpread)}; reading ${row.gainLawReading}`);
  }
}
out();

// (iv) per variant, band, level.
out("(iv) Compressor input level, per variant, band and level: the running model's AC RMS at the compressor input (last 100 ms),");
out("     20*log10(RMS) in dBV, beside 20*log10(the circuit's compressorInputRms). Model minus circuit. The analog design's level");
out("     (|inputLowPass * bandFilter(n)| at 1 kHz + the pin-10 level) is a separate diagnostic column and scores nothing.");
for (const v of DETECTOR_VARIANTS) {
  out(`  ${v.id}:`);
  for (const r of rowsOf(v.id)) {
    out(`    ${r.inputDbv} dBV band ${r.band}: model ${fx(r.modelInputDbv, 4)} dBV; circuit ${fx(r.circuitInputDbv, 4)} dBV; ` +
      `difference ${signed(r.inputLevelDifferenceDb, 4)} dB, (iv) ${yn(r.inputLevelAgrees)}${near(r.nearBoundary.inputLevel)}; ` +
      `analog design ${fx(r.analogInputDbv, 4)} dBV (diagnostic)`);
  }
}
out();

// (ii) per variant, band, level.
out("(ii) Rise, per variant, band and level: the model's rise (its 2 s probe mean minus baselineControlV) beside the circuit's controlRiseVolts.");
out("     Difference is model minus circuit, in mV; ratio is model/circuit (null where the circuit's |rise| is under 10 mV);");
out("     gain effect is the law's gainDb at the circuit's mean control voltage minus at that voltage plus the difference, at the circuit's");
out("     input level, in dB (positive: the model loses gain relative to the card). The gain law is flat below a control-voltage knee, so many");
out("     gain effects are exactly 0 dB; that is the law's result.");
for (const v of DETECTOR_VARIANTS) {
  out(`  ${v.id}:`);
  for (const r of rowsOf(v.id)) {
    const ratio = r.riseRatio === null ? "null" : fx(r.riseRatio, 4);
    out(`    ${r.inputDbv} dBV band ${r.band}: model mean ${fx(baselineOf(r) + r.modelRiseVolts, 6)} V; model rise ${mv(r.modelRiseVolts)} mV; circuit rise ${mv(r.circuitRiseVolts)} mV; ` +
      `difference ${signed(r.riseDifferenceVolts * 1e3, 4)} mV; ratio ${ratio}; rule ${r.riseRule}; ` +
      `gain effect ${signed(r.riseGainEffectDb, 4)} dB; (ii) ${yn(r.riseAgrees)}${near(r.nearBoundary.rise)}` +
      (r.excluded === null ? "" : ` (excluded: ${r.excluded})`));
  }
}
out();

// Excluded cells and counts.
out("(ii) Excluded cells and counts, per variant (counts are out of the eligible cells)");
for (const v of DETECTOR_VARIANTS) {
  const c = eligibleCounts(rowsOf(v.id));
  out(`  ${v.id}: (ii) agrees in ${c.agrees} of ${c.eligible} eligible cells; excluded ${c.excluded.length} of ${rowsOf(v.id).length}`);
  for (const e of c.excluded) out(`    excluded: ${e.row.inputDbv} dBV band ${e.row.band}: ${e.reason}`);
}
out();

// Readings of decision 3 per variant, band and level.
out("Readings of decision 3 that each variant's outcomes meet, per band and level. Words as decision 3 assigns them: supports, weakens,");
out("unresolved; \"no reading applies\" when no reading's condition is met. Each is a reading of the outcome, not a cause found.");
out("  (i) is the same for every variant; (iii) is the same for every variant; (iv) and (ii) depend on the variant.");
for (const v of DETECTOR_VARIANTS) {
  out(`  ${v.id}:`);
  for (const r of rowsOf(v.id)) {
    const readings: string[] = [];
    if (!r.baselineAgrees) readings.push("(i) does not agree: weakens A3's mapping assumption");
    if (!r.gainLawAgrees) {
      readings.push(r.gainLawReading === "supports gain law"
        ? "(iii) does not agree, ripple spread under 0.25 dB: supports the gain law in the running loop as a cause"
        : "(iii) does not agree, ripple spread at least 0.25 dB: unresolved (the fixture cannot separate the law from ripple and correlation effects)");
    }
    if (!r.inputLevelAgrees) readings.push("(iv) does not agree: supports the level path ahead of the compressor");
    if (r.gainLawAgrees && r.inputLevelAgrees && r.riseAgrees === false) {
      readings.push("(iii) and (iv) agree, (ii) does not: supports the detector, under this variant, as a cause of A1");
    }
    const note = r.excluded === null ? "" : ` [(ii) not scored: ${r.excluded}]`;
    out(`    ${r.inputDbv} dBV band ${r.band}: ${readings.length === 0 ? "no reading applies" : readings.join("; ")}${note}`);
  }
}
out();

out(`Run time ${((Date.now() - t0) / 1000).toFixed(0)} s.`);
const path = resolve(GAIN_LAW_FIT_PATH, "../control-voltage-comparison.txt");
writeFileSync(path, `${lines.join("\n")}\n`);
log(`wrote ${path}`);
console.error("CONTROL VOLTAGE COMPARISON DONE");

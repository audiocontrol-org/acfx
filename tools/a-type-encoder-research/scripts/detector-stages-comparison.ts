// Usage: bun scripts/detector-stages-comparison.ts [--existing-variants-only]
// The block model's detector stages beside the CAT22 card's (the vendored diagnostic detector-stages
// fixture and its replay traces), per band and level (1 kHz; -45, -40 and -30 dBV), two ways: open-loop
// replay driven by the card's own stage inputs (R1-R3, 64 kHz), and the closed loop under each of the six
// detector variants (C, 48 kHz). Writes docs/a-type-encoder/research/data/detector-stages-comparison.txt.
// Diagnostic only: the thresholds are the operator's screening thresholds (plan decision 4); nothing is
// fitted, tuned or adopted from the outcome. Each detectorStagesAt call renders 2 s; the exponential
// variants are slower.
// Under the detector elements (the elements plan docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md,
// Task 10): the rest diagnostic, R2 under the rectifier configurations, R3 under the elements, the
// rest-only controls (decision 4(b)), (C) under all twelve variants and the 48 kHz discretisation
// error. --existing-variants-only restricts (C) to the six existing variants (the Task 10 check run);
// every replay section still runs in full.
import { createHash } from "node:crypto";
import { readFileSync, writeFileSync } from "node:fs";
import { relative, resolve } from "node:path";
import { detectorElementsOf } from "@/compressor-sim";
import { circuitCells, DRIVEN_LEVELS, type DrivenLevel } from "@/control-voltage-comparison";
import { BANDS, type Band } from "@/detector";
import { amplifierOperatingPoint } from "@/detector-amplifier";
import { discretisationAt48k } from "@/detector-discretisation";
import { INTEGRATOR_LAWS, integratorRestVolts, RECTIFIER_LAWS, replayIntegrator, replayRectifier } from "@/detector-replay";
import { integratorLawOf, replayIntegratorRestOnly } from "@/detector-replay-elements";
import {
  anodeBiasEstimateVolts,
  anodeBiasZeroSignalVolts,
  cardOperatingPoint,
  cardStageCells,
  cardTheveninGainDb,
  circuitCellFor,
  replayDrive,
  replayFollower,
  type CardStageCell,
} from "@/detector-stages-card";
import {
  cardDriveCell,
  compareClosedLoop,
  compareReplayGain,
  compareReplayRectifier,
  integratorRow,
  omissions,
  rectifierDriveSeam,
  type ClosedLoopRow,
  type ClosedLoopTransferRow,
  type ReplayGainRow,
  type ReplayStageRow,
} from "@/detector-stages-comparison";
import {
  anodeBiasLine,
  cellName,
  controlVoltageModelMeans,
  closedLoopRowLine,
  countLines,
  gainCellLines,
  integratorLines,
  lineMeanMismatches,
  mv,
  near,
  notDiscriminatingReason,
  omissionLine,
  operatorNotes,
  planSection,
  rectifierRowLine,
  signed,
  smv,
  smv6,
} from "@/detector-stages-report";
import { restOnlyRows, restOnlySteps } from "@/detector-stages-elements";
import {
  approvedSection,
  C_ELEMENTS_NOTE,
  checkRulings,
  discretisationLines,
  elementsHeaderLines,
  readingLine,
  remainingOmissionLines,
  REST_ONLY_R3_NOTE,
  restOnlyIntegratorLine,
  restOnlyRowLine,
  runScope,
} from "@/detector-stages-elements-report";
import { configSection, DIODE_LAWS, r3ElementsSection, restDiagnosticSection, type SectionsContext } from "@/detector-stages-elements-sections";
import { loadDetectorStagesTraces, traceFor } from "@/detector-stages-traces";
import { baseVariantOf, detectorStagesAt, DETECTOR_VARIANTS, REST_ONLY_CONTROLS, type BandStages, type DetectorVariant } from "@/detector-variants";
import { CONTROL_VOLTAGE_DIR, DETECTOR_STAGES_DIR, loadFixture } from "@/fixtures";
import { GAIN_LAW_FIT_PATH, lawFor, loadGainLaws } from "@/gain-law-file";
import { modelFingerprint } from "@/run-cache";

const FS = 48000;
const scope = runScope(process.argv.slice(2));
const lines: string[] = [];
const out = (s: string = ""): void => {
  lines.push(s);
};
const log = (s: string): void => console.error(`[${new Date().toISOString()}] ${s}`);

const t0 = Date.now();
const REPO_ROOT = resolve(import.meta.dir, "../../..");
if (relative(REPO_ROOT, GAIN_LAW_FIT_PATH).startsWith("..")) throw new Error(`gain-law-fit.json is outside the repo: ${GAIN_LAW_FIT_PATH}`);

// The plan, read at run time: decision 4 verbatim, decision 3's eligibility and discriminating rules
// verbatim, and the operator's 2026-12-14 notes in decision 3's R2 and R3.
const PLAN_REL = "docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md";
const PLAN_PATH = resolve(REPO_ROOT, PLAN_REL);
const planBytes = readFileSync(PLAN_PATH);
const planBlobHash = createHash("sha1").update(`blob ${planBytes.length}\0`).update(planBytes).digest("hex");
const planLines = planBytes.toString("utf8").split("\n");
const DECISION_4 = planSection(planLines, "4. **Comparison rules.**", "5. **Documents.**", PLAN_PATH);
const DECISION_3 = planSection(planLines, "3. **What is compared.**", "4. **Comparison rules.**", PLAN_PATH);
const eligibilityAt = DECISION_3.findIndex((l) => l.startsWith("   - **Eligibility.**"));
if (eligibilityAt < 0) throw new Error(`decision 3's "   - **Eligibility.**" bullet not found in ${PLAN_PATH}`);
const DECISION_3_RULES = DECISION_3.slice(eligibilityAt);
const R2_R3_NOTES = operatorNotes(DECISION_3.slice(0, DECISION_3.findIndex((l) => l.startsWith("   - **(C) Closed loop.**"))));
if (R2_R3_NOTES.length !== 2) throw new Error(`expected the operator's two 2026-12-14 notes in decision 3's R2 and R3, found ${R2_R3_NOTES.length}`);

// The elements plan, read at run time: its approved decisions 4, 8-11 and 17, verbatim.
const ELEMENTS_PLAN_REL = "docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md";
const ELEMENTS_PLAN_PATH = resolve(REPO_ROOT, ELEMENTS_PLAN_REL);
const elementsPlanBytes = readFileSync(ELEMENTS_PLAN_PATH);
const elementsPlanBlobHash = createHash("sha1").update(`blob ${elementsPlanBytes.length}\0`).update(elementsPlanBytes).digest("hex");
const elementsPlanLines = elementsPlanBytes.toString("utf8").split("\n");
const elementsQuoted = [
  { title: "Decision 4", start: "4. **What the absolute rest solve", end: "5. **Qn09's cut-off" },
  { title: "Decisions 8-11", start: "8. **R2 under the configurations", end: "12. **The C3 sensitivity" },
  { title: "Decision 17", start: "17. **Counting duplicate R2 rows", end: "18. **Design §8" },
].map((d) => ({ title: d.title, lines: approvedSection(planSection(elementsPlanLines, d.start, d.end, ELEMENTS_PLAN_PATH), `${d.title} of ${ELEMENTS_PLAN_REL}`) }));
checkRulings(elementsQuoted.flatMap((q) => q.lines), ELEMENTS_PLAN_REL);

// The vendored files: source commit and sha256, each checked against VENDORED.md.
const vendored = readFileSync(resolve(DETECTOR_STAGES_DIR, "VENDORED.md"), "utf8");
const commitMatch = /Source commit:\s*`([0-9a-f]{40})`/.exec(vendored);
if (commitMatch === null || commitMatch[1] === undefined) throw new Error("detector-stages VENDORED.md: no 'Source commit: `<sha>`' line");
const sourceCommit = commitMatch[1];
const VENDORED_FILES = ["detector-stages.json", "detector-stages-traces.json", "detector-stages.md"] as const;
const shas = VENDORED_FILES.map((file) => {
  const sha = createHash("sha256").update(readFileSync(resolve(DETECTOR_STAGES_DIR, file))).digest("hex");
  const row = new RegExp(`\\|\\s*${file.replace(/[.]/g, "\\.")}\\s*\\|[^\\n]*\\|\\s*([0-9a-f]{64})\\s*\\|`).exec(vendored);
  if (row === null || row[1] === undefined) throw new Error(`detector-stages VENDORED.md: no sha256 for ${file}`);
  if (row[1] !== sha) throw new Error(`${file} sha256 ${sha} differs from VENDORED.md ${row[1]}`);
  return { file, sha };
});

const stagesFixture = loadFixture(resolve(DETECTOR_STAGES_DIR, "detector-stages.json"));
const card = cardStageCells(stagesFixture);
const traces = loadDetectorStagesTraces(resolve(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));
const circuits = circuitCells(loadFixture(resolve(CONTROL_VOLTAGE_DIR, "control-voltage.json")));
const laws = loadGainLaws();
const cardAt = (band: Band, level: DrivenLevel): CardStageCell => {
  const found = card.driven.filter((c) => c.band === band && c.inputDbv === level);
  const [only] = found;
  if (found.length !== 1 || only === undefined) throw new Error(`${found.length} card stage cells for band ${band} at ${level} dBV`);
  return only;
};
const zeroMeansOf = (band: Band) => {
  const z = card.zeroMeans.get(band);
  if (z === undefined) throw new Error(`no zero-signal means for band ${band}`);
  return z;
};
const cells = DRIVEN_LEVELS.flatMap((level) => BANDS.map((band) => ({ band, level })));

out("Detector stages: the block model beside the CAT22 card, open-loop replay and closed loop");
out("Diagnostic only. The card's detector stages are a diagnostic fixture (not fitting data, not an acceptance curve).");
out("Nothing is fitted, tuned or adopted from these outcomes; no variant is adopted. What follows is the operator's call.");
out(`Model fingerprint ${modelFingerprint()}; replay at 64000 Hz (2 s, last 100 cycles); closed loop at ${FS} Hz (2 s, last 100 ms); 1000 Hz, ${DRIVEN_LEVELS.join(", ")} dBV.`);
out(`Vendored files: tests/fixtures/a-type-encoder/detector-stages/, source commit ${sourceCommit} (audio-circuits), each sha256 checked against VENDORED.md:`);
for (const s of shas) out(`  ${s.file}: sha256 ${s.sha}`);
out("Control-voltage cells (the gain effect's operating point): tests/fixtures/a-type-encoder/control-voltage/control-voltage.json.");
out(`Gain laws: ${relative(REPO_ROOT, GAIN_LAW_FIT_PATH)}.`);
out();
out("The rules below are screening thresholds: they sort outcomes for reading, and none is a measured uncertainty of these nodes.");
out(`Plan file read at run time: ${PLAN_REL}, git blob hash ${planBlobHash}.`);
out("Decision 4 of the operator-approved plan, quoted verbatim from the plan file at run time:");
for (const l of DECISION_4) out(l === "" ? "" : `  | ${l}`);
out("Decision 3's eligibility and discriminating rules (with the operator's 2026-12-14 notes on them), quoted verbatim from the plan file:");
for (const l of DECISION_3_RULES) out(l === "" ? "" : `  | ${l}`);
out("The operator's 2026-12-14 notes in decision 3's R2 and R3, quoted verbatim from the plan file:");
for (const l of R2_R3_NOTES) out(`  | ${l}`);
out("How these notes apply here:");
out("  - R2: each R2 reading is headed \"the rectifier stage as modelled: <law>, with Cn08/Cn09 and Rn33/Rn34 omitted\".");
out("  - R2: the anode-bias gain effect carries the increment (driven drop minus zero-signal drop); the whole drop and its zero-signal value are printed beside it.");
out("  - R3 integrator: a follower trace with a seam departure over 1% is flagged \"trace seam\" beside its row, with its seam figures, and not excluded (it gives no reading).");
out("    For R2 the seam rule excludes, as approved.");
out("  - R3 integrator: the card control's 1 kHz and 2 kHz components and the model line's 2 kHz component are given beside the min/max ripple.");
out("  - Discrimination: whether a row is discriminating depends on its own difference. A row is discriminating when the gain law's effect of that row's own");
out("    line-equivalent difference, at the card's operating point, is non-zero, and the card's rise is at least 10 mV. Below the law's knee every");
out("    control-line difference has a +0.0000 dB effect: that is the law's result, not a measured agreement.");
out("  - (C): the rectifier efficiency, where it does not agree with the model below the card, reads \"rectifier efficiency, under this variant, departs below the card\".");
out("  - (C) (Task 6 review I1): under the six existing variants tp66/tp67, tp65/tp66 and line/tp65 are 1 by construction and give no reading; each row reads \"no reading: the model's");
out("    ratio is 1 by construction; this is R3's omission '<omission>', sized there (same in every variant)\", with its raw figures. There only the rectifier");
out("    efficiency reads in (C). The R2 tp66 row carries a note that it includes the Qn09 base-current omission, with that omission's gain effect.");
out();
for (const l of elementsHeaderLines(ELEMENTS_PLAN_REL, elementsPlanBlobHash, elementsQuoted, scope)) out(l);
out();

// R1.
log("R1");
const r1Rows: ReplayGainRow[] = [];
out("(R1) Amplifier gain, per band and level: the card's Thevenin gain beside the model's, ideal and corrected (gain correction -0.97 dB).");
out("     The card's Thevenin gain is the AC RMS of each splitter output over the AC RMS of w_in·compressorInput + w_out·compressorOutput (detectorWeights),");
out("     over the traces' 20 cycles. Difference is model minus card. Not time-stepped, so the seam rule does not apply.");
out("     Definitional note: the fixture's ampGainEmitterDb is taken against mixRms, the AC RMS at Cn07's + plate, a node near Qn07's virtual ground,");
out("     not against the Thevenin mix the model's gain is defined from. It is a different quantity, reported unscored beside each cell.");
for (const { band, level } of cells) {
  const c = cardAt(band, level);
  const rows = compareReplayGain(band, level, c, cardTheveninGainDb(traceFor(traces, band, level)));
  r1Rows.push(...rows);
  out(`  ${cellName(c)}: fixture ampGainEmitterDb ${c.fixtureAmpGainEmitterDb.toFixed(4)} dB (against Cn07's + plate; unscored, a different quantity)`);
  for (const l of gainCellLines(rows)) out(l);
}
out("  Qn07's zero-signal operating point, per band: the card's (fixture ampCollectorMeanVolts, ampCollectorCurrentAmps) beside");
out("  amplifierOperatingPoint's (detector-amplifier.ts, Estimated Vbe 0.65 V, base current neglected). Unscored (decision 8(a)).");
for (const band of BANDS) {
  const op = cardOperatingPoint(stagesFixture, band);
  const m = amplifierOperatingPoint(band);
  out(`    band ${band}: card collector ${op.collectorVolts.toFixed(4)} V, ${(op.collectorCurrentAmps * 1e3).toFixed(4)} mA; ` +
    `model ${m.collectorV.toFixed(4)} V, ${(m.collectorCurrentA * 1e3).toFixed(4)} mA; ` +
    `difference (model minus card) ${smv(m.collectorV - op.collectorVolts)} mV (${signed((100 * (m.collectorV - op.collectorVolts)) / op.collectorVolts, 2)} %), ` +
    `${signed((m.collectorCurrentA - op.collectorCurrentAmps) * 1e6, 2)} uA (${signed((100 * (m.collectorCurrentA - op.collectorCurrentAmps)) / op.collectorCurrentAmps, 2)} %)`);
}
out("  R1 counts (out of the eligible rows; each cell has four rows: two splitter outputs against two model gains):");
for (const l of countLines(r1Rows, (r) => `${cellName(r)} ${r.output} against ${r.model}`, "    ")) out(l);
out();

// R2.
out("(R2) The rectifier stage as modelled (law, with Cn08/Cn09 and Rn33/Rn34 omitted), per law, band and level.");
out("     The rectifier and pre-integrator are one stage in the model. Drive: the card's splitter outputs, AC only, a = (emitter − collector)/2,");
out("     s = |a|, repeated periodically for 2 s at 64 kHz from the law's rest; tp67 and tp66 over the last 100 cycles, rises against the model's rest.");
out("     The model omits the coupling capacitors Cn08 and Cn09 and the anode bias resistors Rn33 and Rn34. Cn08/Cn09 block DC, so all of the");
out("     rectifier's DC current comes through Rn33/Rn34, and lowers each anode's DC by (Rn33 ∥ Rn34)·I, I = (tp67 − 3.2 V)/Rn35 + (tp67 − tp66)/Rn36");
out("     from the card's means. That estimate is printed beside each cell, unscored; its gain effect carries the increment, carried to the line as a tp67 difference.");
out("     A difference is model minus card, carried to the line at the card's later transfer ratios; the gain effect is riseGainEffectDb at the card's");
out("     operating point (positive: the model loses gain relative to the card). Rule (ii) is descriptive only. Seam: the splitter outputs and a.");
const r2ByLaw = new Map<string, ReplayStageRow[]>();
for (const law of RECTIFIER_LAWS) {
  log(`R2 ${law}`);
  const rows: ReplayStageRow[] = [];
  out(`  ${law}:`);
  for (const { band, level } of cells) {
    const c = cardAt(band, level);
    const trace = traceFor(traces, band, level);
    const drive = replayDrive(trace);
    const seam = rectifierDriveSeam(trace);
    const anodeBias = { drivenVolts: anodeBiasEstimateVolts(c, band), zeroSignalVolts: anodeBiasZeroSignalVolts(zeroMeansOf(band), band) };
    const cellRows = compareReplayRectifier(band, level, law, replayRectifier(band, law, drive.a), c, circuitCellFor(circuits, band, level), lawFor(laws, band), anodeBias, seam.flagged);
    rows.push(...cellRows);
    out(`    ${cellName(c)}: drive a AC RMS ${mv(drive.differentialRms)} mV; common mode AC RMS ${mv(drive.commonModeRms)} mV ` +
      `(${((100 * drive.commonModeRms) / drive.differentialRms).toFixed(2)} % of a's; diagnostic of the symmetric-drive assumption)`);
    const seamText = (name: string, s: { seamStep: number; periodicStep: number; departure: number; flagged: boolean }): string =>
      `${name} seam ${smv6(s.seamStep)} mV against ${smv6(s.periodicStep)} mV, departure ${(s.departure * 1e3).toFixed(6)} mV${s.flagged ? " [trace seam]" : ""}`;
    out(`      ${seamText("splitter emitter", seam.splitterEmitter)}; ${seamText("collector", seam.splitterCollector)}; ${seamText("a", seam.drive)}`);
    for (const r of cellRows) out(rectifierRowLine(r));
    const [first] = cellRows;
    if (first === undefined) throw new Error(`no R2 rows for ${cellName(c)}`);
    out(anodeBiasLine(first));
  }
  r2ByLaw.set(law, rows);
}
out("  R2 non-discriminating rows, per law:");
for (const [law, rows] of r2ByLaw) {
  const nd = rows.filter((r) => r.excluded === null && r.discriminating === false);
  out(`    ${law}:${nd.length === 0 ? " none" : ""}`);
  for (const r of nd) out(`      ${cellName(r)} ${r.node}: ${notDiscriminatingReason(r.gainEffectDb, r.lineEquivalentVolts, r.cardRiseVolts)}`);
}
out("  R2 counts per law (out of the eligible rows; two rows per cell, tp67 and tp66):");
for (const [law, rows] of r2ByLaw) {
  out(`    ${law}:`);
  for (const l of countLines(rows, (r) => `${cellName(r)} ${r.node}`, "      ")) out(l);
}
out();

// The rest diagnostic and R2 under the configurations (elements plan, decisions 6, 8, 11 and 17).
const sections: SectionsContext = { cells, cardAt, zeroMeansOf, traces, circuits, laws, log };
const baselineOf = (band: Band): number => lawFor(laws, band).context.baselineControlV;
for (const l of restDiagnosticSection(sections)) out(l);
out();
const configs = configSection(sections);
for (const l of configs.lines) out(l);
out();

// R3.
out("(R3) Follower and integrator: model omissions, sized by the card. Unscored, without supports/weakens readings.");
out("     In the block model and the six existing variants these stages have unity DC transfer by construction: Qn09's Vbe is folded into the rest point and it draws no base current,");
out("     so tp65 = tp66 while it conducts, and the control-line leak (R110 + R111∥R112, detector.md, \"Control-line leak\", predicted 0.983) is omitted.");
out("     Each omission: the card's own transfer (Qn09 base current: tp66/tp67; follower Vbe: tp65/tp66; control-line leak: line/tp65, beside 0.983),");
out("     (1 − transfer) × the card's rise into it carried to the line, and its gain effect, stated beside the 0.25 dB screen as a size, not a verdict.");
for (const { band, level } of cells) {
  out(`  ${level} dBV band ${band}:`);
  for (const o of omissions(band, level, cardAt(band, level), circuitCellFor(circuits, band, level), lawFor(laws, band))) {
    out(omissionLine(o) + (o.omission === "control-line leak" ? `; detector.md predicts 0.983` : ""));
  }
}
out("  The integrator replay: the card's follower trace (tp65), rebased onto the model's rest, fed to the model's integrator as its tp66 (its follower");
out("  being unity), 2 s at 64 kHz; the line over the last 100 cycles. The line's mean is not scored: it is the control-line leak above.");
out("  Harmonics are peak amplitudes over the window (the model's last 100 cycles; the card trace's 20 cycles).");
out("  Note (operator, 2026-12-14): the card's control ripple is almost all at 1 kHz, which a full-wave rectifier through an RC integrator cannot");
out("  produce, so it arrives by another path.");
for (const { band, level } of cells) {
  log(`R3 integrator band ${band} ${level} dBV`);
  out(`    ${level} dBV band ${band}:`);
  const trace = traceFor(traces, band, level);
  for (const law of INTEGRATOR_LAWS) {
    const follower = replayFollower(trace, zeroMeansOf(band).follower, integratorRestVolts(band, law));
    const baseRow = integratorRow(band, level, law, replayIntegrator(band, law, follower), trace, circuitCellFor(circuits, band, level));
    for (const l of integratorLines(baseRow)) out(l);
    for (const rectifierLaw of RECTIFIER_LAWS.filter((r) => integratorLawOf(r) === law)) {
      const control = integratorRow(band, level, law, replayIntegratorRestOnly(band, law, rectifierLaw, follower), trace, circuitCellFor(circuits, band, level));
      out(restOnlyIntegratorLine(control, rectifierLaw, baseRow));
    }
  }
}
for (const l of REST_ONLY_R3_NOTE) out(l);
out();

// R3 under the elements (elements plan, decision 10).
const r3e = r3ElementsSection(sections);
for (const l of r3e.lines) out(l);
out();

// (C).
out("(C) Closed loop, per variant, band and level: the running model at 48 kHz for 2 s from rest (the controlVoltsAt probe with the detector observer),");
out("    over the last 100 ms. The loop is closed, so every stage sees the compressor output the whole loop sets. Model minus card throughout.");
out("    The running gain is drive RMS over Thevenin-mix RMS; in the model drive = gain·mix exactly, so it duplicates R1 and is shown so.");
out("    The rectifier efficiency is tp67's rise over the drive's AC RMS (the card's: its rectifier rise over a's AC RMS). A rise difference is carried");
out("    to the line at the card's later transfer ratios; a ratio difference is (model − card) × the card's rise into that stage, carried the same way.");
out("    The rises, the mix and the running gain are reported, not read. Under the six existing variants tp66/tp67, tp65/tp66 and line/tp65 are 1 by construction:");
out("    their raw figures are given, and they give no reading (each is R3's omission, sized there); there readings come only from the rectifier efficiency.");
const drives = cells.map(({ band, level }) => cardDriveCell(traceFor(traces, band, level)));
if (scope === "all") for (const l of C_ELEMENTS_NOTE) out(l);
const cByVariant = new Map<string, ClosedLoopRow[]>();
const modelLineMeans = new Map<string, string>();
type LevelRun = { level: DrivenLevel; stages: readonly BandStages[] };
const runVariant = (v: DetectorVariant): LevelRun[] =>
  DRIVEN_LEVELS.map((level) => {
    log(`C ${v.id} ${level} dBV`);
    return { level, stages: detectorStagesAt(v.options, 1000, level, FS) };
  });
const theOne = <T>(xs: readonly T[], what: string): T => {
  const [x] = xs;
  if (xs.length !== 1 || x === undefined) throw new Error(`${xs.length} ${what}`);
  return x;
};
const printVariant = (v: DetectorVariant, runs: readonly LevelRun[]): ClosedLoopRow[] => {
  const rows: ClosedLoopRow[] = [];
  out(`  ${v.id}:`);
  for (const { level, stages } of runs) {
    const levelRows = compareClosedLoop(v.id, stages, level, card.driven, drives, circuits, laws);
    rows.push(...levelRows);
    for (const band of BANDS) {
      const s = stages.find((x) => x.band === band);
      if (s === undefined) throw new Error(`${v.id}: no model stages for band ${band}`);
      const lineMean = lawFor(laws, band).context.baselineControlV + s.rises.line;
      modelLineMeans.set(`${v.id} ${level} ${band}`, lineMean.toFixed(6));
      out(`    ${level} dBV band ${band}:`);
      for (const r of levelRows.filter((x) => x.band === band)) out(closedLoopRowLine(r, lineMean));
    }
  }
  cByVariant.set(v.id, rows);
  return rows;
};
for (const base of DETECTOR_VARIANTS.filter((v) => detectorElementsOf(v.options) === "none")) {
  const baseRows = printVariant(base, runVariant(base));
  if (scope === "existing-only") continue;
  const control = theOne(REST_ONLY_CONTROLS.filter((c) => c.id === `${base.id}-rest-only`), `rest-only controls for ${base.id}`);
  const counterpart = theOne(DETECTOR_VARIANTS.filter((v) => detectorElementsOf(v.options) === "card" && baseVariantOf(v.id).id === base.id), `counterparts of ${base.id}`);
  const controlRows = runVariant(control).flatMap(({ level, stages }) => restOnlyRows(control.id, stages, level, card.driven, drives, circuits, laws));
  const counterpartRuns = runVariant(counterpart);
  const counterpartRows = counterpartRuns.flatMap(({ level, stages }) => compareClosedLoop(counterpart.id, stages, level, card.driven, drives, circuits, laws));
  const steps = restOnlySteps(baseRows, controlRows, counterpartRows);
  out(`  ${control.id} (rest-only control, decision 4(b): a diagnostic, not a variant; unscored, not counted):`);
  for (const level of DRIVEN_LEVELS) {
    for (const band of BANDS) {
      out(`    ${level} dBV band ${band}:`);
      for (const r of controlRows.filter((x) => x.figures.band === band && x.figures.inputDbv === level)) {
        const step = theOne(steps.filter((x) => x.band === band && x.inputDbv === level && x.quantity === r.figures.quantity), `steps for ${control.id} ${r.figures.quantity}`);
        out(restOnlyRowLine(r, step));
      }
    }
  }
  printVariant(counterpart, counterpartRuns);
}
out("  (C) non-discriminating rises and transfer quantities (the rectifier efficiency, and under the elements the ratios), per variant:");
for (const [id, rows] of cByVariant) {
  const nd = rows.filter((r) => r.excluded === null && r.discriminating === false);
  out(`    ${id}:${nd.length === 0 ? " none" : ""}`);
  for (const r of nd) {
    if (r.kind !== "rise" && r.kind !== "transfer") throw new Error(`${id}: a ${r.kind} row is marked not discriminating`);
    const cardRise = r.kind === "rise" ? r.card : r.cardRiseVolts;
    out(`      ${cellName(r)} ${r.quantity}: ${notDiscriminatingReason(r.gainEffectDb, r.lineEquivalentVolts, cardRise)}`);
  }
}
out("  (C) counts per variant (out of the eligible rows):");
for (const [id, rows] of cByVariant) {
  out(`    ${id}:`);
  for (const l of countLines(rows, (r) => `${cellName(r)} ${r.quantity}`, "      ")) out(l);
}
out();

for (const l of remainingOmissionLines()) out(l);
out();

// Readings.
out("Readings of decision 4 that the outcomes meet, from eligible, discriminating rows only. Each supports or weakens a hypothesis, or states a");
out("departure below the card; none finds a cause. R3's omissions and integrator replay give no readings; the (C) rises, mix and running gain give none,");
out("and the (C) ratios that are 1 by construction give none (each is R3's omission, sized there). Under the six existing variants only the rectifier efficiency reads in (C).");
out("Under the detector elements (the elements plan): R2's configuration rows read by decision 8, R3 under the elements by decision 10, and under the six");
out("variants with the elements the (C) ratios by decision 9. The R3 omissions above, the anode-bias increments, the loading effects, the rest diagnostic");
out("and the rest-only controls give none. Duplicate configuration rows are marked (decision 17).");
out("  R1 (per splitter output, against the ideal and the corrected gain):");
for (const r of r1Rows.filter((x) => x.model === "ideal")) {
  const corrected = r1Rows.filter((x) => x.model === "corrected" && x.band === r.band && x.inputDbv === r.inputDbv && x.output === r.output);
  const [c] = corrected;
  if (corrected.length !== 1 || c === undefined) throw new Error(`${cellName(r)} ${r.output}: ${corrected.length} corrected R1 rows`);
  const mark = c.nearBoundary === true ? ` (corrected difference ${signed(c.differenceDb, 4)} dB [near the boundary])` : "";
  out(`    ${cellName(r)} ${r.output}: ${r.reading ?? `no reading (excluded: ${r.excluded ?? "none"})`}${mark}`);
}
for (const [law, rows] of r2ByLaw) {
  out(`  R2 ${law} (the rectifier stage as modelled: ${law}, with Cn08/Cn09 and Rn33/Rn34 omitted):`);
  const read = rows.filter((r) => r.excluded === null && r.discriminating === true);
  if (read.length === 0) out("    no eligible, discriminating rows");
  for (const r of read) out(`    ${cellName(r)} ${r.node}: ${r.reading ?? "none"} (gain effect ${signed(r.gainEffectDb, 4)} dB${near(r.nearBoundary)})`);
}
out("  R2 under the configurations (decision 8), per law, configuration and form:");
for (const heading of [...new Set(configs.rows.map((r) => r.heading))]) {
  out(`    ${heading}:`);
  const read = configs.rows.filter((r) => r.heading === heading && r.excluded === null && r.discriminating === true);
  if (read.length === 0) out("      no eligible, discriminating rows");
  for (const r of read) out(readingLine(r));
}
out("  R3 under the elements (decision 10), per diode law:");
for (const [law, rows] of r3e.byLaw) {
  out(`    ${law}:`);
  const read = rows.filter((r) => r.excluded === null && r.discriminating === true);
  if (read.length === 0) out("      no eligible, discriminating rows");
  for (const r of read) out(readingLine(r));
}
for (const [id, rows] of cByVariant) {
  out(`  (C) ${id}:`);
  const read = rows.filter((r): r is ClosedLoopTransferRow => r.kind === "transfer" && r.excluded === null && r.discriminating === true);
  if (read.length === 0) out("    no eligible, discriminating rows");
  for (const r of read) {
    out(`    ${cellName(r)} ${r.quantity}: ${r.reading ?? "none"} (gain effect ${signed(r.gainEffectDb, 4)} dB${near(r.nearBoundary)})`);
  }
}
out();

log("discretisation error at 48 kHz");
const discretisation = DIODE_LAWS.flatMap((law) =>
  ([2, 3] as const).flatMap((band) => [0.3, 1.5].map((peak) => discretisationAt48k(law, band, peak, 1000, baselineOf(band)))));
for (const l of discretisationLines(discretisation)) out(l);
out();

// Plan Task 6, Step 2: the (C) control-line means against the control-voltage comparison's model means. The report is
// written before the check fails, so that a failed check keeps the output.
const cvRel = "docs/a-type-encoder/research/data/control-voltage-comparison.txt";
let checkFailure: string | null = null;
try {
  const mismatches = lineMeanMismatches(modelLineMeans, controlVoltageModelMeans(readFileSync(resolve(REPO_ROOT, cvRel), "utf8").split("\n"), cvRel), cvRel);
  out(`Check (plan Task 6, Step 2): the (C) model line means (line rise plus baselineControlV, 6 decimals) against ${cvRel}'s (ii) model means:`);
  out(`  ${modelLineMeans.size - mismatches.length} of ${modelLineMeans.size} equal to the printed digits.`);
  for (const m of mismatches) out(`  differs: ${m.key}: this run ${m.run} V, control-voltage comparison ${m.printed} V`);
  if (mismatches.length > 0) checkFailure = `${mismatches.length} control-line means differ from ${cvRel}`;
} catch (e) {
  checkFailure = `the line-mean check against ${cvRel} could not run: ${e instanceof Error ? e.message : String(e)}`;
  out(`Check (plan Task 6, Step 2) FAILED: ${checkFailure}`);
}
out();

out(`Run time ${((Date.now() - t0) / 1000).toFixed(0)} s.`);
const path = resolve(GAIN_LAW_FIT_PATH, "../detector-stages-comparison.txt");
writeFileSync(path, `${lines.join("\n")}\n`);
log(`wrote ${path}`);
if (checkFailure !== null) {
  console.error(`STEP 2 CHECK FAILED: ${checkFailure}`);
  process.exit(1);
}
console.error("DETECTOR STAGES COMPARISON DONE");

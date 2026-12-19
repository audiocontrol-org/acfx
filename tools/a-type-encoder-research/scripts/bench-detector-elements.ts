// Sensitivity only: not scored, not adopted, not used to tune. Benchmark (the elements plan's
// decision 13, the run-time gate): the wall time of a 2 s
// controlVoltsAt run (the stock block model, 48 kHz) under every detector variant and rest-only
// control, at 1 and 5 kHz and −40 and −20 dBV, one at a time; then the replays Task 8 adds, on
// one cell (band 2, −40 dBV, the vendored traces): replayRectifierConfig per rectifier law,
// configuration and form, replayElementsFromTp66 per diode law, and replayIntegratorRestOnly per
// rest-only pair (decision 4(b)); then the projection of the twelve-variant regeneration, from
// the committed reports' run times.
//
// Projection (decision 13): each committed report's run time is apportioned over the six base
// variants by their measured times; each new variant (and each rest-only control, where it runs)
// adds its base's share scaled by its measured ratio to that base. The replays, per cell times the
// report's cells, are added to
// the detector-stages report and to Task 10's check run. Nothing here is scored.
//
// An untimed controlVoltsAt run first warms up the JIT and the filter designs, so the first timed
// variant is not charged for them.
//
// Usage: bun scripts/bench-detector-elements.ts
import { join } from "node:path";
import type { DiodeLaw } from "@/compressor-sim";
import { RECTIFIER_CONFIGS } from "@/detector-elements-circuit";
import { RECTIFIER_LAWS, integratorRestVolts, type IntegratorLaw, type RectifierLaw } from "@/detector-replay";
import { REPLAY_FORMS, replayElementsFromTp66, replayIntegratorRestOnly, replayRectifierConfig } from "@/detector-replay-elements";
import { detectorRestFor } from "@/detector-rest";
import { cardStageCells, rebasedTrace, replayDrive, replayFollower } from "@/detector-stages-card";
import { loadDetectorStagesTraces, traceFor } from "@/detector-stages-traces";
import { DETECTOR_VARIANTS, REST_ONLY_CONTROLS, baseVariantOf, controlVoltsAt, type DetectorVariant } from "@/detector-variants";
import { DETECTOR_STAGES_DIR, loadFixture } from "@/fixtures";
import { lawFor, loadGainLaws } from "@/gain-law-file";

const FS = 48000;
const FREQUENCIES = [1000, 5000];
const LEVELS = [-40, -20];
const LAWS: readonly DiodeLaw[] = ["pwl", "exponential-rectifier", "exponential-all"];

/** Committed run times (s) of the reports Task 12 regenerates, at 05d061e (fingerprint 02009fe0a2ec58c4). */
const COMMITTED = { plausibility: 733, sensitivity: 7852, controlVoltage: 81, detectorStages: 93 };
/** The detector-stages report's cells: three levels × four bands. */
const STAGE_CELLS = 12;
/** The rest-only controls' integrator replays (decision 4(b)): the integrator law each rectifier law's variant steps. */
const REST_ONLY_PAIRS: readonly { law: IntegratorLaw; rectifier: RectifierLaw }[] = [
  { law: "pwl", rectifier: "pwl" },
  { law: "pwl", rectifier: "exponential-rectifier" },
  { law: "exponential", rectifier: "exponential-rectifier-and-pre" },
];

function timeVariant(v: DetectorVariant): number {
  let total = 0;
  for (const f of FREQUENCIES) {
    for (const level of LEVELS) {
      const t0 = performance.now();
      const bands = controlVoltsAt(v.options, f, level, FS);
      const s = (performance.now() - t0) / 1000;
      total += s;
      const means = bands.map((b) => b.meanVolts.toFixed(4)).join(" ");
      console.log(`  ${v.id.padEnd(52)} ${String(f).padStart(5)} Hz ${String(level).padStart(4)} dBV  ${s.toFixed(2).padStart(8)} s  (control ${means} V)`);
    }
  }
  return total;
}

function timed(run: () => void): number {
  const t0 = performance.now();
  run();
  return (performance.now() - t0) / 1000;
}

const started = performance.now();
console.log("Detector elements benchmark (decision 13): 2 s controlVoltsAt at 48 kHz, one run at a time.");
controlVoltsAt({}, 1000, -40, FS);
const times = new Map<string, number>();
for (const v of [...DETECTOR_VARIANTS, ...REST_ONLY_CONTROLS]) times.set(v.id, timeVariant(v));
const timeOf = (id: string): number => {
  const t = times.get(id);
  if (t === undefined) throw new Error(`no time for ${id}`);
  return t;
};
const bases = DETECTOR_VARIANTS.slice(0, 6);
const sumBase = bases.reduce((s, v) => s + timeOf(v.id), 0);
console.log("");
console.log("Per variant, the four runs summed, and the ratio to its base:");
for (const v of bases) console.log(`  ${v.id.padEnd(52)} ${timeOf(v.id).toFixed(2).padStart(8)} s`);
let sumNew = 0;
for (const v of DETECTOR_VARIANTS.slice(6)) {
  const base = baseVariantOf(v.id);
  sumNew += timeOf(v.id);
  console.log(`  ${v.id.padEnd(52)} ${timeOf(v.id).toFixed(2).padStart(8)} s  ratio ${(timeOf(v.id) / timeOf(base.id)).toFixed(3)}`);
}
let sumRestOnly = 0;
for (const v of REST_ONLY_CONTROLS) {
  const baseId = v.id.slice(0, -"-rest-only".length);
  sumRestOnly += timeOf(v.id);
  console.log(`  ${v.id.padEnd(52)} ${timeOf(v.id).toFixed(2).padStart(8)} s  ratio ${(timeOf(v.id) / timeOf(baseId)).toFixed(3)}`);
}

console.log("");
const REPLAY_BAND = 2;
const REPLAY_LEVEL = -40;
const traces = loadDetectorStagesTraces(join(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));
const zero = cardStageCells(loadFixture(join(DETECTOR_STAGES_DIR, "detector-stages.json"))).zeroMeans.get(REPLAY_BAND);
if (zero === undefined) throw new Error(`no zero-signal means for band ${REPLAY_BAND}`);
const trace = traceFor(traces, REPLAY_BAND, REPLAY_LEVEL);
const { a } = replayDrive(trace);
const replayBaseline = lawFor(loadGainLaws(), REPLAY_BAND).context.baselineControlV;
console.log(`Replays (Task 8), one cell: band ${REPLAY_BAND}, ${REPLAY_LEVEL} dBV, the vendored traces; each run includes its rest solve:`);
let perCell = 0;
for (const law of RECTIFIER_LAWS) {
  for (const config of RECTIFIER_CONFIGS) {
    for (const form of REPLAY_FORMS) {
      const s = timed(() => replayRectifierConfig(REPLAY_BAND, law, config, form, a));
      perCell += s;
      console.log(`  R2 ${law.padEnd(30)} ${config.padEnd(21)} ${form.padEnd(8)}  ${s.toFixed(2).padStart(7)} s`);
    }
  }
}
for (const law of LAWS) {
  const s = timed(() => {
    const rest = detectorRestFor(REPLAY_BAND, law, { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" }, replayBaseline);
    replayElementsFromTp66(REPLAY_BAND, law, rebasedTrace(trace, "preIntegrator", zero.preIntegrator, rest.volts.tp66));
  });
  perCell += s;
  console.log(`  R3 under the elements ${law.padEnd(22)}                    ${s.toFixed(2).padStart(7)} s`);
}
for (const { law, rectifier } of REST_ONLY_PAIRS) {
  const s = timed(() => replayIntegratorRestOnly(REPLAY_BAND, law, rectifier, replayFollower(trace, zero.follower, integratorRestVolts(REPLAY_BAND, law))));
  perCell += s;
  console.log(`  R3 rest-only integrator ${law.padEnd(11)} (rectifier ${rectifier})  ${s.toFixed(2).padStart(7)} s`);
}
const replays = perCell * STAGE_CELLS;
console.log(`  one cell: ${perCell.toFixed(1)} s; ${STAGE_CELLS} cells: ${replays.toFixed(0)} s`);

// Each report's twelve-variant time: committed × (Σ twelve / Σ six), i.e. each base's share scaled by its ratio.
const scale = (sumBase + sumNew) / sumBase;
const sensitivity = COMMITTED.sensitivity * scale;
const controlVoltage = COMMITTED.controlVoltage * scale;
const restOnlyInStages = COMMITTED.detectorStages * (sumRestOnly / sumBase);
const detectorStages = COMMITTED.detectorStages * scale + restOnlyInStages + replays;
const checkRun = COMMITTED.detectorStages + replays;
const total = COMMITTED.plausibility + sensitivity + controlVoltage + detectorStages + checkRun;
console.log("");
console.log(`Projection (s): Σ six bases ${sumBase.toFixed(1)}, Σ six new ${sumNew.toFixed(1)}, Σ six rest-only ${sumRestOnly.toFixed(1)}; scale (Σ twelve / Σ six) ${scale.toFixed(3)}.`);
console.log(`  plausibility (unchanged by the variants, full recompute): ${COMMITTED.plausibility}`);
console.log(`  detector sensitivity, C3 and C6, twelve variants: ${COMMITTED.sensitivity} × ${scale.toFixed(3)} = ${sensitivity.toFixed(0)}`);
console.log(`  control-voltage comparison, twelve variants: ${COMMITTED.controlVoltage} × ${scale.toFixed(3)} = ${controlVoltage.toFixed(0)}`);
console.log(`  detector-stages comparison: ${COMMITTED.detectorStages} × ${scale.toFixed(3)} + rest-only controls in (C) ${restOnlyInStages.toFixed(0)} + replays ${replays.toFixed(0)} = ${detectorStages.toFixed(0)}`);
console.log(`  Task 10's check run (six variants in (C), every replay): ${COMMITTED.detectorStages} + ${replays.toFixed(0)} = ${checkRun.toFixed(0)}`);
console.log(`  total: ${total.toFixed(0)} s (${(total / 3600).toFixed(2)} h); the gate is 4 h (14400 s).`);
console.log(`Benchmark run time ${((performance.now() - started) / 1000).toFixed(0)} s.`);

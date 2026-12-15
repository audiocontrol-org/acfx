// Sensitivity only: not scored, not adopted, not used to tune. Benchmark (the elements plan's
// decision 13, the run-time gate): the wall time of a 2 s
// controlVoltsAt run (the stock block model, 48 kHz) under every detector variant and rest-only
// control, at 1 and 5 kHz and −40 and −20 dBV, one at a time; then a proxy for the replays Task 8
// adds (the elements step alone at 64 kHz for 128000 samples, one band, per diode law,
// rectifier configuration and form, and per law driven from tp66); then the projection of the
// twelve-variant regeneration, from the committed reports' run times.
//
// Projection (decision 13): each committed report's run time is apportioned over the six base
// variants by their measured times; each new variant (and each rest-only control, where it runs)
// adds its base's share scaled by its measured ratio to that base. The replay proxy is added to
// the detector-stages report and to Task 10's check run. Nothing here is scored.
//
// An untimed controlVoltsAt run first warms up the JIT and the filter designs, so the first timed
// variant is not charged for them.
//
// Usage: bun scripts/bench-detector-elements.ts
import type { DiodeLaw } from "@/compressor-sim";
import { RECTIFIER_CONFIGS, elementsCircuit, type ElementsTopology } from "@/detector-elements-circuit";
import { elementsRestState, elementsStep } from "@/detector-elements-step";
import { detectorRestFor } from "@/detector-rest";
import { DETECTOR_VARIANTS, REST_ONLY_CONTROLS, baseVariantOf, controlVoltsAt, type DetectorVariant } from "@/detector-variants";
import { lawFor, loadGainLaws } from "@/gain-law-file";

const FS = 48000;
const FREQUENCIES = [1000, 5000];
const LEVELS = [-40, -20];
const LAWS: readonly DiodeLaw[] = ["pwl", "exponential-rectifier", "exponential-all"];

/** Committed run times (s) of the reports Task 12 regenerates, at 05d061e (fingerprint 02009fe0a2ec58c4). */
const COMMITTED = { plausibility: 733, sensitivity: 7852, controlVoltage: 81, detectorStages: 93 };
/** The detector-stages report's cells: three levels × four bands. */
const STAGE_CELLS = 12;
const REPLAY_FS = 64000;
const REPLAY_SAMPLES = 128000;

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

function timeReplay(law: DiodeLaw, topology: ElementsTopology): number {
  const band = 2;
  const baseline = lawFor(loadGainLaws(), band).context.baselineControlV;
  const c = elementsCircuit(band, law, topology, baseline);
  const t0 = performance.now();
  const rest = detectorRestFor(band, law, topology, baseline);
  let state = elementsRestState(rest);
  const h = 1 / REPLAY_FS;
  for (let n = 1; n <= REPLAY_SAMPLES; n++) {
    const w = Math.sin((2 * Math.PI * 1000 * n) / REPLAY_FS);
    const r = elementsStep(c, rest, state, topology.drive === "splitter" ? { node: "splitter", a: 1.5 * w } : { node: "tp66", volts: 0.4 * Math.abs(w) }, h);
    state = r.next;
  }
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
console.log(`Replay proxy: the elements step alone, band 2, ${REPLAY_SAMPLES} samples at ${REPLAY_FS} Hz, from its own rest (rest solve included):`);
let perCell = 0;
for (const law of LAWS) {
  for (const rectifier of RECTIFIER_CONFIGS) {
    for (const downstream of ["none", "elements"] as const) {
      const s = timeReplay(law, { rectifier, downstream, drive: "splitter" });
      perCell += s;
      console.log(`  R2 ${law.padEnd(22)} ${rectifier.padEnd(21)} ${downstream === "none" ? "isolated" : "loaded  "}  ${s.toFixed(2).padStart(7)} s`);
    }
  }
  const s = timeReplay(law, { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" });
  perCell += s;
  console.log(`  R3 ${law.padEnd(22)} from tp66                      ${s.toFixed(2).padStart(7)} s`);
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
console.log(`  detector-stages comparison: ${COMMITTED.detectorStages} × ${scale.toFixed(3)} + rest-only controls in (C) ${restOnlyInStages.toFixed(0)} + replay proxy ${replays.toFixed(0)} = ${detectorStages.toFixed(0)}`);
console.log(`  Task 10's check run (six variants in (C), every replay): ${COMMITTED.detectorStages} + ${replays.toFixed(0)} = ${checkRun.toFixed(0)}`);
console.log(`  total: ${total.toFixed(0)} s (${(total / 3600).toFixed(2)} h); the gate is 4 h (14400 s).`);
console.log(`Benchmark run time ${((performance.now() - started) / 1000).toFixed(0)} s.`);

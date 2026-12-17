// The adopted model's reference fixture for the C++ lab's equivalence tests (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 3, decision 1 as approved:
// the recommended sample). Part of scripts/cpp-reference.ts, the one addition to the frozen
// reference. Every trace is produced through the reference's own entry points:
//   - rests: detectorRest(elementsCircuit(band, "exponential-all", CARD_ELEMENTS, baseline), null);
//   - bursts: createCompressor(lawFor(loadGainLaws(), band), 48000, options), step, controlVolts,
//     lastSample;
//   - replays: elementsRestState and elementsStep with { node: "splitter", a } at h = 1/64000, the
//     card's signed splitter drive (detector-stages-card.ts replayDrive) of each
//     loadDetectorStagesTraces trace, repeated by detector-replay.ts periodic for REPLAY_SAMPLES;
//   - step: createBlockModel({ bandsOn: BANDS_ON.stock }, 48000, options), one sample per process.
// Numbers are written as JSON numbers in 17-significant-digit text (exact round trip).
import { resolve } from "node:path";
import { createBlockModel } from "@/block-sim";
import { BANDS_ON } from "@/c3-measure";
import { createCompressor, type CompressorOptions } from "@/compressor-sim";
import { BANDS, type Band } from "@/detector";
import { CARD_ELEMENTS, elementsCircuit } from "@/detector-elements-circuit";
import { elementsRestState, elementsStep, type ElementsState } from "@/detector-elements-step";
import { layoutFor } from "@/detector-elements-system";
import { periodic, REPLAY_SAMPLE_RATE_HZ, REPLAY_SAMPLES } from "@/detector-replay";
import { detectorRest, type DetectorRest } from "@/detector-rest";
import { replayDrive } from "@/detector-stages-card";
import { loadDetectorStagesTraces, traceFor } from "@/detector-stages-traces";
import { DETECTOR_VARIANTS, GAIN_CORRECTION } from "@/detector-variants";
import { column, DETECTOR_STAGES_DIR, FIXTURE_DIR, loadFixture } from "@/fixtures";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { testSineVolts } from "@/settled-run";

export const FIXTURE_FORMAT = "acfx a-type-encoder adopted-model reference";
export const ADOPTED_VARIANT_ID = "gain-corrected-exponential-all-with-elements";

/** Decision 1's sample of C3's grid: 6 of its 71 levels, 1 of its 8 frequencies per band. */
export const BURST_LEVELS_DBV: readonly number[] = [-60, -45, -30, -15, 0, 9.5];
export const BURST_FREQUENCY_HZ: Readonly<Record<Band, number>> = { 1: 40, 2: 1000, 3: 5000, 4: 15000 };
const BURST_RATE_HZ = 48000;
/** 30 ms on, then 30 ms off, at 48 kHz. */
const BURST_ON_SAMPLES = 1440;
const BURST_OFF_SAMPLES = 1440;

/** The detector-stages traces replayed: per band, zero signal (null) and the three driven levels. */
export const REPLAY_LEVELS_DBV: readonly (number | null)[] = [null, -45, -40, -30];
const REPLAY_STRIDE = 128;

const STEP_RATE_HZ = 48000;
const STEP_FREQUENCY_HZ = 1000;
const STEP_FROM_DBV = -50;
const STEP_TO_DBV = -30;
/** The level changes at 0.25 s; the run lasts 0.75 s. */
const STEP_AT_SAMPLE = 12000;
const STEP_SAMPLES = 36000;

const fail = (what: string): never => {
  throw new Error(`fixture: ${what}`);
};

/** An integer (a band, count, sample index, rate or frequency), written as a JSON integer. */
class JsonInt {
  constructor(readonly value: number) {
    if (!Number.isSafeInteger(value)) fail(`${value} is not an integer`);
  }
}
const int = (n: number): JsonInt => new JsonInt(n);

/** A JSON value whose numbers are written as 17-significant-digit text (JsonInt as an integer). */
type Json = number | JsonInt | string | boolean | null | readonly Json[] | Float64Array | { readonly [key: string]: Json };

function numberText(x: number, where: string): string {
  if (!Number.isFinite(x)) fail(`${where} is not finite (${x})`);
  const text = Object.is(x, -0) ? `-${(0).toPrecision(17)}` : x.toPrecision(17);
  if (Number(text) !== x) fail(`${where} does not round-trip through ${text}`);
  return text;
}

const isNumberArray = (v: Json): v is Float64Array | readonly number[] =>
  v instanceof Float64Array || (Array.isArray(v) && v.length > 0 && v.every((x) => typeof x === "number"));

/** Serialises with two-space indent; a number array is written eight numbers to a line. */
export function jsonText(v: Json, where: string = "(root)", indent: string = ""): string {
  if (typeof v === "number") return numberText(v, where);
  if (v instanceof JsonInt) return String(v.value);
  if (typeof v === "string" || typeof v === "boolean" || v === null) return JSON.stringify(v);
  const inner = `${indent}  `;
  if (isNumberArray(v)) {
    const texts = Array.from(v, (x, i) => numberText(x, `${where}[${i}]`));
    const lines: string[] = [];
    for (let i = 0; i < texts.length; i += 8) lines.push(inner + texts.slice(i, i + 8).join(","));
    return `[\n${lines.join(",\n")}\n${indent}]`;
  }
  if (v instanceof Float64Array) return "[]";
  if (Array.isArray(v)) {
    const items: readonly Json[] = v;
    if (items.length === 0) return "[]";
    return `[\n${items.map((x, i) => inner + jsonText(x, `${where}[${i}]`, inner)).join(",\n")}\n${indent}]`;
  }
  const entries = Object.entries(v);
  if (entries.length === 0) return "{}";
  return `{\n${entries.map(([k, x]) => `${inner}${JSON.stringify(k)}: ${jsonText(x, `${where}.${k}`, inner)}`).join(",\n")}\n${indent}}`;
}

/** The adopted variant's options, read by id and asserted to be the adopted model's. */
export function adoptedOptions(): CompressorOptions {
  const variant = DETECTOR_VARIANTS.find((v) => v.id === ADOPTED_VARIANT_ID);
  if (variant === undefined) return fail(`no detector variant ${ADOPTED_VARIANT_ID}`);
  const o = variant.options;
  const keys = Object.keys(o).sort().join(",");
  if (keys !== "detectorElements,detectorGainScale,diodeLaw" || o.detectorGainScale !== GAIN_CORRECTION || o.diodeLaw !== "exponential-all" || o.detectorElements !== "card") {
    fail(`${ADOPTED_VARIANT_ID}'s options ${JSON.stringify(o)} are not { detectorGainScale: GAIN_CORRECTION, diodeLaw: "exponential-all", detectorElements: "card" }`);
  }
  return o;
}

/** The options object read by id, written field by field in its own order. */
function optionsJson(o: CompressorOptions): Json {
  const out: Record<string, Json> = {};
  for (const [k, v] of Object.entries(o)) {
    if (typeof v !== "number" && typeof v !== "string") return fail(`option ${k} is neither a number nor a string`);
    out[k] = v;
  }
  return out;
}

/** The burst levels and frequencies are points of C3's own grid. */
function checkC3Grid(): void {
  const c3 = loadFixture(resolve(FIXTURE_DIR, "C3.json"));
  const stock = c3.series.filter((s) => s.variant === "stock");
  for (const band of BANDS) {
    const hz = BURST_FREQUENCY_HZ[band];
    const series = stock.find((s) => s.coordinates.frequencyHz === hz);
    if (series === undefined) return fail(`C3 has no stock series at ${hz} Hz`);
    const levels = column(series, "inputDbv");
    for (const l of BURST_LEVELS_DBV) if (!levels.includes(l)) fail(`C3's ${hz} Hz series has no level ${l} dBV`);
  }
}

const baselineOf = (band: Band): number => lawFor(loadGainLaws(), band).context.baselineControlV;
const circuitOf = (band: Band): ReturnType<typeof elementsCircuit> => elementsCircuit(band, "exponential-all", CARD_ELEMENTS, baselineOf(band));

const known = (v: number | null, what: string): number => (v === null ? fail(`${what} is absent`) : v);

/** Names of the rest solution's unknowns, in the reference's order (layoutFor). */
function unknownNames(band: Band): string[] {
  const layout = layoutFor(circuitOf(band));
  const names: string[] = Array.from({ length: layout.size }, () => "");
  const place = (rec: Readonly<Record<string, number | null>>): void => {
    for (const [name, i] of Object.entries(rec)) if (i !== null) names[i] = name;
  };
  place(layout.node);
  place(layout.junction);
  if (names.some((n) => n === "")) fail(`band ${band}: an unknown has no name`);
  return names;
}

function restEntry(band: Band): Json {
  const r: DetectorRest = detectorRest(circuitOf(band), null);
  const where = `band ${band} rest`;
  const drops = r.anodeDrops ?? fail(`${where}: no anode drops`);
  return {
    band: int(band),
    volts: {
      anode1: known(r.volts.anode1, `${where} anode1`), anode2: known(r.volts.anode2, `${where} anode2`), tp67: known(r.volts.tp67, `${where} tp67`),
      tp66: r.volts.tp66, tp65: known(r.volts.tp65, `${where} tp65`), line: known(r.volts.line, `${where} line`),
    },
    d0: known(r.d0, `${where} d0`),
    iE0: known(r.iE0, `${where} iE0`),
    iB0: known(r.iB0, `${where} iB0`),
    vbe0: known(r.vbe0, `${where} vbe0`),
    anodeDrops: { anode1: drops.anode1, anode2: drops.anode2 },
    currents: { ...r.currents },
    maxResidualA: r.maxResidualA,
    unknowns: unknownNames(band),
    x: r.x,
  };
}

function burstEntry(band: Band, levelDbv: number, options: CompressorOptions): Json {
  const hz = BURST_FREQUENCY_HZ[band];
  const n = BURST_ON_SAMPLES + BURST_OFF_SAMPLES;
  const x = new Float64Array(n);
  x.set(testSineVolts(levelDbv, hz, BURST_RATE_HZ, 0, BURST_ON_SAMPLES));
  const comp = createCompressor(lawFor(loadGainLaws(), band), BURST_RATE_HZ, options);
  const out = { y: new Float64Array(n), controlVolts: new Float64Array(n), tp67: new Float64Array(n), tp66: new Float64Array(n), tp65: new Float64Array(n), line: new Float64Array(n) };
  for (let i = 0; i < n; i++) {
    out.y[i] = comp.step(x[i] ?? fail("burst input"));
    out.controlVolts[i] = comp.controlVolts();
    const s = comp.lastSample();
    out.tp67[i] = s.tp67;
    out.tp66[i] = s.tp66;
    out.tp65[i] = s.tp65;
    out.line[i] = s.line;
  }
  return { band: int(band), frequencyHz: int(hz), levelDbv, peakVolts: Math.SQRT2 * 10 ** (levelDbv / 20), x, ...out };
}

function replayEntry(band: Band, inputDbv: number | null, traces: ReturnType<typeof loadDetectorStagesTraces>): Json {
  const a = replayDrive(traceFor(traces, band, inputDbv)).a;
  const c = circuitOf(band);
  const rest = detectorRest(c, null);
  const windowSamples = 2 * a.length;
  const windowStart = REPLAY_SAMPLES - windowSamples;
  if (REPLAY_SAMPLES % REPLAY_STRIDE !== 0) fail("the replay length is not whole strides");
  const strided = REPLAY_SAMPLES / REPLAY_STRIDE;
  const nodes = ["tp67", "tp66", "tp65", "line"] as const;
  const window = { tp67: new Float64Array(windowSamples), tp66: new Float64Array(windowSamples), tp65: new Float64Array(windowSamples), line: new Float64Array(windowSamples) };
  const every = { tp67: new Float64Array(strided), tp66: new Float64Array(strided), tp65: new Float64Array(strided), line: new Float64Array(strided) };
  const where = `band ${band} replay ${inputDbv ?? "zero signal"}`;
  let state: ElementsState = elementsRestState(rest);
  for (let n = 0; n < REPLAY_SAMPLES; n++) {
    const r = elementsStep(c, rest, state, { node: "splitter", a: periodic(a, n) }, 1 / REPLAY_SAMPLE_RATE_HZ);
    state = r.next;
    const v = { tp67: known(r.tp67, `${where} tp67`), tp66: r.tp66, tp65: known(r.tp65, `${where} tp65`), line: known(r.line, `${where} line`) };
    for (const node of nodes) {
      if (n >= windowStart) window[node][n - windowStart] = v[node];
      if (n % REPLAY_STRIDE === REPLAY_STRIDE - 1) every[node][(n - (REPLAY_STRIDE - 1)) / REPLAY_STRIDE] = v[node];
    }
  }
  return { band: int(band), inputDbv, windowStart: int(windowStart), drive: a, window, strided: every };
}

function stepEntry(options: CompressorOptions): Json {
  const pin10 = new Float64Array(STEP_SAMPLES);
  pin10.set(testSineVolts(STEP_FROM_DBV, STEP_FREQUENCY_HZ, STEP_RATE_HZ, 0, STEP_AT_SAMPLE));
  pin10.set(testSineVolts(STEP_TO_DBV, STEP_FREQUENCY_HZ, STEP_RATE_HZ, STEP_AT_SAMPLE, STEP_SAMPLES), STEP_AT_SAMPLE);
  const model = createBlockModel({ bandsOn: BANDS_ON.stock }, STEP_RATE_HZ, options);
  if (model.compressors.length !== 4 || model.compressors.some((c, i) => c.band !== i + 1)) fail("the stock block model's compressors are not bands 1-4 in order");
  const out = { tp33: new Float64Array(STEP_SAMPLES), pin8: new Float64Array(STEP_SAMPLES), pin4: new Float64Array(STEP_SAMPLES) };
  const control = BANDS.map(() => new Float64Array(STEP_SAMPLES));
  const one = new Float64Array(1);
  for (let i = 0; i < STEP_SAMPLES; i++) {
    one[0] = pin10[i] ?? fail("step input");
    const taps = model.process(one);
    out.tp33[i] = taps.tp33[0] ?? fail("tp33");
    out.pin8[i] = taps.pin8[0] ?? fail("pin8");
    out.pin4[i] = taps.pin4[0] ?? fail("pin4");
    model.compressors.forEach((c, k) => {
      const cv = control[k] ?? fail("control");
      cv[i] = c.controlVolts();
    });
  }
  return {
    sampleRateHz: int(STEP_RATE_HZ), bandsOn: [...BANDS_ON.stock], frequencyHz: int(STEP_FREQUENCY_HZ), fromDbv: STEP_FROM_DBV, toDbv: STEP_TO_DBV,
    stepAtSample: int(STEP_AT_SAMPLE), samples: int(STEP_SAMPLES), pin10, ...out, controlVolts: control,
  };
}

export interface FixtureStamps {
  modelFingerprint: string;
  generatorSha256: string;
  coefficientSha256: string;
  cardValuesSha256: string;
  gainLawFitSha256: string;
}

/** The fixture's JSON text. */
export function fixtureJson(stamps: FixtureStamps, progress: (what: string) => void): string {
  const options = adoptedOptions();
  checkC3Grid();
  progress("rests");
  const rests = BANDS.map(restEntry);
  progress("bursts");
  const bursts = BANDS.flatMap((band) => BURST_LEVELS_DBV.map((l) => burstEntry(band, l, options)));
  progress("replays");
  const traces = loadDetectorStagesTraces(resolve(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));
  const replays = BANDS.flatMap((band) => REPLAY_LEVELS_DBV.map((l) => replayEntry(band, l, traces)));
  progress("step");
  const step = stepEntry(options);
  const doc: Json = {
    format: FIXTURE_FORMAT,
    stamps: { ...stamps },
    variant: ADOPTED_VARIANT_ID,
    options: optionsJson(options),
    rests,
    bursts: { sampleRateHz: int(BURST_RATE_HZ), onSamples: int(BURST_ON_SAMPLES), offSamples: int(BURST_OFF_SAMPLES), traces: bursts },
    replays: {
      sampleRateHz: int(REPLAY_SAMPLE_RATE_HZ), samples: int(REPLAY_SAMPLES), strideSamples: int(REPLAY_STRIDE),
      stridedFirstSample: int(REPLAY_STRIDE - 1), traces: replays,
    },
    step,
  };
  return `${jsonText(doc)}\n`;
}

/** The fixture's README: what it holds, the narrowing, the command and the stamps. */
export function fixtureReadme(stamps: FixtureStamps): string {
  const levels = BURST_LEVELS_DBV.map((l) => `${l > 0 ? "+" : ""}${l}`).join(", ");
  const freqs = BANDS.map((b) => `band ${b}: ${BURST_FREQUENCY_HZ[b]} Hz`).join("; ");
  return [
    "# Adopted-model reference fixture",
    "",
    "Generated: regenerate, never edit.",
    "",
    "`adopted-model-reference.json` holds the frozen TypeScript reference's outputs for the adopted model,",
    `\`${ADOPTED_VARIANT_ID}\`, for the C++ lab's equivalence tests (plan`,
    "`docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md`, Tasks 3 and 14; design",
    "`docs/superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md` §3.2).",
    "",
    "## Command",
    "",
    "From `tools/a-type-encoder-research`: `bun scripts/cpp-reference.ts --write fixture` writes it and this README;",
    "`bun scripts/cpp-reference.ts --check fixture` regenerates both in memory and compares them byte for byte.",
    "The headers must be current first (`--write headers`): the fixture's stamps must equal theirs.",
    "",
    "## Contents",
    "",
    "Every number is a JSON number in 17-significant-digit text (an exact round trip). Every node voltage of",
    "a detector trace is relative to its own solved rest (the reference's frame).",
    "",
    "- `stamps`: the five stamps the generated headers carry (below). `options`: the adopted variant's options,",
    "  read from `DETECTOR_VARIANTS` by id.",
    "- `rests`, per band: `detectorRest(elementsCircuit(band, \"exponential-all\", CARD_ELEMENTS, baselineControlV), null)`:",
    "  absolute node volts, d0, I_E0, I_B0, Vbe0, the anode drops, the branch currents, the largest KCL residual, and",
    "  the 13-unknown solution `x` with its unknowns' names in order.",
    "- `bursts`: each band's compressor alone at 48 kHz (`createCompressor`), from rest, on its stimulus node: a sine",
    "  on the test scale (peak √2·10^(L/20) V, `testSineVolts`) for 30 ms (1440 samples), then 30 ms (1440 samples)",
    "  of zero. Every sample of the input `x`, the output `y`, `controlVolts` and the four detector nodes",
    "  (tp67, tp66, tp65, line, from `lastSample`). `controlVolts` is absolute: baselineControlV + line.",
    `  Levels (dBV): ${levels}. Frequencies: ${freqs}.`,
    "- `replays`: the detector alone, open loop at 64 kHz from its own rest (`elementsRestState`, `elementsStep`),",
    "  driven by the card's signed splitter drive a (`replayDrive`) of each detector-stages trace (four bands × zero",
    "  signal, −45, −40 and −30 dBV), repeated (`periodic`) for 2 s (128000 samples). `drive` is a (1280 samples, one",
    "  period); `window` is every sample of tp67, tp66, tp65 and the line over the last two periods (from",
    "  `windowStart`, sample 125440, to 127999); `strided` is every 128th sample over the run (samples 127, 255, ..., 127999).",
    "  The drive rule: step n, counted from 0, takes drive[n mod 1280] as a, at h = 1/64000 s.",
    "  The four zero-signal replays have the line exactly 0.0 at every recorded sample: their drive is about 1e-8 V,",
    "  below the resolution of a node near 3 V in the relative frame.",
    "- `step`: the whole encoder, stock, at 48 kHz (`createBlockModel`, one sample per `process`), 1 kHz on pin 10",
    "  at −50 dBV, stepping to −30 dBV at 0.25 s (sample 12000), 0.75 s (36000 samples) in all. Every sample of",
    "  the input `pin10`, tp33, pin 8, pin 4 and the four control voltages. The taps are absolute signal volts",
    "  (0 at rest, as the block model gives them); the control voltages are absolute (baselineControlV + line).",
    "",
    "Counts, sample indices, bands, rates and frequencies are JSON integers; every other number is a double.",
    "",
    "`line-response.json` (cpp-reference-line-response.ts) is a second, small check fixture: for every line",
    "configuration (all 16, in table order) at 48 and 176.4 kHz, at 20, 200, 1000, 5000 and 15000 Hz, the line",
    "node's phasor `[re, im]` for a unit phasor on each band input (`responses[frequency][band]`), from the block",
    "model's netlist (`lineNetlist`) through `acSolve` at the bilinear-warped frequency (fs/π)·tan(π·f/fs). Its",
    "rates and frequencies are written as doubles.",
    "",
    "## The narrowing (decision 1, as the operator approved it)",
    "",
    "The design asks for sine bursts per band at the C3 levels. This fixture takes 6 of C3's 71 levels and 1 of its",
    "8 frequencies per band, as listed above. The alternatives were all 71 levels (about 140 MB at one frequency),",
    "all 8 frequencies at the 6 levels (about 50 MB), or a binary format.",
    "",
    "Operator, 2026-12-16: the fixture is 22.35 MB — bursts 10.4, replays 5.2, step 6.7 — accepted as is (plain",
    "JSON); the 12 MB estimate counted only the bursts.",
    "",
    "## Stamps",
    "",
    `- model fingerprint: \`${stamps.modelFingerprint}\``,
    `- generator scripts (sha256 over scripts/cpp-reference*.ts, in name order): \`${stamps.generatorSha256}\``,
    `- generated coefficients (sha256, as the headers define it): \`${stamps.coefficientSha256}\``,
    `- card-values.json (sha256): \`${stamps.cardValuesSha256}\``,
    `- gain-law-fit.json (sha256): \`${stamps.gainLawFitSha256}\``,
    "",
  ].join("\n");
}

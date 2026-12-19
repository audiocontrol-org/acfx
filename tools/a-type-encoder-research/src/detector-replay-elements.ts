// Sensitivity only: not scored, not adopted, not used to tune. Open-loop replays of the detector
// elements circuit (detector-elements-circuit.ts), driven by the card's own input to a stage (the
// elements plan docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md, Task 8;
// design 2026-12-14-a-type-encoder-detector-omissions-design.md §3.3, §6, §10):
//   - R2 under the rectifier configurations (decisions 6, 8): the card's signed splitter drive a
//     into each configuration, in two forms: "isolated" (tp66 loaded by Rn37/Cn10 alone, Qn09
//     absent) and "loaded" (Qn09 with its base current, the integrator with the law's diodes and
//     the leak);
//   - R3 under the elements (decision 10): the card's pre-integrator trace, rebased onto the
//     model's solved absolute tp66 rest, imposed on tp66 as an ideal source, into Qn09, the
//     integrator and the leak. tp66 being ideal, Qn09's base current reaches nothing modelled:
//     R3 tests the follower's Vbe law and the leak, not the base-current omission;
//   - under decision 4(b), R3's existing integrator replay with the rest-only control's eb
//     (replayIntegratorRestOnly): the classic integrator with eb = theveninEb − T_rest.
//     Under the PWL integrator with the exponential-rectifier law it runs in the PWL frame (rest
//     restLevel), as replayIntegrator does (detector-replay.ts), while the compressor's control
//     runs in the exponential frame (rest 0). The two agree while Qn09 conducts, because eb enters
//     only the cut-off check, and differ by restLevel once it is cut off: qn09CutOffSamples shows
//     when that matters.
//
// Each replay runs as detector-replay.ts's do: 2 s at 64 kHz (REPLAY_SAMPLES at
// REPLAY_SAMPLE_RATE_HZ), the card's trace repeated periodically (checkInput, periodic), from the
// topology's own solved rest (detectorRestFor), reading the last REPLAY_WINDOW_SAMPLES window and
// the one before (Windows). Every elements reading is a rise: the model's mean less that
// topology's own solved rest (the step's frame, each node relative to its own rest). Each sample
// is elementsStep, checked (its KCL and capacitor residual limits) on every sample.
//
// The diode laws: a RectifierLaw stands for the variant detector-replay.ts's header names
// (diodeLawOf), and the elements circuit takes that variant's diode laws, so the loaded form's
// integrator diodes follow the law (the elements plan's base-variant law mapping). Under the
// exponential laws the single source is the two-diode circuit (decision 6), as elementsCircuit
// builds it.
//
// Omitted: as detector-elements-circuit.ts states (the splitter's source resistance, Cn07, Cn06's
// return through Qn06's emitter, and the Qn09 parameters qn09.ts lists).
import type { DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { elementsCircuit, type ElementsTopology, type RectifierConfig } from "@/detector-elements-circuit";
import { elementsRestState, elementsStep, type ElementsState } from "@/detector-elements-step";
import { exponentialCircuit, exponentialRectifier, exponentialRestState } from "@/detector-exp";
import { placedCircuit } from "@/detector-model";
import {
  checkInput, integratorStepFor, periodic, REPLAY_SAMPLE_RATE_HZ, REPLAY_SAMPLES, REPLAY_WINDOW_SAMPLES, Windows,
  type IntegratorLaw, type RectifierLaw, type ReplayWindow,
} from "@/detector-replay";
import { detectorRestFor, type DetectorRest } from "@/detector-rest";
import { restLevel, restState, type DetectorCircuit, type DetectorState } from "@/detector-step";
import { lawFor, loadGainLaws } from "@/gain-law-file";

export type ReplayForm = "isolated" | "loaded";
export const REPLAY_FORMS: readonly ReplayForm[] = ["isolated", "loaded"];

const H = 1 / REPLAY_SAMPLE_RATE_HZ;

/** The variant's diode law a RectifierLaw stands for (detector-replay.ts's header). */
export function diodeLawOf(law: RectifierLaw): DiodeLaw {
  switch (law) {
    case "pwl":
      return "pwl";
    case "exponential-rectifier":
      return "exponential-rectifier";
    case "exponential-rectifier-and-pre":
      return "exponential-all";
  }
}

function baselineOf(band: Band): number {
  return lawFor(loadGainLaws(), band).context.baselineControlV;
}

function need(v: number | null, name: string, where: string): number {
  if (v === null) throw new Error(`${where}: the step gives no ${name}`);
  return v;
}

/** One replay of a configuration: tp67 and tp66 rises, each anode's mean drop below 3.8 V (configuration 3), the rest. */
export interface RectifierConfigReplay {
  tp67: ReplayWindow;
  tp66: ReplayWindow;
  /** Null outside configuration 3, as DetectorRest.anodeDrops (configuration 2's anodes are ideal sources, configuration 1 has none). */
  anodeDrops: { anode1: number; anode2: number } | null;
  rest: DetectorRest;
}

/**
 * R2 under the configurations (decisions 6, 8): the card's signed splitter drive a, periodic, into
 * the configuration in the form, from its own solved rest. tp67 and tp66 over the last window as
 * rises, and under configuration 3 each anode's mean drop below the 3.8 V rail over that window.
 */
export function replayRectifierConfig(band: Band, law: RectifierLaw, config: RectifierConfig, form: ReplayForm, a: Float64Array): RectifierConfigReplay {
  const where = `replayRectifierConfig band ${band} ${law} ${config} ${form}`;
  checkInput(a, where);
  const topology: ElementsTopology = { rectifier: config, downstream: form === "isolated" ? "none" : "elements", drive: "splitter" };
  const diodeLaw = diodeLawOf(law);
  const baseline = baselineOf(band);
  const c = elementsCircuit(band, diodeLaw, topology, baseline);
  const rest = detectorRestFor(band, diodeLaw, topology, baseline);
  const anodes = rest.volts.anode1 !== null && rest.volts.anode2 !== null ? { anode1: rest.volts.anode1, anode2: rest.volts.anode2 } : null;
  const tp67 = new Windows();
  const tp66 = new Windows();
  const drop1 = new Windows();
  const drop2 = new Windows();
  let state: ElementsState = elementsRestState(rest);
  for (let n = 0; n < REPLAY_SAMPLES; n++) {
    const r = elementsStep(c, rest, state, { node: "splitter", a: periodic(a, n) }, H);
    state = r.next;
    tp67.add(n, need(r.tp67, "tp67", where));
    tp66.add(n, r.tp66);
    if (anodes !== null) {
      drop1.add(n, c.rail38 - (anodes.anode1 + need(r.anode1, "anode1", where)));
      drop2.add(n, c.rail38 - (anodes.anode2 + need(r.anode2, "anode2", where)));
    }
  }
  return {
    tp67: tp67.read(0),
    tp66: tp66.read(0),
    anodeDrops: anodes === null ? null : { anode1: drop1.read(0).meanVolts, anode2: drop2.read(0).meanVolts },
    rest,
  };
}

/** One replay of the elements from tp66: tp65, line and tp66 rises, Qn09's cut-off count, the rest. */
export interface ElementsFromTp66Replay {
  tp65: ReplayWindow;
  line: ReplayWindow;
  tp66: ReplayWindow;
  /** Samples of the whole run in which Qn09 is cut off (its Vbe at or below 0, decision 5). */
  qn09CutOffSamples: number;
  rest: DetectorRest;
}

/**
 * R3 under the elements (decision 10): tp66, already rebased onto the model's absolute tp66 rest
 * (rebasedTrace), imposed periodically; the drive given to the step is its departure from that
 * rest. tp65, the line and tp66 over the last window as rises.
 */
export function replayElementsFromTp66(band: Band, law: DiodeLaw, tp66: Float64Array): ElementsFromTp66Replay {
  const where = `replayElementsFromTp66 band ${band} ${law}`;
  checkInput(tp66, where);
  const topology: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" };
  const baseline = baselineOf(band);
  const c = elementsCircuit(band, law, topology, baseline);
  const rest = detectorRestFor(band, law, topology, baseline);
  const tp66Rest = rest.volts.tp66;
  const tp65 = new Windows();
  const line = new Windows();
  const q = new Windows();
  let qn09CutOffSamples = 0;
  let state: ElementsState = elementsRestState(rest);
  for (let n = 0; n < REPLAY_SAMPLES; n++) {
    const r = elementsStep(c, rest, state, { node: "tp66", volts: periodic(tp66, n) - tp66Rest }, H);
    state = r.next;
    if (r.qn09Active === null) throw new Error(`${where}: the step gives no Qn09 state`);
    if (!r.qn09Active) qn09CutOffSamples++;
    tp65.add(n, need(r.tp65, "tp65", where));
    line.add(n, need(r.line, "line", where));
    q.add(n, r.tp66);
  }
  return { tp65: tp65.read(0), line: line.read(0), tp66: q.read(0), qn09CutOffSamples, rest };
}

/** The integrator law each rectifier law's variant steps (detector-replay.ts's header). */
export function integratorLawOf(law: RectifierLaw): IntegratorLaw {
  return law === "exponential-rectifier-and-pre" ? "exponential" : "pwl";
}

/**
 * Under decision 4(b): replayIntegrator's loop over the integrator law's circuit, with eb placed by
 * the solved rest, eb = theveninEb − T_rest, T_rest the CARD_ELEMENTS rest's absolute tp65 for the
 * band and diodeLawOf(rectifierLaw) (placedCircuit "solved", as the rest-only control). The
 * follower is rebased onto integratorRestVolts(band, law), as for replayIntegrator; the frame's
 * rest is unchanged by eb (restLevel for PWL, 0 for the exponential law). A rectifier law whose
 * variant does not step this integrator law has no rest-only control, and is refused.
 */
export function replayIntegratorRestOnly(
  band: Band, law: IntegratorLaw, rectifierLaw: RectifierLaw, follower: Float64Array,
): { line: ReplayWindow; lineMinVolts: number; lineMaxVolts: number; qn09CutOffSamples: number; lineWindowVolts: Float64Array } {
  const where = `replayIntegratorRestOnly band ${band} ${law} (rectifier ${rectifierLaw})`;
  if (integratorLawOf(rectifierLaw) !== law) {
    throw new Error(`${where}: the ${rectifierLaw} variant steps the ${integratorLawOf(rectifierLaw)} integrator, not ${law}; no rest-only control pairs them`);
  }
  checkInput(follower, where);
  const placed = placedCircuit(band, baselineOf(band), diodeLawOf(rectifierLaw), "solved");
  const circuit: DetectorCircuit = law === "pwl" ? placed : exponentialCircuit(placed, exponentialRectifier(band));
  const rest = law === "pwl" ? restLevel(circuit) : 0;
  let state: DetectorState = law === "pwl" ? restState(circuit) : exponentialRestState();
  const lineStep = integratorStepFor(law, circuit);
  const line = new Windows();
  const lineWindowVolts = new Float64Array(REPLAY_WINDOW_SAMPLES);
  const windowStart = REPLAY_SAMPLES - REPLAY_WINDOW_SAMPLES;
  let qn09CutOffSamples = 0;
  for (let n = 0; n < REPLAY_SAMPLES; n++) {
    const tp66 = periodic(follower, n);
    const { r, cutOff } = lineStep(state, tp66);
    if (cutOff) qn09CutOffSamples++;
    state = { v10: state.v10, i10: state.i10, tp66, line: r.line, i06: r.i06 };
    line.add(n, r.line);
    if (n >= windowStart) lineWindowVolts[n - windowStart] = r.line - rest;
  }
  return { line: line.read(rest), lineMinVolts: line.min - rest, lineMaxVolts: line.max - rest, qn09CutOffSamples, lineWindowVolts };
}

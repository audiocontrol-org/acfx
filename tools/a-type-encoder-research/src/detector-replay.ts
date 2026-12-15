// Open-loop replay of the detector's stages, driven by the card's own input to each stage (plan
// docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md, decision 3, R1-R3).
//
// Each replay runs the model's own step functions, built exactly as createCompressor
// (compressor-sim.ts) builds them for the law, from the law's rest, for 2 s at 64 kHz
// (h = 1/64000, 128000 samples), the card's 20-cycle trace (64 points per cycle) repeated
// periodically. It reads the last 100 cycles (6400 samples, the fixture's window) and the 100
// before. Every reading is relative to the stage's model rest (a rise): restLevel for the PWL
// law, 0 for the exponential laws (Review Focus 2).
//
// The laws, against DETECTOR_VARIANTS (detector-variants.ts):
//   RectifierLaw "pwl": block-model, gain-corrected (PWL rectifier and PWL Dn04-Dn05);
//     "exponential-rectifier": exponential-rectifier, gain-corrected-exponential-rectifier
//     (exponential rectifier, PWL Dn04-Dn05);
//     "exponential-rectifier-and-pre": exponential-all, gain-corrected-exponential-all
//     (exponential rectifier and the exponential 1N914 pre-integrator pair).
//   IntegratorLaw "pwl": block-model, gain-corrected (the PWL integrator in the PWL frame, rest
//     restLevel). It equals the exponential-rectifier variants' integrator while Qn09 conducts:
//     those step the same PWL integrator in the exponential frame (rest 0), and the two frames
//     differ only in where Rn38 ∥ Rn39's Thevenin voltage eb sits relative to the rest (by
//     restLevel, about 0.1-0.3 mV), which enters only when Qn09 is cut off. replayIntegrator
//     reports qn09CutOffSamples so that any cut-off is visible;
//     "exponential": exponential-all, gain-corrected-exponential-all (exponential integrator
//     diodes, rest 0).
// The amplifier gain scale (the gain-corrected variants) acts before the rectifier and is no part
// of a stage replay: R1 compares it as modelGainDb.
import { amplifierGain, type Band } from "@/detector";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState } from "@/detector-exp";
import { diodePair, exponentialIntegratorStep, exponentialPreNetwork, integratorDiodes } from "@/detector-exp-network";
import {
  detectorCircuit,
  integratorStep,
  preIntegratorStep,
  restLevel,
  restState,
  type DetectorCircuit,
  type DetectorState,
  type IntegratorResult,
  type PreIntegratorResult,
} from "@/detector-step";
import { lawFor, loadGainLaws } from "@/gain-law-file";

export type RectifierLaw = "pwl" | "exponential-rectifier" | "exponential-rectifier-and-pre";
export type IntegratorLaw = "pwl" | "exponential";
export const RECTIFIER_LAWS: readonly RectifierLaw[] = ["pwl", "exponential-rectifier", "exponential-rectifier-and-pre"];
export const INTEGRATOR_LAWS: readonly IntegratorLaw[] = ["pwl", "exponential"];

export const REPLAY_SAMPLE_RATE_HZ = 64000;
/** 2 s at 64 kHz. */
export const REPLAY_SAMPLES = 128000;
/** 100 cycles of 64 points: the fixture's window. */
export const REPLAY_WINDOW_SAMPLES = 6400;
const POINTS_PER_CYCLE = 64;
const H = 1 / REPLAY_SAMPLE_RATE_HZ;

/** A replayed node over the last window, relative to the stage's model rest (a rise). */
export interface ReplayWindow {
  meanVolts: number;
  /** The last window's mean less the previous window's. */
  lastWindowChangeVolts: number;
}

function pwlCircuitFor(band: Band): DetectorCircuit {
  return detectorCircuit(band, lawFor(loadGainLaws(), band).context.baselineControlV);
}

/** The circuit and rest state the law's compressor starts from (createCompressor). */
function frame(band: Band, exponential: boolean): { circuit: DetectorCircuit; rest: number; state: DetectorState } {
  const pwl = pwlCircuitFor(band);
  if (!exponential) return { circuit: pwl, rest: restLevel(pwl), state: restState(pwl) };
  return { circuit: exponentialCircuit(pwl, exponentialRectifier(band)), rest: 0, state: exponentialRestState() };
}

/** The rectifier and pre-integrator's model rest under the law (volts, the model's frame). */
export function rectifierRestVolts(band: Band, law: RectifierLaw): number {
  return frame(band, law !== "pwl").rest;
}

/** The integrator's model rest under the law: what the card's follower is rebased onto (replayFollower). */
export function integratorRestVolts(band: Band, law: IntegratorLaw): number {
  return frame(band, law !== "pwl").rest;
}

/** Refuses an input that is not whole 64-point cycles dividing the window (so each window holds whole repeats). */
export function checkInput(x: Float64Array, what: string): void {
  const n = x.length;
  if (n === 0 || n % POINTS_PER_CYCLE !== 0 || REPLAY_WINDOW_SAMPLES % n !== 0) {
    throw new Error(
      `${what}: input has ${n} samples; it must be whole ${POINTS_PER_CYCLE}-point cycles dividing the ${REPLAY_WINDOW_SAMPLES}-sample window (the traces' 1280)`,
    );
  }
  for (let i = 0; i < n; i++) if (!Number.isFinite(x[i])) throw new Error(`${what}: input sample ${i} is not finite`);
}

/** Sample n of the input repeated periodically (length already checked). */
export function periodic(x: Float64Array, n: number): number {
  const v = x[n % x.length];
  if (v === undefined) throw new Error(`replay: no input sample ${n % x.length}`);
  return v;
}

/** Window sums for one node: the last window and the one before. */
export class Windows {
  last = 0;
  previous = 0;
  min = Number.POSITIVE_INFINITY;
  max = Number.NEGATIVE_INFINITY;
  add(n: number, v: number): void {
    if (n >= REPLAY_SAMPLES - REPLAY_WINDOW_SAMPLES) {
      this.last += v;
      this.min = Math.min(this.min, v);
      this.max = Math.max(this.max, v);
    } else if (n >= REPLAY_SAMPLES - 2 * REPLAY_WINDOW_SAMPLES) {
      this.previous += v;
    }
  }
  read(rest: number): ReplayWindow {
    const last = this.last / REPLAY_WINDOW_SAMPLES;
    const previous = this.previous / REPLAY_WINDOW_SAMPLES;
    return { meanVolts: last - rest, lastWindowChangeVolts: last - previous };
  }
}

/**
 * Decision 3, R2: the rectifier and pre-integrator under the law, driven by s = |a| (a the card's
 * splitter drive, replayDrive), from the law's rest. tp67 and tp66 over the last 100 cycles.
 */
export function replayRectifier(band: Band, law: RectifierLaw, a: Float64Array): { tp67: ReplayWindow; tp66: ReplayWindow } {
  checkInput(a, `replayRectifier band ${band} ${law}`);
  const f = frame(band, law !== "pwl");
  const circuit = f.circuit;
  let state = f.state;
  const preStep = rectifierStep(band, law, circuit);
  const tp67 = new Windows();
  const tp66 = new Windows();
  for (let n = 0; n < REPLAY_SAMPLES; n++) {
    const r = preStep(state, Math.abs(periodic(a, n)));
    // As createCompressor's step(): Cn10 and tp66 move; the line is not stepped here and stays at rest.
    state = { v10: r.v10, i10: r.i10, tp66: r.tp66, line: state.line, i06: state.i06 };
    tp67.add(n, r.tp67);
    tp66.add(n, r.tp66);
  }
  return { tp67: tp67.read(f.rest), tp66: tp66.read(f.rest) };
}

/** The law's pre-integrator step, as createCompressor's preStep. */
function rectifierStep(band: Band, law: RectifierLaw, circuit: DetectorCircuit): (state: DetectorState, s: number) => PreIntegratorResult {
  if (law === "pwl") return (state, s) => preIntegratorStep(circuit, state, s, H);
  const exponential = exponentialRectifier(band);
  if (law === "exponential-rectifier") return (state, s) => exponentialPreIntegratorStep(circuit, exponential, state, s, H);
  const preNetwork = exponentialPreNetwork(diodePair("1N914", "1N914"));
  return (state, s) => exponentialPreIntegratorStep(circuit, exponential, state, s, H, preNetwork);
}

/** The law's integrator step, as createCompressor's lineStep. */
export function integratorStepFor(law: IntegratorLaw, circuit: DetectorCircuit): (state: DetectorState, tp66: number) => { r: IntegratorResult; cutOff: boolean } {
  if (law === "pwl") {
    return (state, tp66) => {
      const r = integratorStep(circuit, state, tp66, H);
      // integratorStep returns tp65 = tp66 exactly while Qn09 conducts.
      return { r, cutOff: r.tp65 !== tp66 };
    };
  }
  const diodes = integratorDiodes();
  return (state, tp66) => {
    const r = exponentialIntegratorStep(circuit, diodes, state, tp66, H);
    return { r, cutOff: !r.qn09Active };
  };
}

/**
 * Decision 3, R3: the integrator under the law, driven by the card's follower as the model's tp66
 * (its follower being unity), already rebased onto integratorRestVolts (replayFollower). The line
 * over the last 100 cycles, with its ripple (min and max over that window, relative to the rest),
 * the window itself (relative to the rest, for its harmonics), and the number of samples of the
 * whole 2 s run in which Qn09 is cut off.
 */
export function replayIntegrator(
  band: Band, law: IntegratorLaw, follower: Float64Array,
): { line: ReplayWindow; lineMinVolts: number; lineMaxVolts: number; qn09CutOffSamples: number; lineWindowVolts: Float64Array } {
  checkInput(follower, `replayIntegrator band ${band} ${law}`);
  const f = frame(band, law !== "pwl");
  let state = f.state;
  const lineStep = integratorStepFor(law, f.circuit);
  const line = new Windows();
  const lineWindowVolts = new Float64Array(REPLAY_WINDOW_SAMPLES);
  const windowStart = REPLAY_SAMPLES - REPLAY_WINDOW_SAMPLES;
  let qn09CutOffSamples = 0;
  for (let n = 0; n < REPLAY_SAMPLES; n++) {
    const tp66 = periodic(follower, n);
    const { r, cutOff } = lineStep(state, tp66);
    if (cutOff) qn09CutOffSamples++;
    // As createCompressor's step(): the line and Cn06's current move; Cn10 is not stepped here.
    state = { v10: state.v10, i10: state.i10, tp66, line: r.line, i06: r.i06 };
    line.add(n, r.line);
    if (n >= windowStart) lineWindowVolts[n - windowStart] = r.line - f.rest;
  }
  return { line: line.read(f.rest), lineMinVolts: line.min - f.rest, lineMaxVolts: line.max - f.rest, qn09CutOffSamples, lineWindowVolts };
}

/** Decision 3, R1: the model's amplifier gain from the Thevenin mix, 20·log10(amplifierGain·scale). */
export function modelGainDb(band: Band, scale: number): number {
  if (!(scale > 0) || !Number.isFinite(scale)) throw new Error(`modelGainDb: the gain scale must be positive and finite, got ${scale}`);
  return 20 * Math.log10(amplifierGain(band) * scale);
}

// One band compressor of the block model in the time domain: the gain law (gain-law.ts), the
// make-up amplifier's shape, the in-band limiter and the detector loop (detector-step.ts),
// closed with the instantaneous per-sample solve that detector.md chose.
//
// Per sample, for a control line value c (relative to rest):
//   control volts Vc = baseline + c − rest; attenuator factor H(Vc) (<= 1);
//   Vth = G0'·M̂(H·x) with M̂ = M/|M(1 kHz)| (bilinear, TDF2) and G0' = G0 / clipper gain at 0;
//   y = clip(Vth) (the compressor output); v_mix = w_in·x + w_out·y; s = |A·v_mix|;
//   the pre-integrator and integrator step with drive s, giving the line c'.
// The loop equation c = c'(c) is solved by a bracketed secant (Illinois) search on
// g(c) = c − c'(c), to 1e-12 V. Its iteration count is recorded.
//
// Detector amplifier gain: the ideal, Derived amplifierGain (12.97); the Estimated finite-gain
// correction (about −1 dB, detector.md) is not applied (gain-law.md, "Composition").
import { bilinear } from "@/bilinear";
import { detectorWeights, amplifierGain, type Band } from "@/detector";
import { classicDetector, elementsDetector, type DetectorModel } from "@/detector-model";
import type { ElementsResult } from "@/detector-elements-step";
import { makeupTransfer } from "@/gain-element";
import { attenuatorFactor, type GainLaw } from "@/gain-law";
import { clip, limiterTable, type LimiterTable } from "@/limiter-table";
import { abs as cabs, response } from "@/analog";

export type DiodeLaw = "pwl" | "exponential-rectifier" | "exponential-all";

export interface CompressorOptions {
  /** Scale on the ideal detector amplifier gain (1 = ideal; used only for sensitivity runs). */
  detectorGainScale?: number;
  /**
   * The detector's diode law: "pwl" (the block model, PWL tangents), "exponential-rectifier"
   * (the rectifier diodes on the exponential junction law, detector-exp.ts) or "exponential-all"
   * (the rectifier, the pre-integrator network (a 1N914 pair) and the integrator diodes all on the
   * exponential law). The exponential laws are sensitivities only, not scored and not adopted.
   */
  diodeLaw?: DiodeLaw;
  /**
   * The detector's omitted elements (design 2026-12-14): the control-line leak, Qn09 on the BC169
   * law with base current, and the two-anode rectifier with Rn33/Rn34 and Cn08/Cn09. Sensitivity
   * only.
   */
  detectorElements?: "card";
  /**
   * The rest-only control (the elements plan's decision 4(b)): the classic detector with the
   * Rn38/Rn39 Thevenin voltage placed by the elements' solved rest (detector-model.ts). A
   * diagnostic only; refused together with detectorElements.
   */
  detectorRestPlacement?: "solved";
}

/**
 * Test-only: sees each trial's signed drive (gain·mix) as the loop solve evaluates it, and each
 * accepted result of the elements detector. It changes no output.
 */
export interface CompressorObserver {
  trial?(drive: number): void;
  elements?(result: Readonly<ElementsResult>): void;
}

export interface CompressorStats {
  maxIterations: number;
  totalIterations: number;
  samples: number;
}

/**
 * The detector's node voltages at one accepted sample, in the model's relative frame (the
 * detector's rest is restVolts()). mix is the Thevenin mix w_in·x + w_out·y; drive is the
 * amplifier's signed output gain·mix (the rectifier takes |drive|).
 */
export interface DetectorSample {
  mix: number;
  drive: number;
  tp67: number;
  tp66: number;
  tp65: number;
  line: number;
}

export interface Compressor {
  band: Band;
  /** Advance one sample with compressor input x (the stimulus node); returns the output y. */
  step(x: number): number;
  /** The control line in volts after the last step. */
  controlVolts(): number;
  /**
   * The detector frame's rest: restLevel for the PWL law, 0 for the exponential laws and for the
   * detector elements (each node relative to its own solved rest).
   */
  restVolts(): number;
  /**
   * The detector's accepted sample after the last step (at rest before the first). The object is
   * the compressor's own and is overwritten by the next step: copy it to keep it.
   */
  lastSample(): Readonly<DetectorSample>;
  stats: CompressorStats;
}

const TOLERANCE = 1e-12;
const MAX_ITERATIONS = 100;

/** The scale on the ideal detector amplifier gain the options give: 1 (the ideal gain) when absent. */
export function detectorGainScaleOf(options: CompressorOptions): number {
  return options.detectorGainScale ?? 1;
}

/** The detector elements the options give: "none" (the existing variants' meaning) when absent. */
export function detectorElementsOf(options: CompressorOptions): "none" | "card" {
  return options.detectorElements ?? "none";
}

export function createCompressor(law: GainLaw, sampleRateHz: number, options: CompressorOptions = {}, observer?: CompressorObserver): Compressor {
  const band = law.band;
  const h = 1 / sampleRateHz;
  const diodeLaw = options.diodeLaw ?? "pwl";
  const elements = detectorElementsOf(options) === "card";
  if (elements && options.detectorRestPlacement !== undefined) {
    throw new Error(`band ${band} compressor: detectorRestPlacement "${options.detectorRestPlacement}" and detectorElements "card" together: the rest-only control is the classic detector`);
  }
  const placement = options.detectorRestPlacement === "solved" ? "solved" : "base";
  const onTrial = observer?.trial;
  const detector: DetectorModel = elements
    ? elementsDetector(band, law.context.baselineControlV, h, diodeLaw, observer?.elements)
    : classicDetector(band, law.context.baselineControlV, h, diodeLaw, placement);
  const rest = detector.rest;
  const table: LimiterTable = limiterTable(band);
  const g0 = 10 ** (law.context.baselineGainDb1k / 20) / table.smallSignalGain;
  const m = makeupTransfer(band);
  const m1k = cabs(response(m, 1000));
  const md = bilinear({ num: m.num.map((x) => x / m1k), den: m.den }, sampleRateHz);
  const b0 = md.b[0] ?? 0;
  const b1 = md.b[1] ?? 0;
  const b2 = md.b[2] ?? 0;
  const a1 = md.a[1] ?? 0;
  const a2 = md.a[2] ?? 0;
  if (md.a.length > 3 || md.b.length > 3) throw new Error("make-up amplifier: expected at most second order");
  let z1 = 0;
  let z2 = 0;
  const w = detectorWeights(band);
  const gain = amplifierGain(band) * detectorGainScaleOf(options);
  const baseline = law.context.baselineControlV;
  const stats: CompressorStats = { maxIterations: 0, totalIterations: 0, samples: 0 };

  // Trial evaluation for a line value c, with the sample's x; returns the stepped line.
  let trialLine = 0;
  let trialU = 0;
  let trialY = 0;
  let trialMix = 0;
  let trialDrive = 0;
  const phi = (c: number, x: number): number => {
    const u = attenuatorFactor(law, baseline + c - rest) * x;
    const y = clip(table, g0 * (b0 * u + z1));
    const mix = w.input * x + w.output * y;
    const drive = gain * mix;
    if (onTrial !== undefined) onTrial(drive);
    trialLine = detector.trial(drive);
    trialU = u;
    trialY = y;
    trialMix = mix;
    trialDrive = drive;
    return trialLine;
  };
  // The accepted sample, overwritten in place by each step (no allocation per sample).
  const sample: DetectorSample = { mix: 0, drive: 0, tp67: rest, tp66: rest, tp65: rest, line: rest };

  const solve = (x: number): number => {
    let iterations = 0;
    const g = (c: number): number => {
      iterations++;
      return c - phi(c, x);
    };
    let a = detector.line();
    let fa = g(a);
    if (fa !== 0) {
      let step = 1e-3;
      let b = a - Math.sign(fa) * step;
      let fb = g(b);
      while (Math.sign(fb) === Math.sign(fa)) {
        step *= 2;
        if (step > 1e3) throw new Error(`band ${band} loop: no bracket for x = ${x}`);
        a = b;
        fa = fb;
        b = a - Math.sign(fa) * step;
        fb = g(b);
      }
      let side = 0;
      let c = b;
      for (;;) {
        c = (a * fb - b * fa) / (fb - fa);
        const fc = g(c);
        if (Math.abs(fc) <= TOLERANCE || Math.abs(b - a) <= TOLERANCE) break;
        if (iterations > MAX_ITERATIONS) throw new Error(`band ${band} loop: no convergence for x = ${x}`);
        if (Math.sign(fc) === Math.sign(fb)) {
          b = c;
          fb = fc;
          if (side === -1) fa /= 2;
          side = -1;
        } else {
          a = c;
          fa = fc;
          if (side === 1) fb /= 2;
          side = 1;
        }
      }
      phi(c, x);
    }
    stats.maxIterations = Math.max(stats.maxIterations, iterations);
    stats.totalIterations += iterations;
    stats.samples++;
    return trialLine;
  };

  return {
    band,
    stats,
    step(x: number): number {
      solve(x);
      detector.accept();
      const nodes = detector.sample();
      sample.mix = trialMix;
      sample.drive = trialDrive;
      sample.tp67 = nodes.tp67;
      sample.tp66 = nodes.tp66;
      sample.tp65 = nodes.tp65;
      sample.line = nodes.line;
      const u = trialU;
      const out = b0 * u + z1;
      z1 = b1 * u - a1 * out + z2;
      z2 = b2 * u - a2 * out;
      return trialY;
    },
    controlVolts(): number {
      return baseline + detector.line() - rest;
    },
    restVolts(): number {
      return rest;
    },
    lastSample(): Readonly<DetectorSample> {
      return sample;
    },
  };
}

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
import { detectorCircuit, integratorStep, preIntegratorStep, restLevel, restState, type DetectorCircuit, type DetectorState } from "@/detector-step";
import { diodePair, exponentialIntegratorStep, exponentialPreNetwork, integratorDiodes } from "@/detector-exp-network";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState } from "@/detector-exp";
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
}

export interface CompressorStats {
  maxIterations: number;
  totalIterations: number;
  samples: number;
}

export interface Compressor {
  band: Band;
  /** Advance one sample with compressor input x (the stimulus node); returns the output y. */
  step(x: number): number;
  /** The control line in volts after the last step. */
  controlVolts(): number;
  stats: CompressorStats;
}

const TOLERANCE = 1e-12;
const MAX_ITERATIONS = 100;

export function createCompressor(law: GainLaw, sampleRateHz: number, options: CompressorOptions = {}): Compressor {
  const band = law.band;
  const h = 1 / sampleRateHz;
  const pwlCircuit: DetectorCircuit = detectorCircuit(band, law.context.baselineControlV);
  const diodeLaw = options.diodeLaw ?? "pwl";
  const exponential = diodeLaw === "pwl" ? null : exponentialRectifier(band);
  const preNetwork = diodeLaw === "exponential-all" ? exponentialPreNetwork(diodePair("1N914", "1N914")) : null;
  const intDiodes = diodeLaw === "exponential-all" ? integratorDiodes() : null;
  const circuit: DetectorCircuit = exponential === null ? pwlCircuit : exponentialCircuit(pwlCircuit, exponential);
  const rest = exponential === null ? restLevel(circuit) : 0;
  let state: DetectorState = exponential === null ? restState(circuit) : exponentialRestState();
  const preStep = (s: number): { v10: number; i10: number; tp66: number } =>
    exponential === null
      ? preIntegratorStep(circuit, state, s, h)
      : preNetwork === null
        ? exponentialPreIntegratorStep(circuit, exponential, state, s, h)
        : exponentialPreIntegratorStep(circuit, exponential, state, s, h, preNetwork);
  const lineStep = (tp66: number): { line: number; i06: number } =>
    intDiodes === null ? integratorStep(circuit, state, tp66, h) : exponentialIntegratorStep(circuit, intDiodes, state, tp66, h);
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
  const gain = amplifierGain(band) * (options.detectorGainScale ?? 1);
  const baseline = law.context.baselineControlV;
  const stats: CompressorStats = { maxIterations: 0, totalIterations: 0, samples: 0 };

  // Trial evaluation for a line value c, with the sample's x; returns the stepped line.
  let trialPre = { v10: 0, i10: 0, tp66: 0 };
  let trialLine = { line: 0, i06: 0 };
  let trialU = 0;
  let trialY = 0;
  const phi = (c: number, x: number): number => {
    const u = attenuatorFactor(law, baseline + c - rest) * x;
    const y = clip(table, g0 * (b0 * u + z1));
    const s = Math.abs(gain * (w.input * x + w.output * y));
    trialPre = preStep(s);
    trialLine = lineStep(trialPre.tp66);
    trialU = u;
    trialY = y;
    return trialLine.line;
  };

  const solve = (x: number): number => {
    let iterations = 0;
    const g = (c: number): number => {
      iterations++;
      return c - phi(c, x);
    };
    let a = state.line;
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
    return trialLine.line;
  };

  return {
    band,
    stats,
    step(x: number): number {
      solve(x);
      state = { v10: trialPre.v10, i10: trialPre.i10, tp66: trialPre.tp66, line: trialLine.line, i06: trialLine.i06 };
      const u = trialU;
      const out = b0 * u + z1;
      z1 = b1 * u - a1 * out + z2;
      z2 = b2 * u - a2 * out;
      return trialY;
    },
    controlVolts(): number {
      return baseline + state.line - rest;
    },
  };
}

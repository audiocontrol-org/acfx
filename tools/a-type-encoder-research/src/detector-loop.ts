// Resolving the detector loop at zero latency, and the error bound of each method against
// the continuous loop. The derivation is in docs/a-type-encoder/research/detector.md,
// "Loop resolution".
//
// The loop, linearised in the envelope (log) domain: the detector level D drives the chain
// H(s) (pre-integrator and integrator, unity DC gain) to the control line; the control
// sets the compressor gain; the output's share of D, through Rn25, closes the loop. T0 is
// the static loop transmission around Rn25 (dimensionless, >= 0). The closed loop from the
// open-loop detector level to the control line is C(s) = H/(1 + T0·H).
//
// Two discrete realisations, both with the chain discretised by the bilinear transform
// (trapezoidal, the zero-delay form):
// - "instantaneous": the loop equation is solved within each sample by a bracketed Newton
//   solve (loop-solver.ts). Solved exactly, the discrete closed loop is bilinear(C); the
//   solver's own error is measured by running it against that closed loop;
// - "one-sample-delay": the detector reads the previous sample's output. Closed loop
//   Hd/(1 + T0·z^-1·Hd).
//
// Every error here is DC-referenced: an error in the control level, as a fraction of the
// closed loop's DC level |C(0)| = 1/(1 + T0). It is not relative to |C(f)| at each frequency.
import { abs, logGrid, polyAdd, polyScale, response, sub, type TransferFunction } from "@/analog";
import { bilinear } from "@/bilinear";
import { cardValue } from "@/card-values";
import { digitalResponse, isStable, type DigitalFilter } from "@/digital";
import { runExactClosedLoop, runInstantaneousLoop, testSignal } from "@/loop-solver";

export type LoopMethod = "instantaneous" | "one-sample-delay";
export const LOOP_METHODS: readonly LoopMethod[] = ["instantaneous", "one-sample-delay"];

export interface LoopCase {
  /** T0: static loop transmission around Rn25, >= 0. */
  loopGain: number;
  /** H(s), unity DC gain. */
  chain: TransferFunction;
  sampleRateHz: number;
}

export interface LoopBound {
  method: LoopMethod;
  /**
   * The total against the continuous loop, DC-referenced: max over 0 < f < fs/2 of
   * |C_d - C|/|C(0)|. For the instantaneous solve it is the discretisation part plus the
   * measured resolution part (triangle inequality).
   */
  relativeError: number;
  /** -20·log10(1 - relativeError), the DC-referenced control-level error in dB; null when relativeError >= 1. */
  errorDb: number | null;
  /** Frequency of the largest total error. */
  worstFrequencyHz: number;
  /**
   * The part due to the loop resolution alone. Instantaneous: measured, the largest
   * difference between the solved loop and bilinear(C) over a test run, over |C(0)|·max|u|.
   * One-sample delay: max over f of |C_d - bilinear(C)|/|C(0)|.
   */
  resolutionRelativeError: number;
  resolutionErrorDb: number;
  /** The part common to both methods: the chain's bilinear discretisation, max |bilinear(C) - C|/|C(0)|. */
  discretisationRelativeError: number;
  /** Instantaneous: the most solver iterations any sample of the test run needed; null for the delay. */
  iterations: number | null;
}

const GRID_POINTS = 3000;
const GRID_LOW_HZ = 1e-2;
/** Samples in the measured run of the instantaneous solve. */
export const SOLVER_RUN_SAMPLES = 4096;

function validate(c: LoopCase): void {
  if (!Number.isFinite(c.loopGain) || c.loopGain < 0) {
    throw new Error(`loop gain T0 must be finite and >= 0 (a negative loop gain is positive feedback), got ${c.loopGain}`);
  }
  if (!(c.sampleRateHz > 0)) throw new Error(`sample rate must be positive, got ${c.sampleRateHz}`);
  const n0 = c.chain.num[0];
  const d0 = c.chain.den[0];
  if (n0 === undefined || d0 === undefined || Math.abs(n0 / d0 - 1) > 1e-12) {
    throw new Error("the detector chain must have unity DC gain");
  }
}

function closedLoop(method: LoopMethod, hd: DigitalFilter, t0: number): DigitalFilter {
  const fb = method === "instantaneous" ? hd.b : [0, ...hd.b];
  const a = polyAdd(hd.a, polyScale(fb, t0));
  const a0 = a[0];
  if (a0 === undefined || a0 === 0) throw new Error("closed loop has a degenerate denominator");
  return { b: hd.b.map((x) => x / a0), a: a.map((x) => x / a0) };
}

function measuredResolution(hd: DigitalFilter, t0: number, dc: number): { error: number; iterations: number } {
  const u = testSignal(SOLVER_RUN_SAMPLES);
  const solved = runInstantaneousLoop(hd, t0, u);
  const exact = runExactClosedLoop(hd, t0, u);
  const peak = Math.max(...u.map(Math.abs));
  let worst = 0;
  for (let n = 0; n < u.length; n++) worst = Math.max(worst, Math.abs((solved.output[n] ?? 0) - (exact[n] ?? 0)));
  return { error: worst / (dc * peak), iterations: solved.maxIterations };
}

/**
 * Throws only on a negative or non-finite T0, an unstable discrete closed loop, a
 * resolution error of the whole DC control level or more, or a solver that fails.
 */
export function loopResolutionBound(method: LoopMethod, c: LoopCase): LoopBound {
  validate(c);
  const fs = c.sampleRateHz;
  const t0 = c.loopGain;
  const hd = bilinear(c.chain, fs);
  const exact = closedLoop("instantaneous", hd, t0);
  const cd = closedLoop(method, hd, t0);
  if (!isStable(cd.a)) throw new Error(`${method} closed loop is unstable at loop gain T0 = ${t0}`);
  const cont: TransferFunction = { num: c.chain.num, den: polyAdd(c.chain.den, polyScale(c.chain.num, t0)) };
  const dc = 1 / (1 + t0);
  const instantaneous = method === "instantaneous";

  let worst = 0;
  let worstF = 0;
  let disc = 0;
  let delayResolution = 0;
  for (const f of logGrid(GRID_LOW_HZ, (fs / 2) * (1 - 1e-9), GRID_POINTS)) {
    const hc = response(cont, f);
    const he = digitalResponse(exact, f, fs);
    const hm = instantaneous ? he : digitalResponse(cd, f, fs);
    const e = abs(sub(hm, hc)) / dc;
    if (e > worst) {
      worst = e;
      worstF = f;
    }
    disc = Math.max(disc, abs(sub(he, hc)) / dc);
    if (!instantaneous) delayResolution = Math.max(delayResolution, abs(sub(hm, he)) / dc);
  }

  const measured = instantaneous ? measuredResolution(hd, t0, dc) : null;
  const resolution = measured === null ? delayResolution : measured.error;
  if (resolution >= 1) {
    throw new Error(`${method} resolution error reaches the whole DC control level (relative ${resolution}) at T0 = ${t0}`);
  }
  const total = instantaneous ? disc + resolution : worst;
  return {
    method,
    relativeError: total,
    errorDb: total < 1 ? -20 * Math.log10(1 - total) : null,
    worstFrequencyHz: worstF,
    resolutionRelativeError: resolution,
    resolutionErrorDb: -20 * Math.log10(1 - resolution),
    discretisationRelativeError: disc,
    iterations: measured === null ? null : measured.iterations,
  };
}

/** The total DC-referenced bound in dB; throws when the total relative error is 1 or more. */
export function loopResolutionErrorDb(method: LoopMethod, c: LoopCase): number {
  const b = loopResolutionBound(method, c);
  if (b.errorDb === null) {
    throw new Error(
      `${method} total error against the continuous loop reaches the DC control level ` +
        `(relative ${b.relativeError}) at T0 = ${c.loopGain}; no dB bound exists`,
    );
  }
  return b.errorDb;
}

/**
 * T0 at which the compressor is an ideal limiter (output level independent of input level)
 * for a compressor voltage gain G = output/input, in phase. With detector level
 * D ∝ w_in + w_out·G, beta = w_out·G/(w_in + w_out·G) is D's sensitivity to ln G; a
 * gain-law slope k = -d ln G/d ln D gives T0 = k·beta and output slope 1 - k/(1 + k·beta),
 * which is zero at T0 = beta/(1 - beta) = (Rn26/Rn25)·G.
 */
export function idealLimiterLoopGain(band: number, compressorGain: number): number {
  if (!(compressorGain > 0)) throw new Error(`compressor gain must be positive, got ${compressorGain}`);
  return (cardValue(`R${band}26`) / cardValue(`R${band}25`)) * compressorGain;
}

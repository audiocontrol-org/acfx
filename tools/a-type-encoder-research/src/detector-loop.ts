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
// - "instantaneous": the loop equation is solved within each sample. The discrete closed
//   loop is then exactly bilinear(C). The per-sample solve is a fixed-point iteration whose
//   contraction factor is crest·T0·h0, h0 the chain's direct feedthrough;
// - "one-sample-delay": the detector reads the previous sample's output. Closed loop
//   Hd/(1 + T0·z^-1·Hd).
import { abs, logGrid, polyAdd, polyScale, response, sub, type TransferFunction } from "@/analog";
import { bilinear } from "@/bilinear";
import { cardValue } from "@/card-values";
import { digitalResponse, isStable, type DigitalFilter } from "@/digital";

export type LoopMethod = "instantaneous" | "one-sample-delay";
export const LOOP_METHODS: readonly LoopMethod[] = ["instantaneous", "one-sample-delay"];

/** Peak over mean of a full-wave rectified sine: the instantaneous detector signal over its envelope. */
export const SINE_CREST_FACTOR = Math.PI / 2;

/** Tolerance the per-sample fixed-point iteration is run to, relative. */
export const ITERATION_TOLERANCE = 1e-9;

export interface LoopCase {
  /** T0: static loop transmission around Rn25, >= 0. */
  loopGain: number;
  /** H(s), unity DC gain. */
  chain: TransferFunction;
  sampleRateHz: number;
  /** Peak over mean of the rectified detector signal (SINE_CREST_FACTOR for a sine). */
  crestFactor: number;
}

export interface LoopBound {
  method: LoopMethod;
  /**
   * The total against the continuous loop: max over 0 < f < fs/2 of |C_d - C| / |C(0)|,
   * plus, for the instantaneous solve, the iteration tolerance.
   */
  relativeError: number;
  /** -20·log10(1 - relativeError): a bound on the closed loop's magnitude error, in dB. */
  errorDb: number;
  worstFrequencyHz: number;
  /**
   * The part due to the loop resolution alone: max |C_d - bilinear(C)| / |C(0)|. For the
   * instantaneous solve it is the iteration tolerance (the solve is exact to it).
   */
  resolutionRelativeError: number;
  resolutionErrorDb: number;
  /** The part common to both methods: the chain's bilinear discretisation, max |bilinear(C) - C| / |C(0)|. */
  discretisationRelativeError: number;
  /** Per-sample loop gain crest·T0·|h0|: the iteration's contraction factor (instantaneous). */
  contraction: number;
  /** Fixed-point iterations to ITERATION_TOLERANCE (instantaneous); null for the delayed loop. */
  iterations: number | null;
}

const GRID_POINTS = 3000;
const GRID_LOW_HZ = 1e-2;

function validate(c: LoopCase): void {
  if (!Number.isFinite(c.loopGain) || c.loopGain < 0) {
    throw new Error(`loop gain T0 must be finite and >= 0 (a negative loop gain is positive feedback), got ${c.loopGain}`);
  }
  if (!(c.crestFactor >= 1)) throw new Error(`crest factor must be >= 1, got ${c.crestFactor}`);
  if (!(c.sampleRateHz > 0)) throw new Error(`sample rate must be positive, got ${c.sampleRateHz}`);
  const n0 = c.chain.num[0];
  const d0 = c.chain.den[0];
  if (n0 === undefined || d0 === undefined || Math.abs(n0 / d0 - 1) > 1e-12) {
    throw new Error("the detector chain must have unity DC gain");
  }
}

function delayed(p: readonly number[]): number[] {
  return [0, ...p];
}

function closedLoop(method: LoopMethod, hd: DigitalFilter, t0: number): DigitalFilter {
  const fb = method === "instantaneous" ? hd.b : delayed(hd.b);
  const a = polyAdd(hd.a, polyScale(fb, t0));
  const a0 = a[0];
  if (a0 === undefined || a0 === 0) throw new Error("closed loop has a degenerate denominator");
  return { b: hd.b.map((x) => x / a0), a: a.map((x) => x / a0) };
}

export function loopResolutionBound(method: LoopMethod, c: LoopCase): LoopBound {
  validate(c);
  const hd = bilinear(c.chain, c.sampleRateHz);
  const h0 = hd.b[0];
  if (h0 === undefined) throw new Error("bilinear chain has no feedthrough coefficient");
  const contraction = c.crestFactor * c.loopGain * Math.abs(h0);
  if (contraction >= 1) {
    throw new Error(
      method === "instantaneous"
        ? `instantaneous solve does not contract: per-sample loop gain crest·T0·h0 = ${contraction} >= 1`
        : `delayed loop is not convergent: per-sample loop gain crest·T0·h0 = ${contraction} >= 1`,
    );
  }
  const cd = closedLoop(method, hd, c.loopGain);
  if (!isStable(cd.a)) {
    throw new Error(`${method} closed loop is unstable at loop gain T0 = ${c.loopGain}`);
  }
  const cont: TransferFunction = { num: c.chain.num, den: polyAdd(c.chain.den, polyScale(c.chain.num, c.loopGain)) };
  const exact = closedLoop("instantaneous", hd, c.loopGain);
  const instantaneous = method === "instantaneous";
  const dc = 1 / (1 + c.loopGain);
  const nyquist = c.sampleRateHz / 2;
  const fs = c.sampleRateHz;
  const tolerance = instantaneous ? ITERATION_TOLERANCE : 0;
  let worst = 0;
  let worstF = 0;
  let resolution = 0;
  let discretisation = 0;
  for (const f of logGrid(GRID_LOW_HZ, nyquist * (1 - 1e-9), GRID_POINTS)) {
    const hc = response(cont, f);
    const he = digitalResponse(exact, f, fs);
    const hm = instantaneous ? he : digitalResponse(cd, f, fs);
    const e = abs(sub(hm, hc)) / dc + tolerance;
    if (e > worst) {
      worst = e;
      worstF = f;
    }
    resolution = Math.max(resolution, abs(sub(hm, he)) / dc + tolerance);
    discretisation = Math.max(discretisation, abs(sub(he, hc)) / dc);
  }
  if (worst >= 1 || resolution >= 1) {
    throw new Error(`${method} error reaches the whole DC control level (relative error ${worst}); no dB bound exists`);
  }
  const iterations = instantaneous
    ? contraction === 0
      ? 1
      : Math.ceil(Math.log(ITERATION_TOLERANCE) / Math.log(contraction))
    : null;
  return {
    method,
    relativeError: worst,
    errorDb: -20 * Math.log10(1 - worst),
    worstFrequencyHz: worstF,
    resolutionRelativeError: resolution,
    resolutionErrorDb: -20 * Math.log10(1 - resolution),
    discretisationRelativeError: discretisation,
    contraction,
    iterations,
  };
}

export function loopResolutionErrorDb(method: LoopMethod, c: LoopCase): number {
  return loopResolutionBound(method, c).errorDb;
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

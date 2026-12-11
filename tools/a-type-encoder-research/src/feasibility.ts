// Feasibility bound for a realisation with no oversampling and no added latency.
//
// The candidate filters are H = F·P/A: F a fixed factor (a double zero at z = 1 for a
// high-pass), A a fixed stable denominator (the bilinear transform's, which only speeds
// convergence) and P a causal FIR of length `taps`. Any stable causal filter H can be
// written as F·(H·A/F)/A, and H·A/F is stable and causal, so as the length grows these
// candidates approach every stable causal realisation. Over them we minimise E + mu·P,
// with E the mean square of the relative complex error |H/T - 1| at the in-band points and
// P the mean square of |H|/|T(band top)| at points from the band top to Nyquist. The
// problem is linear least squares (convex), so for each mu, (E*, P*) is on the lower
// boundary of what any candidate can reach: every candidate with P <= P* has E >= E*.
// Once the curve has converged in length it bounds any stable causal realisation.
//
// The error budget (0.1 dB and 1 deg at every point) implies |H/T - 1| <= BUDGET_RELATIVE at
// every point, so an in-band RMS above BUDGET_RELATIVE already breaks the budget; an RMS
// below it is necessary, not sufficient.
import { abs, complex, div, mul, polyval, response, type Complex, type TransferFunction } from "@/analog";
import { bilinear } from "@/bilinear";
import { zInverse } from "@/digital";
import { leastSquares } from "@/least-squares";
import { fixedNumeratorFor } from "@/realisation";

/** |r - 1| at |ln|r|| = 0.1 dB and |arg r| = 1 deg together (plus 0.1%): no in-budget point exceeds it. */
export const BUDGET_RELATIVE: number = Math.hypot(0.1 / (20 / Math.LN10), Math.PI / 180) * 1.001;

export interface FeasibilityPoint {
  mu: number;
  /** In-band RMS of |H/T - 1|. */
  inBandRms: number;
  /** Above-band RMS of |H| relative to |T(band top)|, dB. */
  aboveBandRmsDb: number;
}

export interface FeasibilityOptions {
  taps: number;
  /** In-band points; the highest is the band top. */
  inBandFrequenciesHz: readonly number[];
  abovePoints: number;
  mus: readonly number[];
}

/** 400 log-spaced plus 400 linearly spaced points, 20 Hz to 20 kHz: dense at the band top too. */
export function denseAudioGrid(): number[] {
  const out: number[] = [];
  for (let i = 0; i < 400; i++) out.push(20 * Math.pow(1000, i / 399), 20 + (19980 * i) / 399);
  return out.sort((a, b) => a - b);
}

export function feasibilityCurve(
  tf: TransferFunction,
  sampleRateHz: number,
  options: FeasibilityOptions,
): FeasibilityPoint[] {
  const { taps, inBandFrequenciesHz, abovePoints } = options;
  const bandTopHz = Math.max(...inBandFrequenciesHz);
  const nyquist = sampleRateHz / 2;
  if (bandTopHz >= nyquist) throw new Error("feasibilityCurve: band top must be below Nyquist");
  const fixed = fixedNumeratorFor(tf);
  const denominator = bilinear(tf, sampleRateHz).a;
  const row = (f: number, t: Complex): Complex[] => basisRow(f, sampleRateHz, fixed, denominator, taps, t);
  const inBand = inBandFrequenciesHz.map((f) => row(f, response(tf, f)));
  const topGain = complex(abs(response(tf, bandTopHz)));
  const above: Complex[][] = [];
  for (let i = 1; i <= abovePoints; i++) above.push(row(bandTopHz + ((nyquist - bandTopHz) * i) / (abovePoints + 1), topGain));

  return options.mus.map((mu) => {
    const rows: number[][] = [];
    const rhs: number[] = [];
    const wIn = 1 / Math.sqrt(inBand.length);
    const wAbove = Math.sqrt(mu / above.length);
    for (const r of inBand) {
      rows.push(r.map((c) => c.re * wIn), r.map((c) => c.im * wIn));
      rhs.push(wIn, 0);
    }
    for (const r of above) {
      rows.push(r.map((c) => c.re * wAbove), r.map((c) => c.im * wAbove));
      rhs.push(0, 0);
    }
    const p = leastSquares(rows, rhs);
    let e = 0;
    for (const r of inBand) {
      const v = dot(r, p);
      e += (v.re - 1) ** 2 + v.im ** 2;
    }
    let g = 0;
    for (const r of above) {
      const v = dot(r, p);
      g += v.re ** 2 + v.im ** 2;
    }
    return { mu, inBandRms: Math.sqrt(e / inBand.length), aboveBandRmsDb: 10 * Math.log10(g / above.length) };
  });
}

function dot(basis: readonly Complex[], h: readonly number[]): Complex {
  let re = 0;
  let im = 0;
  basis.forEach((c, k) => {
    const hk = h[k] ?? 0;
    re += c.re * hk;
    im += c.im * hk;
  });
  return { re, im };
}

/** One row: F(z)·z^-k / (A(z)·T) for k = 0..taps-1. */
function basisRow(
  f: number,
  sampleRateHz: number,
  fixed: readonly number[],
  denominator: readonly number[],
  taps: number,
  t: Complex,
): Complex[] {
  const zi = zInverse(f, sampleRateHz);
  let p = div(polyval(fixed, zi), mul(polyval(denominator, zi), t));
  const out: Complex[] = [];
  for (let k = 0; k < taps; k++) {
    out.push(p);
    p = mul(p, zi);
  }
  return out;
}

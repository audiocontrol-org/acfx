// Band limits: the highest frequency up to which a realisation stays within an error
// allowance everywhere from 20 Hz, and the worst error above it up to 20 kHz.
import { logGrid, response, type TransferFunction } from "@/analog";
import { digitalResponse, type DigitalFilter } from "@/digital";
import { refinementFrequencies } from "@/filter-features";

export const BAND_BOTTOM_HZ = 20;
export const BAND_TOP_HZ = 20000;
const SCAN_POINTS = 4000;

export interface PointError {
  magDb: number;
  phaseDeg: number;
}

/** Absolute magnitude (dB) and phase (deg) error of the filter against the analog response at one frequency. */
export function pointError(tf: TransferFunction, filter: DigitalFilter, sampleRateHz: number, f: number): PointError {
  const t = response(tf, f);
  const h = digitalResponse(filter, f, sampleRateHz);
  const d = t.re * t.re + t.im * t.im;
  if (d === 0) throw new Error(`pointError: analog response is zero at ${f} Hz`);
  const re = (h.re * t.re + h.im * t.im) / d;
  const im = (h.im * t.re - h.re * t.im) / d;
  return {
    magDb: Math.abs(10 * Math.log10(re * re + im * im)),
    phaseDeg: Math.abs((Math.atan2(im, re) * 180) / Math.PI),
  };
}

export interface BandLimit {
  /** Highest f with the error within the allowance everywhere on [20 Hz, f]; 20 kHz if never exceeded; 0 if exceeded at 20 Hz. */
  limitHz: number;
  /** Worst error from limitHz to 20 kHz (0 when limitHz is 20 kHz). */
  worstAbove: PointError;
}

/**
 * The scan grid from loHz to 20 kHz: 4000 log-spaced points plus, around every pole and zero
 * of the filter in that range, points a twentieth of the root's width apart
 * (filter-features.ts). The grid is therefore finer than the narrowest feature the filter has.
 */
function scanGrid(filter: DigitalFilter, sampleRateHz: number, loHz: number): number[] {
  const base = logGrid(loHz, BAND_TOP_HZ * (1 + 1e-12), SCAN_POINTS).map((f) => Math.min(f, BAND_TOP_HZ));
  return [...base, ...refinementFrequencies(filter, sampleRateHz, loHz, BAND_TOP_HZ)].sort((a, b) => a - b);
}

/**
 * Scans the grid from 20 Hz for the first point outside the allowance, then bisects between
 * it and the previous point (to 0.01 Hz) for the crossing.
 */
export function bandLimitOfFilter(
  tf: TransferFunction,
  filter: DigitalFilter,
  sampleRateHz: number,
  magDb: number,
  phaseDeg: number,
): BandLimit {
  const within = (f: number): boolean => {
    const e = pointError(tf, filter, sampleRateHz, f);
    return e.magDb <= magDb && e.phaseDeg <= phaseDeg;
  };
  const grid = scanGrid(filter, sampleRateHz, BAND_BOTTOM_HZ);
  const firstOut = grid.findIndex((f) => !within(f));
  if (firstOut === -1) return { limitHz: BAND_TOP_HZ, worstAbove: { magDb: 0, phaseDeg: 0 } };
  if (firstOut === 0) return { limitHz: 0, worstAbove: worstBetween(tf, filter, sampleRateHz, BAND_BOTTOM_HZ) };
  let lo = grid[firstOut - 1] ?? BAND_BOTTOM_HZ;
  let hi = grid[firstOut] ?? BAND_TOP_HZ;
  while (hi - lo > 0.01) {
    const mid = (lo + hi) / 2;
    if (within(mid)) lo = mid;
    else hi = mid;
  }
  return { limitHz: lo, worstAbove: worstBetween(tf, filter, sampleRateHz, lo) };
}

/** Worst error from fromHz to 20 kHz, on the feature-refined scan grid. */
export function worstBetween(tf: TransferFunction, filter: DigitalFilter, sampleRateHz: number, fromHz: number): PointError {
  let magDb = 0;
  let phaseDeg = 0;
  for (const f of scanGrid(filter, sampleRateHz, Math.max(fromHz, BAND_BOTTOM_HZ))) {
    const e = pointError(tf, filter, sampleRateHz, f);
    magDb = Math.max(magDb, e.magDb);
    phaseDeg = Math.max(phaseDeg, e.phaseDeg);
  }
  return { magDb, phaseDeg };
}

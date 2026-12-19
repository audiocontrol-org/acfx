// The chosen zero-latency realisation of an analog block, and its error and band limits.
//
// Selection (filters.md, "Realisation"): first the full-band designs (src/sos-design.ts,
// fitted to 20.5 kHz, with each extra-section count in EXTRA_SECTIONS and each above-band
// weight in LOOSE_MAGNITUDE_DB; designs are cached on disk, src/design-cache.ts). The first that
// meets the filter budget on the dense grid with the gain above 20 kHz within
// ABOVE_BAND_LIMIT_DB of the analog response is the realisation (at 88.2 and 96 kHz this
// holds for every block). Otherwise (44.1 and 48 kHz, where the budget cannot be met:
// src/feasibility.ts) designs fitted to lower band tops (19 kHz down to 10 kHz, every
// section count and weight) are tried too, and the one with the
// highest filter-share band limit (ties: the higher allowance band limit) among those within
// the above-band limit is chosen. Every candidate must also pass the feature screen
// (filter-features.ts): no pole or zero in 20 Hz-20 kHz both sharper than Q 5 and narrower
// than 500 Hz, and no pole above 20 kHz narrower than 500 Hz. Such features are optimiser
// artefacts (for example a notch beside a resonance at the radius bound), not the card's
// response.
import { abs, logGrid, response, type TransferFunction } from "@/analog";
import { BAND_TOP_HZ, bandLimitOfFilter, type BandLimit } from "@/band-limit";
import { digitalResponse, type DigitalFilter } from "@/digital";
import {
  MAX_IN_BAND_Q,
  MIN_FEATURE_WIDTH_HZ,
  refinementFrequencies,
  sharpFeatures,
  type RootFeature,
} from "@/filter-features";
import { cachedDesign } from "@/design-cache";
import { DEFAULT_DESIGN, ERROR_BUDGET } from "@/sos-design";

export { ERROR_BUDGET, fixedNumeratorFor } from "@/sos-design";

/**
 * The conservative per-block allowance: C1's ±0.5 dB and the studio-trick ±2 deg of C2
 * (stricter than the stock ±3 deg), each taken whole for a single block.
 */
export const BLOCK_ALLOWANCE = { maxMagDb: 0.5, maxPhaseDeg: 2 } as const;

/** Most the realisation may exceed the analog magnitude anywhere from 20 kHz to Nyquist. */
export const ABOVE_BAND_LIMIT_DB = 10;

/** Fit-band tops tried, in order, when the full-band design misses the budget. */
export const LOWER_FIT_TOPS_HZ: readonly number[] = [
  19000, 18000, 17000, 16000, 15000, 14000, 13000, 12000, 11000, 10000,
];

/** The check grid: 200 log-spaced points, 20 Hz to 20 kHz. */
export function checkGrid(): number[] {
  return logGrid(20, 20000, 200);
}

/** 400 log-spaced plus 400 linearly spaced points, 20 Hz to 20 kHz: dense at the band top too. */
export function denseAudioGrid(): number[] {
  const out: number[] = [];
  for (let i = 0; i < 400; i++) out.push(20 * Math.pow(1000, i / 399), 20 + (19980 * i) / 399);
  return out.sort((a, b) => a - b);
}

/** Worst-case magnitude (dB) and phase (deg) error of a filter against the analog response. */
export function filterError(
  tf: TransferFunction,
  filter: DigitalFilter,
  sampleRateHz: number,
  frequenciesHz: readonly number[],
): { maxMagDb: number; maxPhaseDeg: number } {
  let maxMagDb = 0;
  let maxPhaseDeg = 0;
  for (const f of frequenciesHz) {
    const t = response(tf, f);
    const h = digitalResponse(filter, f, sampleRateHz);
    const d = t.re * t.re + t.im * t.im;
    if (d === 0) throw new Error(`filterError: analog response is zero at ${f} Hz`);
    const re = (h.re * t.re + h.im * t.im) / d;
    const im = (h.im * t.re - h.re * t.im) / d;
    maxMagDb = Math.max(maxMagDb, Math.abs(10 * Math.log10(re * re + im * im)));
    maxPhaseDeg = Math.max(maxPhaseDeg, Math.abs((Math.atan2(im, re) * 180) / Math.PI));
  }
  return { maxMagDb, maxPhaseDeg };
}

/** Peak of |H|/|T| from 20 kHz to just below Nyquist, dB (grid refined around every root). */
export function aboveBandExcessDb(tf: TransferFunction, filter: DigitalFilter, sampleRateHz: number): number {
  const nyquist = sampleRateHz / 2;
  const top = nyquist * 0.99999;
  const grid: number[] = [...refinementFrequencies(filter, sampleRateHz, BAND_TOP_HZ, top)];
  for (let i = 0; i <= 800; i++) grid.push(Math.min(BAND_TOP_HZ + ((nyquist - BAND_TOP_HZ) * i) / 800, top));
  let peak = 0;
  for (const f of grid) peak = Math.max(peak, abs(digitalResponse(filter, f, sampleRateHz)) / abs(response(tf, f)));
  return 20 * Math.log10(peak);
}

export interface Realisation {
  filter: DigitalFilter;
  /** The fit-band top, above-band weight and extra-section count of the chosen design. */
  fitTopHz: number;
  looseMagnitudeDb: number;
  extraSections: number;
  filterShare: BandLimit;
  allowance: BandLimit;
  aboveBandExcessDb: number;
  /** Poles or zeros sharper than the analog model allows (filter-features.ts); empty for an acceptable design. */
  sharpFeatures: RootFeature[];
}

/** A candidate is acceptable when its gain above 20 kHz is within the limit and it has no sharp features. */
export function acceptable(c: Realisation): boolean {
  return c.aboveBandExcessDb <= ABOVE_BAND_LIMIT_DB && c.sharpFeatures.length === 0;
}

/** Above-band weights tried for each fit top (the optimiser is local; each finds different designs). */
export const LOOSE_MAGNITUDE_DB: readonly number[] = [3, 1];

/** Extra-section counts tried, in order, for the full-band design and for every lower top. */
export const EXTRA_SECTIONS: readonly number[] = [2, 1];

function assess(
  tf: TransferFunction,
  sampleRateHz: number,
  fitTopHz: number,
  looseMagnitudeDb: number,
  extraSections: number,
): Realisation {
  const filter = cachedDesign(tf, sampleRateHz, { ...DEFAULT_DESIGN, fitHiHz: fitTopHz, looseMagnitudeDb, extraSections });
  return {
    filter,
    fitTopHz,
    looseMagnitudeDb,
    extraSections,
    filterShare: bandLimitOfFilter(tf, filter, sampleRateHz, ERROR_BUDGET.maxMagDb, ERROR_BUDGET.maxPhaseDeg),
    allowance: bandLimitOfFilter(tf, filter, sampleRateHz, BLOCK_ALLOWANCE.maxMagDb, BLOCK_ALLOWANCE.maxPhaseDeg),
    aboveBandExcessDb: aboveBandExcessDb(tf, filter, sampleRateHz),
    sharpFeatures: sharpFeatures(filter, sampleRateHz),
  };
}

const cache = new Map<string, Realisation>();

export function realise(tf: TransferFunction, sampleRateHz: number): Realisation {
  const key = `${sampleRateHz}|${tf.num.join(",")}|${tf.den.join(",")}`;
  const hit = cache.get(key);
  if (hit !== undefined) return hit;
  const full: Realisation[] = [];
  let chosen: Realisation | undefined;
  for (const extra of EXTRA_SECTIONS) {
    for (const loose of LOOSE_MAGNITUDE_DB) {
      if (chosen !== undefined) break;
      const c = assess(tf, sampleRateHz, DEFAULT_DESIGN.fitHiHz, loose, extra);
      full.push(c);
      const dense = filterError(tf, c.filter, sampleRateHz, denseAudioGrid());
      if (dense.maxMagDb < ERROR_BUDGET.maxMagDb && dense.maxPhaseDeg < ERROR_BUDGET.maxPhaseDeg && acceptable(c)) {
        chosen = c;
      }
    }
  }
  if (chosen === undefined) {
    const lower = LOWER_FIT_TOPS_HZ.flatMap((top) =>
      EXTRA_SECTIONS.flatMap((extra) => LOOSE_MAGNITUDE_DB.map((loose) => assess(tf, sampleRateHz, top, loose, extra))),
    );
    const candidates = [...full, ...lower].filter(acceptable);
    for (const c of candidates) {
      if (
        chosen === undefined ||
        c.filterShare.limitHz > chosen.filterShare.limitHz ||
        (c.filterShare.limitHz === chosen.filterShare.limitHz && c.allowance.limitHz > chosen.allowance.limitHz)
      ) {
        chosen = c;
      }
    }
  }
  if (chosen === undefined) {
    throw new Error(
      `realise: no design at ${sampleRateHz} Hz keeps the gain above 20 kHz within ${ABOVE_BAND_LIMIT_DB} dB of the analog response ` +
        `and has no in-band pole or zero both sharper than Q ${MAX_IN_BAND_Q} and narrower than ${MIN_FEATURE_WIDTH_HZ} Hz, nor an above-band pole narrower than ${MIN_FEATURE_WIDTH_HZ} Hz`,
    );
  }
  cache.set(key, chosen);
  return chosen;
}

/** The chosen realisation: b, a in ascending powers of z^-1, a[0] = 1. */
export function discretise(tf: TransferFunction, sampleRateHz: number): { b: number[]; a: number[] } {
  return realise(tf, sampleRateHz).filter;
}

export function realisationError(
  tf: TransferFunction,
  sampleRateHz: number,
  frequenciesHz: readonly number[],
): { maxMagDb: number; maxPhaseDeg: number } {
  return filterError(tf, discretise(tf, sampleRateHz), sampleRateHz, frequenciesHz);
}

/**
 * The highest frequency f such that the chosen realisation's error stays within magDb and
 * phaseDeg everywhere from 20 Hz to f (20 kHz if never exceeded, 0 if exceeded at 20 Hz).
 */
export function bandLimitHz(tf: TransferFunction, sampleRateHz: number, magDb: number, phaseDeg: number): number {
  return bandLimitOfFilter(tf, discretise(tf, sampleRateHz), sampleRateHz, magDb, phaseDeg).limitHz;
}

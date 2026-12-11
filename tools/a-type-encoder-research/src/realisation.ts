// The discrete realisation of an analog block, and its error against the analog response.
// Method (filters.md, "Realisation"): start from matched-Z poles and the bilinear
// transform's zeros, as second-order sections, add extra sections, then optimise all
// sections (each stable, poles inside a bounded radius, by construction) against the
// analog response: magnitude and phase over the audio band, scaled by the error budget,
// and magnitude only, loosely, from the band top to near Nyquist. Runs at whatever rate
// it is given; at 44.1 and 48 kHz the budget cannot be met (src/feasibility.ts).
import { abs, logGrid, polyMul, response, type TransferFunction } from "@/analog";
import { bilinear, quadraticFactors } from "@/bilinear";
import { fromRoots, roots } from "@/poly-roots";
import { digitalResponse, isStable, type DigitalFilter } from "@/digital";
import {
  optimiseSections,
  sectionDenominator,
  sectionFromDenominator,
  sectionsToFilter,
  type SectionParameters,
} from "@/iir-optimise";

export interface RealisationOptions {
  /** Sections beyond those the analog order needs. */
  extraSections: number;
  /** In-band optimisation grid: fitPoints log-spaced plus fitPoints/2 linear from 1 kHz. */
  fitLoHz: number;
  fitHiHz: number;
  fitPoints: number;
  /** Above-band points, linear from fitHiHz to looseTopFraction of Nyquist, magnitude only. */
  loosePoints: number;
  looseTopFraction: number;
  looseMagnitudeDb: number;
  iterations: number;
  /** Squared bound on every pole radius. */
  maxA2: number;
}

export const DEFAULT_REALISATION: RealisationOptions = {
  extraSections: 2,
  fitLoHz: 10,
  fitHiHz: 20500,
  fitPoints: 240,
  loosePoints: 60,
  looseTopFraction: 0.98,
  looseMagnitudeDb: 3,
  iterations: 200,
  maxA2: 0.9995,
};

function fitGrids(options: RealisationOptions, sampleRateHz: number): { inBand: number[]; loose: number[] } {
  const top = Math.min(options.fitHiHz, 0.99 * (sampleRateHz / 2));
  const linear = Math.floor(options.fitPoints / 2);
  const inBand = [...logGrid(options.fitLoHz, top, options.fitPoints)];
  for (let i = 0; i < linear; i++) inBand.push(1000 + ((top - 1000) * i) / (linear - 1));
  const looseTop = options.looseTopFraction * (sampleRateHz / 2);
  const loose: number[] = [];
  if (looseTop > top) {
    for (let i = 1; i <= options.loosePoints; i++) loose.push(top + ((looseTop - top) * i) / options.loosePoints);
  }
  return { inBand, loose };
}

/** The audio-band error budget proposed in filters.md. */
export const ERROR_BUDGET = { maxMagDb: 0.1, maxPhaseDeg: 1 } as const;

/** The check grid: 200 log-spaced points, 20 Hz to 20 kHz. */
export function checkGrid(): number[] {
  return logGrid(20, 20000, 200);
}

/** A double zero at z = 1 when the analog numerator has a double zero at s = 0 (a high-pass). */
export function fixedNumeratorFor(tf: TransferFunction): number[] {
  return tf.num[0] === 0 && tf.num[1] === 0 ? [1, -2, 1] : [1];
}

/** Exact division of b by f (both ascending in z^-1); throws if f does not divide b. */
export function deflate(b: readonly number[], f: readonly number[]): number[] {
  const f0 = f[0];
  if (f0 === undefined || f0 === 0) throw new Error("deflate: divisor must have a non-zero constant term");
  const n = b.length - f.length + 1;
  if (n < 1) throw new Error("deflate: divisor degree exceeds dividend degree");
  const q: number[] = [];
  for (let i = 0; i < n; i++) {
    let acc = b[i] ?? 0;
    for (let j = 1; j < f.length && j <= i; j++) acc -= (f[j] ?? 0) * (q[i - j] ?? 0);
    q.push(acc / f0);
  }
  const scale = Math.max(...b.map((x) => Math.abs(x)));
  for (let i = n; i < b.length; i++) {
    let acc = b[i] ?? 0;
    for (let j = 0; j < f.length; j++) if (i - j < n && i - j >= 0) acc -= (f[j] ?? 0) * (q[i - j] ?? 0);
    if (Math.abs(acc) > 1e-9 * scale) throw new Error(`deflate: remainder ${acc} at power ${i}`);
  }
  return q;
}

/** Matched-Z poles: each analog pole s maps to z = e^{s/fs}. Returns A(z^-1), a[0] = 1. */
export function matchedPoles(tf: TransferFunction, sampleRateHz: number): number[] {
  const sRoots = roots([...tf.den].reverse());
  return fromRoots(sRoots.map((s) => {
    const m = Math.exp(s.re / sampleRateHz);
    return { re: m * Math.cos(s.im / sampleRateHz), im: m * Math.sin(s.im / sampleRateHz) };
  }));
}

/**
 * The optimiser's start, as second-order sections: matched-Z poles, the bilinear transform's
 * zeros, a real gain matching the analog response at 1 kHz, then identity sections.
 */
export function startingSections(
  tf: TransferFunction,
  sampleRateHz: number,
  extraSections: number,
  maxA2: number,
): SectionParameters[] {
  const fixed = fixedNumeratorFor(tf);
  const a = matchedPoles(tf, sampleRateHz);
  const den = quadraticFactors(a);
  const num = quadraticFactors(deflate(bilinear(tf, sampleRateHz).b, fixed));
  const zeros = num.factors.reduce<number[]>((acc, f) => polyMul(acc, f), [1]);
  const h = digitalResponse({ b: polyMul(fixed, zeros), a }, 1000, sampleRateHz);
  const t = response(tf, 1000);
  const sign = h.re * t.re + h.im * t.im < 0 ? -1 : 1;
  const gain = (sign * abs(t)) / abs(h);
  const count = Math.max(den.factors.length, num.factors.length) + extraSections;
  const out: SectionParameters[] = [];
  for (let i = 0; i < count; i++) {
    const d = den.factors[i] ?? [1, 0, 0];
    const nf = num.factors[i] ?? [1, 0, 0];
    const g = i === 0 ? gain : 1;
    const { u, v } = sectionFromDenominator(d[1], d[2], maxA2);
    out.push({ u, v, b: [nf[0] * g, nf[1] * g, nf[2] * g] });
  }
  return out;
}

export function designRealisation(
  tf: TransferFunction,
  sampleRateHz: number,
  options: RealisationOptions = DEFAULT_REALISATION,
): DigitalFilter {
  const fixedNumerator = fixedNumeratorFor(tf);
  const grids = fitGrids(options, sampleRateHz);
  const start = startingSections(tf, sampleRateHz, options.extraSections, options.maxA2);
  const sections = optimiseSections((f) => response(tf, f), sampleRateHz, start, {
    fixedNumerator,
    frequenciesHz: grids.inBand,
    looseFrequenciesHz: grids.loose,
    looseMagnitudeDb: options.looseMagnitudeDb,
    magnitudeBudgetDb: ERROR_BUDGET.maxMagDb,
    phaseBudgetDeg: ERROR_BUDGET.maxPhaseDeg,
    iterations: options.iterations,
    maxA2: options.maxA2,
  });
  // Stability is checked per section: the expanded product's coefficients round badly when
  // poles sit near the radius bound, while each section's check is exact to rounding.
  for (const s of sections) {
    const d = sectionDenominator(s, options.maxA2);
    if (!isStable(d)) throw new Error(`designRealisation: section [${d.join(", ")}] is not stable`);
  }
  const filter = sectionsToFilter(sections, fixedNumerator, options.maxA2);
  return filter;
}

/** The discrete realisation filters.md chooses: b, a in ascending powers of z^-1, a[0] = 1. */
export function discretise(tf: TransferFunction, sampleRateHz: number): { b: number[]; a: number[] } {
  return designRealisation(tf, sampleRateHz);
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

export function realisationError(
  tf: TransferFunction,
  sampleRateHz: number,
  frequenciesHz: readonly number[],
): { maxMagDb: number; maxPhaseDeg: number } {
  return filterError(tf, discretise(tf, sampleRateHz), sampleRateHz, frequenciesHz);
}

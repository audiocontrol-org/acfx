// The detector sensitivity variants: six fixed replacements of the detector's Estimated elements
// (the amplifier's finite-gain correction and the diode laws), each with its own run caches, and a
// probe of the control voltage the model settles to. Sensitivities only: not scored, not adopted,
// and not used to tune. No variant's parameters were chosen or adjusted to fit C1-C6.
//
// SFD108 restriction: Dn07's SFD108 law (in "exponential-all") is a stand-in model. No claim about
// the detector's absolute threshold may rest on it.
import { createBlockModel, type BlockObserver } from "@/block-sim";
import { BANDS_ON, runKey } from "@/c3-measure";
import type { CompressorOptions } from "@/compressor-sim";
import type { Band } from "@/detector";
import type { CurveCheck } from "@/plausibility-check";
import type { SettledRunner } from "@/plausibility-settled";
import { testSineVolts } from "@/settled-run";

export interface DetectorVariant {
  id: string;
  label: string;
  options: CompressorOptions;
  settledCacheLabel: string;
  c6CacheLabel: string;
}

/** The Estimated finite-gain correction on the ideal detector amplifier gain (detector.md). */
const GAIN_CORRECTION = 10 ** (-0.97 / 20);

export const DETECTOR_VARIANTS: readonly DetectorVariant[] = [
  {
    id: "block-model",
    label: "block model (PWL diodes, rectifier at 0.1 mA, ideal detector gain)",
    options: {},
    settledCacheLabel: "settled",
    c6CacheLabel: "c6",
  },
  {
    id: "gain-corrected",
    label: "detector amplifier gain -0.97 dB (Estimated finite gain), PWL diodes",
    options: { detectorGainScale: GAIN_CORRECTION },
    settledCacheLabel: "settled-detector-corrected",
    c6CacheLabel: "c6-detector-corrected",
  },
  {
    id: "exponential-rectifier",
    label: "exponential rectifier diodes (1N914 junction law), ideal detector gain",
    options: { diodeLaw: "exponential-rectifier" },
    settledCacheLabel: "settled-exponential-rectifier",
    c6CacheLabel: "c6-exponential-rectifier",
  },
  {
    id: "gain-corrected-exponential-rectifier",
    label: "detector amplifier gain -0.97 dB and exponential rectifier diodes",
    options: { detectorGainScale: GAIN_CORRECTION, diodeLaw: "exponential-rectifier" },
    settledCacheLabel: "settled-gain-exp-rectifier",
    c6CacheLabel: "c6-gain-exp-rectifier",
  },
  {
    id: "exponential-all",
    label: "exponential rectifier, pre-integrator pair (1N914) and integrator diodes (1N914; Dn07 SFD108 stand-in), ideal detector gain",
    options: { diodeLaw: "exponential-all" },
    settledCacheLabel: "settled-exponential-all",
    c6CacheLabel: "c6-exponential-all",
  },
  {
    id: "gain-corrected-exponential-all",
    label: "detector amplifier gain -0.97 dB and every detector diode exponential",
    options: { detectorGainScale: GAIN_CORRECTION, diodeLaw: "exponential-all" },
    settledCacheLabel: "settled-gain-exp-all",
    c6CacheLabel: "c6-gain-exp-all",
  },
];

/**
 * A runner for a sensitivity: stock and all-off run with the variant's options; studio-trick runs
 * reuse the baseline's, since only stock gain is reported.
 */
export function stockOnly(variant: SettledRunner, baseline: SettledRunner): SettledRunner {
  return {
    ...variant,
    run: (cfg, hz, lvl) => {
      if (cfg !== "studio-trick") return variant.run(cfg, hz, lvl);
      const r = baseline.run(cfg, hz, lvl);
      variant.runs.set(runKey(cfg, hz, lvl), r);
      return r;
    },
  };
}

/** The stock cells of a C3 gain check. */
export function stockGain(check: CurveCheck | undefined): CurveCheck {
  if (check === undefined) throw new Error("C3 produced no gain check");
  return { ...check, cells: check.cells.filter((c) => c.id.startsWith("stock ")) };
}

/** The mean error of a check's cells at a level (cell ids end "<level> dBV"). */
export function meanAt(check: CurveCheck, level: number): number {
  const errs: number[] = [];
  for (const c of check.cells) if (c.id.endsWith(` ${level} dBV`) && c.error !== null) errs.push(c.error);
  if (errs.length === 0) throw new Error(`no cells with an error at ${level} dBV in ${check.curve} ${check.quantity}`);
  return errs.reduce((x, y) => x + y, 0) / errs.length;
}

export interface BandControl {
  band: Band;
  meanVolts: number;
  lastWindowChangeVolts: number;
  /** AC RMS of the compressor input over the last 100 ms (the meanVolts window), about its window mean. */
  compressorInputRms: number;
}

const PROBE_SECONDS = 2;
const WINDOW_SECONDS = 0.1;

interface WindowSums {
  previous: number;
  last: number;
  /** The compressor input over the last window, in sample order. */
  inputs: Float64Array;
  filled: number;
}

/** AC RMS about the mean, in two passes: the mean, then the mean squared deviation. */
function acRms(x: Float64Array): number {
  let sum = 0;
  for (const v of x) sum += v;
  const mean = sum / x.length;
  let squares = 0;
  for (const v of x) squares += (v - mean) * (v - mean);
  return Math.sqrt(squares / x.length);
}

/**
 * The stock configuration run for 2 s from rest on a sine at levelDbv: each band's mean
 * controlVolts() over the last 100 ms, the change between the means of the last two 100 ms
 * windows (last minus the one before), and the AC RMS of each compressor's input over the last
 * 100 ms (observed as passed to the compressor; the observer changes no model output).
 */
export function controlVoltsAt(options: CompressorOptions, frequencyHz: number, levelDbv: number, sampleRateHz: number): BandControl[] {
  const n = Math.round(PROBE_SECONDS * sampleRateHz);
  const w = Math.round(WINDOW_SECONDS * sampleRateHz);
  const sums = new Map<Band, WindowSums>();
  let inLast = false;
  const observer: BlockObserver = {
    compressorInput(band: Band, x: number): void {
      if (!inLast) return;
      const s = sums.get(band);
      if (s === undefined) throw new Error(`no window sums for band ${band}`);
      if (s.filled >= s.inputs.length) throw new Error(`band ${band}: more compressor inputs than the ${s.inputs.length}-sample window`);
      s.inputs[s.filled++] = x;
    },
  };
  const model = createBlockModel({ bandsOn: BANDS_ON.stock }, sampleRateHz, options, observer);
  for (const c of model.compressors) sums.set(c.band, { previous: 0, last: 0, inputs: new Float64Array(w), filled: 0 });
  const input = testSineVolts(levelDbv, frequencyHz, sampleRateHz, 0, n);
  const one = new Float64Array(1);
  for (let i = 0; i < n; i++) {
    one[0] = input[i] ?? NaN;
    inLast = i >= n - w;
    model.process(one);
    const inPrevious = i >= n - 2 * w && i < n - w;
    if (!inPrevious && !inLast) continue;
    for (const c of model.compressors) {
      const s = sums.get(c.band);
      if (s === undefined) throw new Error(`no window sums for band ${c.band}`);
      if (inLast) s.last += c.controlVolts();
      else s.previous += c.controlVolts();
    }
  }
  return model.compressors.map((c) => {
    const s = sums.get(c.band);
    if (s === undefined) throw new Error(`no window sums for band ${c.band}`);
    if (s.filled !== w) throw new Error(`band ${c.band}: ${s.filled} compressor inputs observed, expected ${w}`);
    return {
      band: c.band,
      meanVolts: s.last / w,
      lastWindowChangeVolts: (s.last - s.previous) / w,
      compressorInputRms: acRms(s.inputs),
    };
  });
}

// The detector sensitivity variants: six fixed replacements of the detector's Estimated elements
// (the amplifier's finite-gain correction and the diode laws), and six more, one per existing
// variant, each with its base's options plus the detector's omitted elements (design
// 2026-12-14-a-type-encoder-detector-omissions-design.md §5); each with its own run caches. Also
// the rest-only controls (the elements plan's decision 4(b)), one per base, which are diagnostics
// and not variants. And a probe of the control voltage the model settles to. Sensitivities only:
// not scored, not adopted, and not used to tune. No variant's parameters were chosen or adjusted
// to fit C1-C6.
//
// SFD108 restriction: Dn07's SFD108 law (in "exponential-all") is a stand-in model. No claim about
// the detector's absolute threshold may rest on it.
import { acRms } from "@/ac-rms";
import { createBlockModel, type BlockObserver } from "@/block-sim";
import { BANDS_ON, runKey } from "@/c3-measure";
import type { CompressorOptions, DetectorSample } from "@/compressor-sim";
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
export const GAIN_CORRECTION = 10 ** (-0.97 / 20);

const EXISTING_VARIANTS: readonly DetectorVariant[] = [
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

/** Each existing variant's id and the cache stem its counterpart and rest-only control take. */
const CACHE_STEMS: readonly (readonly [string, string])[] = [
  ["block-model", "block-model"],
  ["gain-corrected", "gain-corrected"],
  ["exponential-rectifier", "exponential-rectifier"],
  ["gain-corrected-exponential-rectifier", "gain-exp-rectifier"],
  ["exponential-all", "exponential-all"],
  ["gain-corrected-exponential-all", "gain-exp-all"],
];

function stemOf(base: DetectorVariant): string {
  const found = CACHE_STEMS.find(([id]) => id === base.id);
  if (found === undefined) throw new Error(`detector variants: no cache stem for ${base.id}`);
  return found[1];
}

const ELEMENTS_SUFFIX = "-with-elements";
const ELEMENTS_LABEL = ", with the detector's omitted elements (control-line leak, Qn09 BC169 law with base current, two-anode rectifier with its bias path)";

/** The six existing variants, then each one's counterpart with the detector's omitted elements, in the design §5 order. */
export const DETECTOR_VARIANTS: readonly DetectorVariant[] = [
  ...EXISTING_VARIANTS,
  ...EXISTING_VARIANTS.map((base): DetectorVariant => ({
    id: `${base.id}${ELEMENTS_SUFFIX}`,
    label: `${base.label}${ELEMENTS_LABEL}`,
    options: { ...base.options, detectorElements: "card" },
    settledCacheLabel: `settled-${stemOf(base)}${ELEMENTS_SUFFIX}`,
    c6CacheLabel: `c6-${stemOf(base)}${ELEMENTS_SUFFIX}`,
  })),
];

/**
 * The rest-only controls (decision 4(b)): each base's options plus detectorRestPlacement "solved".
 * Diagnostics, not variants; their cache labels are used only if they are run in C3 and C6.
 */
export const REST_ONLY_CONTROLS: readonly DetectorVariant[] = EXISTING_VARIANTS.map((base): DetectorVariant => ({
  id: `${base.id}-rest-only`,
  label: `${base.label}, rest-only control (eb placed by the elements' solved rest; a diagnostic, not a variant)`,
  options: { ...base.options, detectorRestPlacement: "solved" },
  settledCacheLabel: `settled-${stemOf(base)}-rest-only`,
  c6CacheLabel: `c6-${stemOf(base)}-rest-only`,
}));

/** Each existing variant beside its counterpart with the detector's omitted elements, in the existing variants' order. */
export const ELEMENTS_PAIRS: readonly { base: DetectorVariant; withElements: DetectorVariant }[] = EXISTING_VARIANTS.map((base) => {
  const withElements = DETECTOR_VARIANTS.find((v) => v.id === `${base.id}${ELEMENTS_SUFFIX}`);
  if (withElements === undefined) throw new Error(`detector variants: no counterpart of ${base.id}`);
  return { base, withElements };
});

/**
 * The twelve variants in the reports' order (the elements plan, Task 11): each existing variant
 * followed by its counterpart with the elements, so each new variant is printed after its base.
 */
export const VARIANTS_BESIDE_BASES: readonly DetectorVariant[] = ELEMENTS_PAIRS.flatMap(({ base, withElements }) => [base, withElements]);

/** The base of a "-with-elements" variant; throws for an unknown id or a base id. */
export function baseVariantOf(id: string): DetectorVariant {
  if (!DETECTOR_VARIANTS.some((v) => v.id === id)) throw new Error(`detector variants: no variant ${id}`);
  if (!id.endsWith(ELEMENTS_SUFFIX)) throw new Error(`detector variants: ${id} is a base variant, with no base of its own`);
  const baseId = id.slice(0, -ELEMENTS_SUFFIX.length);
  const base = EXISTING_VARIANTS.find((v) => v.id === baseId);
  if (base === undefined) throw new Error(`detector variants: no base ${baseId} for ${id}`);
  return base;
}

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

/** The detector nodes the closed-loop probe reads (the model's tp67, tp66, tp65 and control line). */
export type StageNode = "tp67" | "tp66" | "tp65" | "line";
export const STAGE_NODES: readonly StageNode[] = ["tp67", "tp66", "tp65", "line"];

export interface BandStages {
  band: Band;
  /** AC RMS of the Thevenin mix w_in·x + w_out·y over the last 100 ms, about its window mean. */
  theveninMixRms: number;
  /** AC RMS of the amplifier's drive gain·mix over the last 100 ms, about its window mean. */
  driveRms: number;
  /** Each node's mean over the last 100 ms less the compressor's restVolts() (a rise in the model's frame). */
  rises: Record<StageNode, number>;
  /** Each node's last 100 ms mean less the mean of the 100 ms before. */
  lastWindowChanges: Record<StageNode, number>;
}

interface StageSums {
  previous: Record<StageNode, number>;
  last: Record<StageNode, number>;
  mix: Float64Array;
  drive: Float64Array;
  filled: number;
}

const zeroNodes = (): Record<StageNode, number> => ({ tp67: 0, tp66: 0, tp65: 0, line: 0 });

function addSample(into: Record<StageNode, number>, s: Readonly<DetectorSample>): void {
  into.tp67 += s.tp67;
  into.tp66 += s.tp66;
  into.tp65 += s.tp65;
  into.line += s.line;
}

/**
 * The controlVoltsAt run (the stock configuration for 2 s from rest on a sine at levelDbv, the
 * same windows) with the detector observer: each band's detector stages over the last 100 ms
 * (plan 2026-12-13-a-type-encoder-detector-stages-comparison, decision 3 (C)). The observer
 * changes no model output, so the line's rise plus the law's baselineControlV is controlVoltsAt's
 * mean.
 */
export function detectorStagesAt(options: CompressorOptions, frequencyHz: number, levelDbv: number, sampleRateHz: number): BandStages[] {
  const n = Math.round(PROBE_SECONDS * sampleRateHz);
  const w = Math.round(WINDOW_SECONDS * sampleRateHz);
  const sums = new Map<Band, StageSums>();
  let window: "none" | "previous" | "last" = "none";
  const observer: BlockObserver = {
    compressorInput(): void {},
    detector(band: Band, sample: Readonly<DetectorSample>): void {
      if (window === "none") return;
      const s = sums.get(band);
      if (s === undefined) throw new Error(`no stage sums for band ${band}`);
      if (window === "previous") {
        addSample(s.previous, sample);
        return;
      }
      if (s.filled >= s.mix.length) throw new Error(`band ${band}: more detector samples than the ${s.mix.length}-sample window`);
      addSample(s.last, sample);
      s.mix[s.filled] = sample.mix;
      s.drive[s.filled] = sample.drive;
      s.filled++;
    },
  };
  const model = createBlockModel({ bandsOn: BANDS_ON.stock }, sampleRateHz, options, observer);
  for (const c of model.compressors) {
    sums.set(c.band, { previous: zeroNodes(), last: zeroNodes(), mix: new Float64Array(w), drive: new Float64Array(w), filled: 0 });
  }
  const input = testSineVolts(levelDbv, frequencyHz, sampleRateHz, 0, n);
  const one = new Float64Array(1);
  for (let i = 0; i < n; i++) {
    one[0] = input[i] ?? NaN;
    window = i >= n - w ? "last" : i >= n - 2 * w ? "previous" : "none";
    model.process(one);
  }
  return model.compressors.map((c) => {
    const s = sums.get(c.band);
    if (s === undefined) throw new Error(`no stage sums for band ${c.band}`);
    if (s.filled !== w) throw new Error(`band ${c.band}: ${s.filled} detector samples observed, expected ${w}`);
    const rest = c.restVolts();
    const per = (f: (node: StageNode) => number): Record<StageNode, number> => ({ tp67: f("tp67"), tp66: f("tp66"), tp65: f("tp65"), line: f("line") });
    return {
      band: c.band,
      theveninMixRms: acRms(s.mix),
      driveRms: acRms(s.drive),
      rises: per((k) => s.last[k] / w - rest),
      lastWindowChanges: per((k) => (s.last[k] - s.previous[k]) / w),
    };
  });
}

// C6 (detector timing after a level step) on the block model's time domain, measured with
// c6-measure.ts. Each step is its own run from rest: the starting level held from 0 s to 2 s,
// the new level from 2 s to the 6 s stop, phase-continuous, rendered two samples past the stop.
// The envelope is perCycleEnvelope from the step to the stop; preSettled and settled follow
// the fixture's rule (two whole 20-cycle windows ending at the step, and at the stop, agree
// within 0.2%).
import { BANDS_ON, type Variant } from "@/c3-measure";
import {
  afterDriveTimes, compareC6, perCycleEnvelope, type AcfxC6Run, type C6Cell, type C6Comparison, type Crossing, type CrossingStatus,
} from "@/c6-measure";
import { c6FixtureCells } from "@/c6-fixture";
import { createBlockModel } from "@/block-sim";
import type { CompressorOptions } from "@/compressor-sim";
import { fixture } from "@/plausibility-ac";
import type { CellCheck, CurveCheck } from "@/plausibility-check";
import { openRunCache } from "@/run-cache";
import { SETTLE_RELATIVE, settledWindows } from "@/settled-run";

export const STEP_SECONDS = 2;
export const STOP_SECONDS = 6;

/** Pin 10 volts: L1 dBV before the step, L2 dBV from it, on the test scale. */
export function stepStimulus(fromDbv: number, toDbv: number, frequencyHz: number, sampleRateHz: number, samples: number): Float64Array {
  const out = new Float64Array(samples);
  const stepIndex = Math.round(STEP_SECONDS * sampleRateHz);
  const a1 = Math.SQRT2 * 10 ** (fromDbv / 20);
  const a2 = Math.SQRT2 * 10 ** (toDbv / 20);
  for (let i = 0; i < samples; i++) out[i] = (i < stepIndex ? a1 : a2) * Math.sin((2 * Math.PI * frequencyHz * i) / sampleRateHz);
  return out;
}

export function runC6Step(
  variant: Variant, frequencyHz: number, fromDbv: number, toDbv: number, sampleRateHz: number, options: CompressorOptions = {},
): AcfxC6Run {
  const n = Math.floor(STOP_SECONDS * sampleRateHz) + 4;
  const pin4 = createBlockModel({ bandsOn: BANDS_ON[variant] }, sampleRateHz, options).process(stepStimulus(fromDbv, toDbv, frequencyHz, sampleRateHz, n)).pin4;
  const env = perCycleEnvelope(pin4, sampleRateHz, frequencyHz, STEP_SECONDS, STOP_SECONDS);
  const pre = settledWindows(pin4, sampleRateHz, frequencyHz, STEP_SECONDS);
  const post = settledWindows(pin4, sampleRateHz, frequencyHz, STOP_SECONDS);
  return {
    times: afterDriveTimes(env, frequencyHz),
    preSettled: pre.relativeChange <= SETTLE_RELATIVE,
    settled: post.relativeChange <= SETTLE_RELATIVE,
  };
}

const STATUSES: readonly CrossingStatus[] = ["resolved", "instantaneous", "multiple", "none"];

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function parseCrossing(raw: unknown): Crossing {
  if (!isRecord(raw)) throw new Error("cached crossing is not an object");
  const status = STATUSES.find((s) => s === raw.status);
  const seconds = raw.seconds;
  if (status === undefined || (seconds !== null && typeof seconds !== "number")) throw new Error("cached crossing is malformed");
  return { seconds, status };
}

function parseC6Run(raw: unknown): AcfxC6Run {
  if (!isRecord(raw) || !isRecord(raw.times) || typeof raw.preSettled !== "boolean" || typeof raw.settled !== "boolean") {
    throw new Error("cached C6 run is malformed");
  }
  return { times: { t10: parseCrossing(raw.times.t10), t90: parseCrossing(raw.times.t90) }, preSettled: raw.preSettled, settled: raw.settled };
}

interface Record6 {
  variant: Variant;
  frequencyHz: number;
  sequence: string;
  step: string;
  fromDbv: number;
  toDbv: number;
}

function records(): Record6[] {
  const f = fixture("C6");
  const out: Record6[] = [];
  for (const s of f.series) {
    const variant = s.variant;
    if (variant !== "stock" && variant !== "studio-trick") throw new Error(`C6 variant ${variant} has no configuration`);
    const hz = s.coordinates.frequencyHz;
    if (hz === undefined) throw new Error(`C6 series ${s.label} has no frequency`);
    for (const row of s.rows) {
      const [sequence, step, from, to] = row;
      if (typeof sequence !== "string" || typeof step !== "string" || typeof from !== "number" || typeof to !== "number") {
        throw new Error(`C6 series ${s.label}: malformed row`);
      }
      out.push({ variant, frequencyHz: hz, sequence, step, fromDbv: from, toDbv: to });
    }
  }
  return out;
}

export interface C6Result {
  rateLabel: string;
  comparison: C6Comparison;
  check: CurveCheck;
  runs: Map<string, AcfxC6Run>;
}

/**
 * C6 at a rate: rateOf(frequencyHz) gives the render rate (48 kHz, or exactly 64 samples per
 * cycle). Every record of the fixture is run, eligible or not.
 */
export function checkC6(
  rateLabel: string, rateOf: (frequencyHz: number) => number, options: CompressorOptions = {}, cacheLabel = "c6",
): C6Result {
  const f = fixture("C6");
  const { cells, tolerance } = c6FixtureCells(f);
  if (tolerance.plusMinus === null) throw new Error("C6 has no ± tolerance");
  const cache = openRunCache(`${cacheLabel}-${rateLabel}`, parseC6Run);
  const runs = new Map<string, AcfxC6Run>();
  for (const r of records()) {
    const key = `${r.variant} ${r.frequencyHz} Hz ${r.sequence}/${r.step}`;
    const fs = rateOf(r.frequencyHz);
    runs.set(key, cache.getOrRun(`${key} @ ${fs}`, () => runC6Step(r.variant, r.frequencyHz, r.fromDbv, r.toDbv, fs, options)));
  }
  const comparison = compareC6(cells, runs);
  return { rateLabel, comparison, check: toCheck(cells, comparison, runs, tolerance.plusMinus), runs };
}

function toCheck(cells: readonly C6Cell[], cmp: C6Comparison, runs: ReadonlyMap<string, AcfxC6Run>, tol: number): CurveCheck {
  const out: CellCheck[] = [];
  for (const c of cells) {
    const acfxRun = runs.get(c.record);
    const acfxSeconds = acfxRun?.times[c.which].seconds ?? null;
    if (c.seconds === null) {
      out.push({ id: c.id, acfx: acfxSeconds, fixture: NaN, error: null, tolerance: null, aboveBandLimit: false, note: `excluded: ${c.excludedReason ?? ""}` });
      continue;
    }
    const e = cmp.errors.find((x) => x.cell === c.id);
    if (e !== undefined) {
      out.push({ id: c.id, acfx: acfxSeconds, fixture: c.seconds, error: e.percent, tolerance: tol, aboveBandLimit: false,
        note: `${e.cycles >= 0 ? "+" : ""}${e.cycles.toFixed(3)} cycles` });
      continue;
    }
    const m = cmp.mismatches.find((x) => x.startsWith(`${c.id}:`));
    if (m === undefined) throw new Error(`C6: cell ${c.id} is neither an error nor a mismatch`);
    out.push({ id: c.id, acfx: acfxSeconds, fixture: c.seconds, error: null, tolerance: tol, aboveBandLimit: false, note: `mismatch: ${m.slice(c.id.length + 2)}` });
  }
  return { curve: "C6", quantity: "afterDrive t10/t90 (percent of the fixture time)", unit: "%", cells: out };
}

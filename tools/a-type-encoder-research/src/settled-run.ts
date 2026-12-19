// Settled-level runs of the block model by the fixtures' settling rule (C3 and C4
// provenance.method.settling): 20-cycle windows; a point is settled when the AC RMS of the
// window ending at the stop and of the window 20 cycles earlier agree within 0.2%; the stop
// is 0.5 s, doubled to 1, 2 and 4 s until settled, trying only stops that hold at least 40
// cycles. A point still unsettled at 4 s is returned with settled false, never dropped.
//
// Each stop is moved down to the last whole-cycle boundary at or before it, so the windows
// are whole cycles [kT, (k+1)T] as in C6 (perCycleEnvelope's method). A window's AC RMS is the RMS of
// its 20 per-cycle AC RMS values (each cycle's own mean removed). The render runs from rest
// and continues to the next stop rather than restarting, which gives the same samples.
//
// The input is the test scale (validation-method.md): a level of L dBV is a sine of peak
// 10^(L/20) in sample units, and pin 10 volts are √2 times the sample value.
import { createBlockModel, type BlockConfig, type Taps } from "@/block-sim";
import type { CompressorOptions } from "@/compressor-sim";
import { POINTS_PER_CYCLE, WINDOW_CYCLES } from "@/c6-measure";

export const STOPS_SECONDS: readonly number[] = [0.5, 1, 2, 4];
export const SETTLE_RELATIVE = 0.002;
const MIN_CYCLES = 40;
/** Catmull-Rom reads two samples past the last point. */
const TAIL_SAMPLES = 3;

export interface SettledRun {
  gainDb: number;
  /** pin 4 AC RMS over the 20 cycles ending at the stop, volts. */
  outputRms: number;
  settled: boolean;
  relativeChange: number;
  stopSeconds: number;
}

/** Pin 10 volts of a level-L dBV sine on the test scale, samples [from, to). */
export function testSineVolts(levelDbv: number, frequencyHz: number, sampleRateHz: number, from: number, to: number): Float64Array {
  const peak = Math.SQRT2 * 10 ** (levelDbv / 20);
  const out = new Float64Array(to - from);
  for (let i = from; i < to; i++) out[i - from] = peak * Math.sin((2 * Math.PI * frequencyHz * i) / sampleRateHz);
  return out;
}

/**
 * AC RMS of one whole cycle [kT, (k+1)T], by the method of perCycleEnvelope (c6-measure.ts):
 * 64 phases (j + 0.5)·T/64 by 4-point Catmull-Rom interpolation, the cycle's mean removed.
 * Samples before 0 s are the model's rest, exactly 0 (the run starts from rest), so the first
 * cycle needs no earlier render; a sample past the end throws.
 */
export function cycleRms(samples: Float64Array, sampleRateHz: number, frequencyHz: number, k: number): number {
  const at = (i: number): number => {
    if (i < 0) return 0;
    const v = samples[i];
    if (v === undefined) throw new Error(`cycleRms: cycle ${k} needs sample ${i}, outside the ${samples.length} rendered`);
    return v;
  };
  const period = 1 / frequencyHz;
  const values = new Float64Array(POINTS_PER_CYCLE);
  let mean = 0;
  for (let j = 0; j < POINTS_PER_CYCLE; j++) {
    const x = (k * period + ((j + 0.5) * period) / POINTS_PER_CYCLE) * sampleRateHz;
    const i = Math.floor(x);
    const u = x - i;
    const p0 = at(i - 1);
    const p1 = at(i);
    const p2 = at(i + 1);
    const p3 = at(i + 2);
    const v = 0.5 * (2 * p1 + (p2 - p0) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u + (3 * p1 - p0 - 3 * p2 + p3) * u * u * u);
    values[j] = v;
    mean += v;
  }
  mean /= POINTS_PER_CYCLE;
  let sq = 0;
  for (const v of values) sq += (v - mean) * (v - mean);
  return Math.sqrt(sq / POINTS_PER_CYCLE);
}

/** AC RMS of `cycles` whole cycles ending at cycle boundary stopSeconds: the RMS of the per-cycle AC RMS values. */
export function windowRms(samples: Float64Array, sampleRateHz: number, frequencyHz: number, stopSeconds: number, cycles: number): number {
  const stopCycle = Math.round(stopSeconds * frequencyHz);
  if (Math.abs(stopCycle / frequencyHz - stopSeconds) > 1e-9) throw new Error(`windowRms: ${stopSeconds} s is not a cycle boundary`);
  if (stopCycle - cycles < 0) throw new Error(`windowRms: ${cycles} cycles do not fit before ${stopSeconds} s`);
  let s = 0;
  for (let k = stopCycle - cycles; k < stopCycle; k++) s += cycleRms(samples, sampleRateHz, frequencyHz, k) ** 2;
  return Math.sqrt(s / cycles);
}

/** Two adjacent 20-cycle windows ending at stopSeconds: the later's RMS and the relative change. */
export function settledWindows(samples: Float64Array, sampleRateHz: number, frequencyHz: number, stopSeconds: number): { rms: number; relativeChange: number } {
  const last = windowRms(samples, sampleRateHz, frequencyHz, stopSeconds, WINDOW_CYCLES);
  const earlier = windowRms(samples, sampleRateHz, frequencyHz, stopSeconds - WINDOW_CYCLES / frequencyHz, WINDOW_CYCLES);
  return { rms: last, relativeChange: Math.abs(last - earlier) / earlier };
}

/** The last whole-cycle boundary at or before t. */
export function cycleBoundaryAtOrBefore(t: number, frequencyHz: number): number {
  return Math.floor(t * frequencyHz + 1e-9) / frequencyHz;
}

function concat(a: Float64Array, b: Float64Array): Float64Array<ArrayBuffer> {
  const out = new Float64Array(a.length + b.length);
  out.set(a, 0);
  out.set(b, a.length);
  return out;
}

/** A settled-level run of one configuration at one level and frequency. */
export function settledRun(
  config: BlockConfig,
  frequencyHz: number,
  levelDbv: number,
  sampleRateHz: number,
  options: CompressorOptions = {},
): SettledRun {
  const model = createBlockModel(config, sampleRateHz, options);
  let pin4: Float64Array = new Float64Array(0);
  const stops = STOPS_SECONDS.filter((s) => s * frequencyHz >= MIN_CYCLES);
  if (stops.length === 0) throw new Error(`no stop holds ${MIN_CYCLES} cycles at ${frequencyHz} Hz`);
  let result: SettledRun | undefined;
  for (const nominal of stops) {
    const stop = cycleBoundaryAtOrBefore(nominal, frequencyHz);
    const need = Math.floor(stop * sampleRateHz) + TAIL_SAMPLES + 1;
    if (need > pin4.length) {
      const taps: Taps = model.process(testSineVolts(levelDbv, frequencyHz, sampleRateHz, pin4.length, need));
      pin4 = concat(pin4, taps.pin4);
    }
    const w = settledWindows(pin4, sampleRateHz, frequencyHz, stop);
    const inputRms = 10 ** (levelDbv / 20);
    result = {
      gainDb: 20 * Math.log10(w.rms / inputRms),
      outputRms: w.rms,
      settled: w.relativeChange <= SETTLE_RELATIVE,
      relativeChange: w.relativeChange,
      stopSeconds: stop,
    };
    if (result.settled) return result;
  }
  if (result === undefined) throw new Error("settledRun: no stop was run");
  return result;
}

// The C6 detector-timing measurement on the acfx side: the per-cycle AC RMS envelope, the
// afterDrive t10/t90 crossings, their validity and the comparison against the C6 fixture.
//
// The definitions are copied from audio-circuits (oletizi/audio-circuits) at
// a53fdee55c0750528b93aba15ee6fc7ce9d9c344 (the auditCommit):
//   tools/cat22-reference/timing.ts    envelope, classifyCrossing, windowMean, stepTimes,
//                                      validTime, STATUS_REASONS, RESOLUTION_CYCLES
//   tools/cat22-reference/c6-curve.ts  writerValidTime (the partner rule),
//                                      PARTNER_UNRESOLVED_REASON
// Differences, all stated in docs/a-type-encoder/research/validation-method.md ("C6"):
//   - the window: audio-circuits renders exactly 64 points per cycle and resamples each cycle
//     onto 64 points, ends included, by linear interpolation, then integrates by the
//     trapezoid rule. Here the samples come at the acfx sample rate, so each cycle [kT, (k+1)T]
//     is resampled at the 64 phases (j + 0.5) T / 64 by 4-point Catmull-Rom interpolation and
//     its AC RMS (mean removed) is the RMS over those 64 values;
//   - only afterDrive is measured (C6's basis); raw, which times the drive step, is not;
//   - "no change after the drive" is returned as status none for both thresholds, not
//     thrown, so the missing-result rule can report it as a mismatch;
//   - settling flags are not part of validTime: the acfx stimulus holds each level as the
//     reference does, and settling is reported beside the times (validation-method.md).

export const POINTS_PER_CYCLE = 64;
export const WINDOW_CYCLES = 20;
export const RESOLUTION_CYCLES = 3;
const EDGE_CYCLES = 1e-9;
const STEP_ALIGNMENT_SECONDS = 1e-9;
const THRESHOLDS = { t10: 0.1, t90: 0.9 } as const;

export type Threshold = keyof typeof THRESHOLDS;
export type CrossingStatus = "resolved" | "instantaneous" | "multiple" | "none";

export interface Crossing {
  seconds: number | null;
  status: CrossingStatus;
}

export interface AfterDriveTimes {
  t10: Crossing;
  t90: Crossing;
}

export interface CycleEnvelope {
  /** Cycle midpoints, seconds relative to the step. */
  times: Float64Array;
  /** Each cycle's AC RMS. */
  rms: Float64Array;
}

export type TimeValidity = { valid: true; seconds: number } | { valid: false; reason: string };

export const PARTNER_UNRESOLVED_REASON =
  "resolution-limited: partner crossing not resolved and time under 3 cycles after the step";

const STATUS_REASONS: Readonly<Record<Exclude<CrossingStatus, "resolved">, string>> = {
  instantaneous: "instantaneous (crossed in the first cycle: the direct-path drive change, not detector motion)",
  multiple: "multiple (crossed more than once: overshoot or ringing)",
  none: "none (never crossed before the stop, or no change after the drive)",
};

const PARTNER: Readonly<Record<Threshold, Threshold>> = { t10: "t90", t90: "t10" };

function positive(value: number, label: string): void {
  if (!Number.isFinite(value) || value <= 0) throw new Error(`${label} must be finite and greater than zero, got ${value}`);
}

function sampleAt(samples: Float64Array, index: number, window: number): number {
  const v = samples[index];
  if (v === undefined) {
    throw new Error(`perCycleEnvelope: cycle ${window} needs sample ${index}, outside the array of ${samples.length}`);
  }
  return v;
}

/** 4-point Catmull-Rom interpolation of the samples at fractional index x. */
function catmullRom(samples: Float64Array, x: number, window: number): number {
  const i = Math.floor(x);
  const u = x - i;
  const p0 = sampleAt(samples, i - 1, window);
  const p1 = sampleAt(samples, i, window);
  const p2 = sampleAt(samples, i + 1, window);
  const p3 = sampleAt(samples, i + 2, window);
  return 0.5 * (2 * p1 + (p2 - p0) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u + (3 * p1 - p0 - 3 * p2 + p3) * u * u * u);
}

/**
 * The per-cycle AC RMS envelope: one value per whole cycle [kT, (k+1)T] (sample 0 at 0 s), for
 * every cycle the interpolation can reach (from 1/fs to (N - 2)/fs), each placed at its
 * midpoint, counted from the step.
 */
export function perCycleEnvelope(
  samples: Float64Array, sampleRateHz: number, frequencyHz: number, stepSeconds: number,
): CycleEnvelope {
  positive(sampleRateHz, "perCycleEnvelope: sampleRateHz");
  positive(frequencyHz, "perCycleEnvelope: frequencyHz");
  if (frequencyHz >= sampleRateHz / 2) {
    throw new Error(`perCycleEnvelope: ${frequencyHz} Hz is not below Nyquist at ${sampleRateHz} Hz`);
  }
  const period = 1 / frequencyHz;
  const stepCycle = Math.round(stepSeconds * frequencyHz);
  if (!Number.isFinite(stepSeconds) || Math.abs(stepSeconds - stepCycle * period) > STEP_ALIGNMENT_SECONDS) {
    throw new Error(`perCycleEnvelope: the step at ${stepSeconds} s is not a multiple of the period ${period} s within 1e-9 s`);
  }
  const first = Math.ceil(frequencyHz / sampleRateHz - EDGE_CYCLES);
  const end = Math.floor(((samples.length - 2) * frequencyHz) / sampleRateHz + EDGE_CYCLES);
  if (stepCycle < first || stepCycle >= end) {
    throw new Error(`perCycleEnvelope: the first cycle after the step (cycle ${stepCycle}) needs samples outside the array `
      + `(whole cycles ${first} to ${end - 1} are reachable from ${samples.length} samples at ${sampleRateHz} Hz)`);
  }
  const count = end - first;
  const times = new Float64Array(count);
  const rms = new Float64Array(count);
  const values = new Float64Array(POINTS_PER_CYCLE);
  for (let k = first; k < end; k++) {
    let mean = 0;
    for (let j = 0; j < POINTS_PER_CYCLE; j++) {
      const t = k * period + ((j + 0.5) * period) / POINTS_PER_CYCLE;
      const v = catmullRom(samples, t * sampleRateHz, k);
      values[j] = v;
      mean += v;
    }
    mean /= POINTS_PER_CYCLE;
    let square = 0;
    for (const v of values) square += (v - mean) * (v - mean);
    times[k - first] = (k - stepCycle + 0.5) * period;
    rms[k - first] = Math.sqrt(square / POINTS_PER_CYCLE);
  }
  return { times, rms };
}

/** One threshold over a progress sequence; progress[0] is the first whole cycle after the step. */
export function classifyCrossing(progress: readonly number[], offsets: readonly number[], threshold: number): Crossing {
  const p0 = progress[0];
  if (progress.length !== offsets.length || p0 === undefined) {
    throw new Error(`classifyCrossing: ${progress.length} progress values against ${offsets.length} offsets`);
  }
  if (p0 >= threshold) return { status: "instantaneous", seconds: null };
  const crossings: number[] = [];
  for (let k = 1; k < progress.length; k++) {
    const before = progress[k - 1];
    const after = progress[k];
    const o0 = offsets[k - 1];
    const o1 = offsets[k];
    if (before === undefined || after === undefined || o0 === undefined || o1 === undefined) {
      throw new Error(`classifyCrossing: index ${k} out of range`);
    }
    if ((before >= threshold) === (after >= threshold)) continue;
    crossings.push(o0 + ((threshold - before) / (after - before)) * (o1 - o0));
  }
  const firstCrossing = crossings[0];
  if (firstCrossing === undefined) return { status: "none", seconds: null };
  return { status: crossings.length === 1 ? "resolved" : "multiple", seconds: firstCrossing };
}

/**
 * afterDrive t10 and t90: 10% and 90% of the change from the first whole cycle after the step
 * to the final value (the mean of the last 20 cycles), seconds from the step.
 */
export function afterDriveTimes(env: CycleEnvelope, frequencyHz: number): AfterDriveTimes {
  positive(frequencyHz, "afterDriveTimes: frequencyHz");
  if (env.times.length !== env.rms.length) {
    throw new Error(`afterDriveTimes: ${env.times.length} times against ${env.rms.length} values`);
  }
  const period = 1 / frequencyHz;
  const offsets: number[] = [];
  const values: number[] = [];
  env.times.forEach((t, i) => {
    const v = env.rms[i];
    if (v === undefined) throw new Error(`afterDriveTimes: no value at index ${i}`);
    if (t - period / 2 >= -EDGE_CYCLES * period) {
      offsets.push(t);
      values.push(v);
    }
  });
  if (values.length < 2 * WINDOW_CYCLES) {
    throw new Error(`afterDriveTimes: ${values.length} whole cycles after the step; need ${2 * WINDOW_CYCLES}`);
  }
  const final = values.slice(-WINDOW_CYCLES).reduce((a, b) => a + b, 0) / WINDOW_CYCLES;
  const firstAfter = values[0];
  if (firstAfter === undefined) throw new Error("afterDriveTimes: empty post-step envelope");
  if (firstAfter === final) {
    return { t10: { seconds: null, status: "none" }, t90: { seconds: null, status: "none" } };
  }
  const progress = values.map((v) => (v - firstAfter) / (final - firstAfter));
  return {
    t10: classifyCrossing(progress, offsets, THRESHOLDS.t10),
    t90: classifyCrossing(progress, offsets, THRESHOLDS.t90),
  };
}

/**
 * One afterDrive time, when it is valid: resolved, not resolution-limited (a resolved
 * t90 - t10 under 3 cycles), and not excluded by the partner rule (partner not resolved and
 * the time under 3 cycles after the step).
 */
export function validTime(times: AfterDriveTimes, which: Threshold, frequencyHz: number): TimeValidity {
  positive(frequencyHz, "validTime: frequencyHz");
  const crossing = times[which];
  const label = `afterDrive ${which}`;
  if (crossing.status !== "resolved") return { valid: false, reason: `${label} is ${STATUS_REASONS[crossing.status]}` };
  if (crossing.seconds === null) throw new Error(`validTime: a resolved ${label} has no seconds`);
  const partner = times[PARTNER[which]];
  if (partner.status === "resolved") {
    if (partner.seconds === null) throw new Error(`validTime: a resolved afterDrive ${PARTNER[which]} has no seconds`);
    if (Math.abs(partner.seconds - crossing.seconds) * frequencyHz < RESOLUTION_CYCLES) {
      return { valid: false, reason: `${label}: resolution-limited (t90 - t10 under ${RESOLUTION_CYCLES} cycles)` };
    }
  } else if (crossing.seconds * frequencyHz < RESOLUTION_CYCLES) {
    return { valid: false, reason: `${label}: ${PARTNER_UNRESOLVED_REASON}` };
  }
  return { valid: true, seconds: crossing.seconds };
}

/** One afterDrive cell of the C6 fixture. */
export interface C6Cell {
  /** e.g. "stock 1000 Hz up20/away afterDrive t10". */
  id: string;
  /** The acfx run that answers it, e.g. "stock 1000 Hz up20/away". */
  record: string;
  which: Threshold;
  step: "away" | "back";
  frequencyHz: number;
  /** The fixture's time, or null where the fixture holds none. */
  seconds: number | null;
  /** Why the fixture's time is null; null where it holds a time. */
  excludedReason: string | null;
}

export interface C6Comparison {
  eligible: { away: number; back: number };
  mismatches: string[];
  excluded: { cell: string; reason: string }[];
  /** Signed: (acfx - fixture) / fixture in percent, and (acfx - fixture) in cycles of the test frequency. */
  errors: { cell: string; percent: number; cycles: number }[];
}

/**
 * Every non-null fixture cell is eligible and must get a valid acfx time; one that does not is
 * a mismatch, never dropped. Null fixture cells are excluded, with their reason.
 */
export function compareC6(fixtureCells: readonly C6Cell[], acfxTimes: ReadonlyMap<string, AfterDriveTimes>): C6Comparison {
  const out: C6Comparison = { eligible: { away: 0, back: 0 }, mismatches: [], excluded: [], errors: [] };
  for (const cell of fixtureCells) {
    if (cell.seconds === null) {
      if (cell.excludedReason === null) throw new Error(`compareC6: fixture cell ${cell.id} is null with no reason`);
      out.excluded.push({ cell: cell.id, reason: cell.excludedReason });
      continue;
    }
    if (cell.seconds <= 0) throw new Error(`compareC6: fixture cell ${cell.id} holds a non-positive time ${cell.seconds}`);
    out.eligible[cell.step] += 1;
    const acfx = acfxTimes.get(cell.record);
    if (acfx === undefined) {
      throw new Error(`compareC6: no acfx result for run "${cell.record}" (cell ${cell.id}); every eligible cell needs a run`);
    }
    const v = validTime(acfx, cell.which, cell.frequencyHz);
    if (!v.valid) {
      out.mismatches.push(`${cell.id}: ${v.reason}`);
      continue;
    }
    out.errors.push({
      cell: cell.id,
      percent: (100 * (v.seconds - cell.seconds)) / cell.seconds,
      cycles: (v.seconds - cell.seconds) * cell.frequencyHz,
    });
  }
  return out;
}

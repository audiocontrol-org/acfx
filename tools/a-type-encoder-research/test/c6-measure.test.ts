import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import { FIXTURE_DIR, loadFixture } from "@/fixtures";
import {
  afterDriveTimes,
  compareC6,
  perCycleEnvelope,
  validTime,
  type AcfxC6Run,
  type AfterDriveTimes,
  type C6Cell,
} from "@/c6-measure";
import { c6FixtureCells } from "@/c6-fixture";

/** A sine whose amplitude holds at `before` until the step, then moves exponentially to `after`. */
function steppedSine(
  sampleRateHz: number, frequencyHz: number, stepSeconds: number, stopSeconds: number,
  before: number, after: number, tauSeconds: number, samplesPastStop = 0,
): Float64Array {
  const n = Math.floor(stopSeconds * sampleRateHz) + 1 + samplesPastStop;
  const out = new Float64Array(n);
  for (let i = 0; i < n; i++) {
    const t = i / sampleRateHz;
    const a = t < stepSeconds ? before : after + (before - after) * Math.exp(-(t - stepSeconds) / tauSeconds);
    out[i] = a * Math.SQRT2 * Math.sin(2 * Math.PI * frequencyHz * t);
  }
  return out;
}

function seconds(c: { seconds: number | null }): number {
  if (c.seconds === null) throw new Error("expected a time");
  return c.seconds;
}

const T10 = (tau: number): number => tau * Math.log(1 / 0.9);
const T90 = (tau: number): number => tau * Math.log(10);

describe("c6-measure", () => {
  test("exponential envelope", () => {
    const f = 1000;
    const tau = 0.01;
    const step = 0.1;
    const x = steppedSine(48000, f, step, 0.5, 0.1, 1, tau, 2);
    const env = perCycleEnvelope(x, 48000, f, step, 0.5);
    const times = afterDriveTimes(env, f);
    expect(times.t10.status).toBe("resolved");
    expect(times.t90.status).toBe("resolved");
    expect(Math.abs(seconds(times.t10) - T10(tau))).toBeLessThan(1 / f);
    expect(Math.abs(seconds(times.t90) - T90(tau))).toBeLessThan(1 / f);
  });

  test("overshoot gives multiple", () => {
    const f = 1000;
    const times: number[] = [];
    const rms: number[] = [];
    for (let k = -20; k < 200; k++) {
      const t = (k + 0.5) / f;
      times.push(t);
      // Ringing about the final value 1: crosses 0.9 more than once.
      rms.push(t < 0 ? 0 : 1 - Math.exp(-t / 0.02) * Math.cos(2 * Math.PI * 25 * t));
    }
    const out = afterDriveTimes({ times: Float64Array.from(times), rms: Float64Array.from(rms) }, f);
    expect(out.t90.status).toBe("multiple");
  });

  test("partner rule", () => {
    const times: AfterDriveTimes = {
      t10: { seconds: 0.002, status: "resolved" },
      t90: { seconds: null, status: "none" },
    };
    const v = validTime(times, "t10", 1000);
    expect(v.valid).toBe(false);
    if (v.valid) throw new Error("unreachable");
    expect(v.reason.endsWith("partner crossing not resolved and time under 3 cycles after the step")).toBe(true);
  });

  const cell = (seconds: number | null, which: "t10" | "t90" = "t10", excludedReason: string | null = null): C6Cell => ({
    id: `stock 1000 Hz up20/away afterDrive ${which}`,
    record: "stock 1000 Hz up20/away",
    which,
    step: "away",
    frequencyHz: 1000,
    seconds,
    excludedReason,
  });

  const RECORD = "stock 1000 Hz up20/away";
  const settledRun = (times: AfterDriveTimes): AcfxC6Run => ({ times, preSettled: true, settled: true });
  const RESOLVED: AfterDriveTimes = { t10: { seconds: 0.0008, status: "resolved" }, t90: { seconds: 0.016, status: "resolved" } };

  test("missing acfx result is a mismatch", () => {
    const acfx = new Map<string, AcfxC6Run>([
      [RECORD, settledRun({ t10: { seconds: null, status: "none" }, t90: { seconds: null, status: "none" } })],
    ]);
    const r = compareC6([cell(0.02)], acfx);
    expect(r.mismatches.length).toBe(1);
    expect(r.errors.length).toBe(0);
    expect(r.eligible).toEqual({ away: 1, back: 0 });
  });

  test("an unsettled acfx run with resolved crossings is a mismatch, not an error", () => {
    for (const [preSettled, settled, which] of [[false, true, "pre-step"], [true, false, "post-step"]] as const) {
      const acfx = new Map<string, AcfxC6Run>([[RECORD, { times: RESOLVED, preSettled, settled }]]);
      const r = compareC6([cell(0.00074)], acfx);
      expect(r.errors).toEqual([]);
      expect(r.mismatches).toEqual([`${RECORD} afterDrive t10: afterDrive t10: the acfx run's ${which} level did not settle`]);
      expect(r.eligible).toEqual({ away: 1, back: 0 });
    }
  });

  test("null fixture cell is excluded, not a mismatch", () => {
    const acfx = new Map<string, AcfxC6Run>();
    const r = compareC6([cell(null, "t90", "afterDrive t90 is multiple")], acfx);
    expect(r.mismatches.length).toBe(0);
    expect(r.errors.length).toBe(0);
    expect(r.excluded).toEqual([{ cell: "stock 1000 Hz up20/away afterDrive t90", reason: "afterDrive t90 is multiple" }]);
    expect(r.eligible).toEqual({ away: 0, back: 0 });
  });

  test("sub-cycle time reports cycles", () => {
    const acfx = new Map<string, AcfxC6Run>([[RECORD, settledRun(RESOLVED)]]);
    const r = compareC6([cell(0.00074)], acfx);
    expect(r.mismatches).toEqual([]);
    const e = r.errors[0];
    if (e === undefined) throw new Error("no error row");
    expect(e.percent).toBeCloseTo(8.108, 2);
    expect(e.cycles).toBeCloseTo(0.06, 6);
  });

  test("an acfx record absent from the results throws", () => {
    expect(() => compareC6([cell(0.02)], new Map())).toThrow(/no acfx result/);
  });

  test("step off a cycle boundary throws", () => {
    const x = steppedSine(48000, 1000, 0.1, 0.5, 0.1, 1, 0.01);
    expect(() => perCycleEnvelope(x, 48000, 1000, 0.1004)).toThrow(/multiple of the period/);
  });

  test("a render ending at the stop throws; two samples past it give the 20 cycles ending at the stop", () => {
    const f = 1000;
    const short = steppedSine(48000, f, 2, 6, 0.1, 1, 0.01);
    expect(short.length).toBe(Math.floor(6 * 48000) + 1);
    expect(() => perCycleEnvelope(short, 48000, f, 2, 6)).toThrow(/outside the array/);
    expect(() => perCycleEnvelope(short, 48000, f, 2)).toThrow(/outside the array/);
    const env = perCycleEnvelope(steppedSine(48000, f, 2, 6, 0.1, 1, 0.01, 2), 48000, f, 2, 6);
    expect(env.times.length).toBe(4000);
    expect(env.times[0]).toBeCloseTo(0.0005, 12);
    // The last window is [5.999, 6] s: its midpoint is 3.9995 s after the step.
    expect(env.times[3999]).toBeCloseTo(3.9995, 9);
    // The final value, the mean of the last 20 cycles, is the settled level 1 V RMS.
    const last20 = Array.from(env.rms.slice(-20));
    expect(Math.abs(last20.reduce((a, b) => a + b, 0) / 20 - 1)).toBeLessThan(1e-4);
  });

  test("fractional cycles at 5 kHz and 48 kHz", () => {
    const f = 5000;
    const tau = 0.005;
    const step = 2;
    const stop = 2.25;
    const render = (fs: number): Float64Array => steppedSine(fs, f, step, stop, 0.1, 1, tau, 2);
    const at48 = afterDriveTimes(perCycleEnvelope(render(48000), 48000, f, step, stop), f);
    const at320 = afterDriveTimes(perCycleEnvelope(render(320000), 320000, f, step, stop), f);
    for (const which of ["t10", "t90"] as const) {
      expect(at48[which].status).toBe("resolved");
      expect(at320[which].status).toBe("resolved");
      const a = seconds(at48[which]);
      const b = seconds(at320[which]);
      expect(Math.abs(a - b) / b).toBeLessThan(0.01);
      expect(Math.abs(a - b) * f).toBeLessThan(0.05);
    }
    expect(Math.abs(seconds(at320.t10) - T10(tau))).toBeLessThan(1 / f);
    expect(Math.abs(seconds(at320.t90) - T90(tau))).toBeLessThan(1 / f);
  });

  test("reads the vendored C6 cells with their tolerance", () => {
    const fx = loadFixture(join(FIXTURE_DIR, "C6.json"));
    const { cells, tolerance } = c6FixtureCells(fx);
    expect(tolerance.unit).toBe("percent");
    expect(cells.length).toBe(64);
    const eligible = cells.filter((c) => c.seconds !== null);
    expect(eligible.filter((c) => c.step === "away").length).toBe(10);
    expect(eligible.filter((c) => c.step === "back").length).toBe(8);
    for (const c of cells) {
      if (c.seconds === null) expect(c.excludedReason).not.toBeNull();
      else expect(c.excludedReason).toBeNull();
    }
  });
});

import { beforeAll, describe, expect, test } from "bun:test";
import { abs, arg, div } from "@/analog";
import { createBlockModel, simulate, smallSignal } from "@/block-sim";
import { c3Boost, measureC3Cell, runKey, type SettledRun } from "@/c3-measure";
import { output2Gain } from "@/output-sum";

const FS = 48000;
const ALL_ON = [true, true, true, true] as const;
const ALL_OFF = [false, false, false, false] as const;

function sine(volts: number, frequencyHz: number, seconds: number): Float64Array {
  const n = Math.round(seconds * FS);
  const out = new Float64Array(n);
  for (let i = 0; i < n; i++) out[i] = Math.SQRT2 * volts * Math.sin((2 * Math.PI * frequencyHz * i) / FS);
  return out;
}

/** RMS over the last whole number of samples spanning 20 cycles of 1 kHz at 48 kHz (960 samples). */
function tailRms(x: Float64Array, samples: number): number {
  let s = 0;
  for (let i = x.length - samples; i < x.length; i++) s += (x[i] ?? 0) ** 2;
  return Math.sqrt(s / samples);
}

/**
 * On an empty .design-cache.json the 48 kHz filter designs take minutes (162 s measured), far
 * beyond bun's 5 s default. They are built here once, with their own timeout, so no test
 * below times out on a cold cache.
 */
const COLD_DESIGN_TIMEOUT_MS = 900_000;

describe("block model", () => {
  beforeAll(() => {
    // Rendering every band at 48 kHz realises the input low-pass and all four band filters.
    simulate({ bandsOn: ALL_ON }, new Float64Array(16), FS);
  }, COLD_DESIGN_TIMEOUT_MS);

  test("block-sim at low level is linear", () => {
    const vin = 10 ** (-80 / 20);
    const taps = simulate({ bandsOn: ALL_ON }, sine(vin, 1000, 0.5), FS);
    const measured = 20 * Math.log10(tailRms(taps.pin4, 960) / vin);
    const ac = smallSignal({ bandsOn: ALL_ON }, [1000]).pin4[0];
    if (ac === undefined) throw new Error("no small-signal point");
    expect(Math.abs(measured - 20 * Math.log10(abs(ac)))).toBeLessThan(0.05);
  });

  test("bands off leaves only the direct branch", () => {
    const taps = simulate({ bandsOn: ALL_OFF }, sine(0.1, 1000, 0.05), FS);
    const a = output2Gain();
    let worstPin8 = 0;
    let worstPin4 = 0;
    for (let i = 0; i < taps.pin4.length; i++) {
      worstPin8 = Math.max(worstPin8, Math.abs(taps.pin8[i] ?? NaN));
      worstPin4 = Math.max(worstPin4, Math.abs((taps.pin4[i] ?? NaN) - a * (taps.tp33[i] ?? NaN)));
    }
    expect(worstPin8).toBeLessThanOrEqual(1e-12);
    expect(worstPin4).toBeLessThanOrEqual(1e-9);
    const ac = smallSignal({ bandsOn: ALL_OFF }, [1000]);
    const p8 = ac.pin8[0];
    const p4 = ac.pin4[0];
    const t33 = ac.tp33[0];
    if (p8 === undefined || p4 === undefined || t33 === undefined) throw new Error("no small-signal point");
    expect(abs(p8)).toBeLessThanOrEqual(1e-12);
    expect(abs(div(p4, t33)) - a).toBeLessThan(1e-9);
  });

  test("C2 taps are separate", () => {
    const ac = smallSignal({ bandsOn: ALL_ON }, [1000]);
    const t33 = ac.tp33[0];
    const p8 = ac.pin8[0];
    const p4 = ac.pin4[0];
    if (t33 === undefined || p8 === undefined || p4 === undefined) throw new Error("no small-signal point");
    const viaPin8 = (arg(div(t33, p8)) * 180) / Math.PI;
    const viaPin4 = (arg(div(t33, p4)) * 180) / Math.PI;
    // The two phases differ by about 0.3 deg at 1 kHz; merged branches would make them equal.
    expect(Math.abs(viaPin8 - viaPin4)).toBeGreaterThan(0.1);
  });

  test("observer does not change the model", () => {
    const input = sine(10 ** (-40 / 20), 1000, 0.2);
    const plain = createBlockModel({ bandsOn: ALL_ON }, FS);
    const seen: number[] = [];
    const observed = createBlockModel({ bandsOn: ALL_ON }, FS, {}, { compressorInput: (_band, x) => seen.push(x) });
    const chunk = 480;
    for (let start = 0; start < input.length; start += chunk) {
      const part = input.subarray(start, Math.min(input.length, start + chunk));
      const a = plain.process(part);
      const b = observed.process(part);
      expect(Array.from(b.tp33)).toEqual(Array.from(a.tp33));
      expect(Array.from(b.pin8)).toEqual(Array.from(a.pin8));
      expect(Array.from(b.pin4)).toEqual(Array.from(a.pin4));
      expect(observed.compressors.map((c) => c.controlVolts())).toEqual(plain.compressors.map((c) => c.controlVolts()));
    }
    // One call per sample per running compressor.
    expect(seen.length).toBe(input.length * 4);
  });

  test("all-off baseline is generated", () => {
    const cell = measureC3Cell("stock", 1000, -60, FS);
    const allOff = cell.runs.get(runKey("all-off", 1000, -60));
    const stock = cell.runs.get(runKey("stock", 1000, -60));
    if (allOff === undefined || stock === undefined) throw new Error("the C3 routine did not run both configurations");
    expect(cell.boostDb).toBeCloseTo(stock.gainDb - allOff.gainDb, 12);
    const withoutAllOff = new Map<string, SettledRun>([[runKey("stock", 1000, -60), stock]]);
    expect(() => c3Boost(withoutAllOff, "stock", 1000, -60)).toThrow();
  });
});

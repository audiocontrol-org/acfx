import { beforeAll, describe, expect, test } from "bun:test";
import { createHash } from "node:crypto";
import { abs, arg, div } from "@/analog";
import { createBlockModel, simulate, smallSignal } from "@/block-sim";
import { c3Boost, measureC3Cell, runKey, type SettledRun } from "@/c3-measure";
import type { DetectorSample } from "@/compressor-sim";
import { amplifierGain, type Band } from "@/detector";
import { detectorCircuit, restLevel } from "@/detector-step";
import { DETECTOR_VARIANTS } from "@/detector-variants";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { output2Gain } from "@/output-sum";
import { testSineVolts } from "@/settled-run";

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

/** Timeout for the tests that run every detector variant (exponential-all is the slow one). */
const VARIANTS_TIMEOUT_MS = 300_000;

const GOLDEN_FS = 48000;

/** tp33, pin8, pin4 and the four control voltages per sample, over 0.05 s of a 1 kHz sine at levelDbv. */
function blockOutputs(variantIndex: number, levelDbv: number): Float64Array {
  const v = DETECTOR_VARIANTS[variantIndex];
  if (v === undefined) throw new Error(`no variant ${variantIndex}`);
  const n = Math.round(0.05 * GOLDEN_FS);
  const model = createBlockModel({ bandsOn: [true, true, true, true] }, GOLDEN_FS, v.options);
  const input = testSineVolts(levelDbv, 1000, GOLDEN_FS, 0, n);
  const out = new Float64Array(7 * n);
  const one = new Float64Array(1);
  for (let i = 0; i < n; i++) {
    one[0] = input[i] ?? NaN;
    const t = model.process(one);
    out.set([t.tp33[0] ?? NaN, t.pin8[0] ?? NaN, t.pin4[0] ?? NaN, ...model.compressors.map((c) => c.controlVolts())], 7 * i);
  }
  return out;
}

function sha256(x: Float64Array): string {
  return createHash("sha256").update(new Uint8Array(x.buffer, x.byteOffset, x.byteLength)).digest("hex");
}

/**
 * Recorded by blockOutputs before the detector's stage voltages were returned and observed (at
 * 41bb7ca). Any change to a bit of a tap or a control voltage, under any variant, moves a hash.
 */
const RECORDED_BLOCK_SHA256: readonly { variant: string; levelDbv: number; sha256: string }[] = [
  { variant: "block-model", levelDbv: -40, sha256: "4ee35e111e6eebc1dd5329ed15cbf2ccc1d43dc8e154bd8f864cc9c9193d7f50" },
  { variant: "block-model", levelDbv: -20, sha256: "bb51d91d2c6eaa0135186cc7df0ee7059eb1b90f77c7f992bde04763f2451215" },
  { variant: "gain-corrected", levelDbv: -40, sha256: "97635cee8a25e291a021a72db079e8344ad8f4d40551191df1958a00bbf8613f" },
  { variant: "gain-corrected", levelDbv: -20, sha256: "7b9df813b961a72d403152f0e5b7990d6bb8ff71718e618de7e5010f80387b86" },
  { variant: "exponential-rectifier", levelDbv: -40, sha256: "346a35be68a2e42b219f0e9a540619ef1436a0840ab38b243d2e5315bb9b0d4b" },
  { variant: "exponential-rectifier", levelDbv: -20, sha256: "08ef18f59e38d440b1346fcda2980546f53ca3bdb1730615af62114002296c16" },
  { variant: "gain-corrected-exponential-rectifier", levelDbv: -40, sha256: "d77ada0da62ae5e99bded7d98c440a72295e0dab93912b620169021cb96b3572" },
  { variant: "gain-corrected-exponential-rectifier", levelDbv: -20, sha256: "dc92eb65682a052ed5cd4ce5e89fad8eb80f5d93153521cb570e1bedbe7c5844" },
  { variant: "exponential-all", levelDbv: -40, sha256: "201f93a93809e1fc68898d317f35baa7ee2d9db8c962e58c905477825ec556a2" },
  { variant: "exponential-all", levelDbv: -20, sha256: "54bd674fa337d49e5aaf8374d85ae5766b55b3bc4d16aae54ee00d6f25a5eb51" },
  { variant: "gain-corrected-exponential-all", levelDbv: -40, sha256: "90ddc35960933563f27092739cb643d1e425f6ed5579dba2ee72b3dbeda14df2" },
  { variant: "gain-corrected-exponential-all", levelDbv: -20, sha256: "8e068e06412cd728a6b6d718222d5a16917917c5536eff870193e2bb6bfe28b1" },
];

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

  test("existing outputs unchanged: taps and control voltages under every variant", () => {
    const ids = DETECTOR_VARIANTS.map((v) => v.id);
    expect(new Set(RECORDED_BLOCK_SHA256.map((r) => r.variant))).toEqual(new Set(ids));
    for (const r of RECORDED_BLOCK_SHA256) {
      expect({ variant: r.variant, levelDbv: r.levelDbv, sha256: sha256(blockOutputs(ids.indexOf(r.variant), r.levelDbv)) }).toEqual(r);
    }
  }, VARIANTS_TIMEOUT_MS);

  test("observer does not change the model, under every variant", () => {
    const input = sine(10 ** (-40 / 20), 1000, 0.2);
    for (const variant of DETECTOR_VARIANTS) {
      const plain = createBlockModel({ bandsOn: ALL_ON }, FS, variant.options);
      const inputs: number[] = [];
      const detector: { band: Band; sample: DetectorSample }[] = [];
      const observed = createBlockModel({ bandsOn: ALL_ON }, FS, variant.options, {
        compressorInput: (_band, x) => inputs.push(x),
        detector: (band, sample) => detector.push({ band, sample: { ...sample } }),
      });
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
      // One call of each per sample per running compressor, the detector's after the step.
      expect(inputs.length).toBe(input.length * 4);
      expect(detector.length).toBe(input.length * 4);
      const last = observed.compressors.map((c) => ({ band: c.band, sample: c.lastSample() }));
      expect(detector.slice(-4)).toEqual(last);
    }
  }, VARIANTS_TIMEOUT_MS);

  test("lastSample().line equals controlVolts() less the baseline plus restVolts()", () => {
    const laws = loadGainLaws();
    const input = sine(10 ** (-30 / 20), 1000, 0.05);
    for (const variant of DETECTOR_VARIANTS) {
      const model = createBlockModel({ bandsOn: ALL_ON }, FS, variant.options);
      // At rest, before any step: every stage at the frame's rest, no drive.
      for (const c of model.compressors) {
        const s = c.lastSample();
        expect([s.mix, s.drive, s.tp67, s.tp66, s.tp65, s.line]).toEqual([0, 0, c.restVolts(), c.restVolts(), c.restVolts(), c.restVolts()]);
      }
      let risen = 0;
      const one = new Float64Array(1);
      for (let i = 0; i < input.length; i++) {
        one[0] = input[i] ?? NaN;
        model.process(one);
        for (const c of model.compressors) {
          const s = c.lastSample();
          const baseline = lawFor(laws, c.band).context.baselineControlV;
          expect(Math.abs(s.line - (c.controlVolts() - baseline + c.restVolts()))).toBeLessThan(1e-12);
          // drive is the amplifier's signed output, gain·mix, with the variant's gain scale.
          expect(s.drive).toBe(amplifierGain(c.band) * (variant.options.detectorGainScale ?? 1) * s.mix);
          if (s.line - c.restVolts() > 1e-3) risen++;
        }
      }
      // The run reaches the detector: some line has risen above its rest.
      expect(risen).toBeGreaterThan(0);
    }
  }, VARIANTS_TIMEOUT_MS);

  test("restVolts is the frame's rest: restLevel for PWL, 0 for the exponential laws", () => {
    const laws = loadGainLaws();
    for (const variant of DETECTOR_VARIANTS) {
      const model = createBlockModel({ bandsOn: ALL_ON }, FS, variant.options);
      for (const c of model.compressors) {
        const pwl = variant.options.diodeLaw === undefined || variant.options.diodeLaw === "pwl";
        const circuit = detectorCircuit(c.band, lawFor(laws, c.band).context.baselineControlV);
        expect(c.restVolts()).toBe(pwl ? restLevel(circuit) : 0);
      }
    }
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

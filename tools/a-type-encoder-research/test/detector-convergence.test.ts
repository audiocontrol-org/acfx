// Convergence of the detector elements step as h halves (design §10; Review Focus 5), by the
// operator's decisions at the Task 7 run-time gate (the elements plan, decision 13, 2026-12-15).
//
// Asserted: second-order convergence under exponential-all (every diode smooth), at 1 kHz, on the
// trapezoid-weighted mean of the line over the last 10 whole cycles ending at t = 0.1 s, at
// h = 1/48, 1/96 and 1/192 kHz⁻¹ against the same run at h/32 (1/1536 kHz⁻¹):
// e(h/2)/e(h) ≤ 0.3, e(h/4)/e(h/2) ≤ 0.3 and e(h/2) < 10 µV, e(h) = |Q(h) − Q(h/32)|.
//
// Printed, not asserted: the elements step's and the classic detector's errors side by side, both
// quantities (the line at 0.1 s and the window mean), every h, for pwl and exponential-rectifier
// at both frequencies, and for every law at 5 kHz. Why:
//   - under pwl and exponential-rectifier the pre-integrator and integrator diodes are PWL, and PWL
//     switching under the trapezoidal rule is first order at the switching instants, with phase
//     noise: the change as h halves is not monotone, for the classic detector as much as for the
//     elements (Task 7: the classic detector misses the plan's first criterion by more);
//   - 5 kHz has no sample-synchronous window in the 48 kHz family (48 kHz is not a multiple of
//     5 kHz). Its runs here use 40, 80 and 160 kHz (reference 1280 kHz), where every sampled cycle
//     catches the sine's peak at the same phase, and the rectifier's error is dominated by that
//     sampling, far from the asymptotic regime.
// These errors are carried into the detector-stages report as a stated numerical uncertainty
// (the elements plan, Task 10).
//
// Drive: the splitter at A·sin(2πft), CARD_ELEMENTS; the classic detector takes the same signed
// drive (its rectifier takes the magnitude). Bands 2 and 3, A 0.3 and 1.5 V peak; premise: the
// 0.3 V drive raises tp67's mean over the window by more than 1 mV.
import { describe, expect, test } from "bun:test";
import type { DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { CARD_ELEMENTS } from "@/detector-elements-circuit";
import { classicDetector } from "@/detector-model";
import { LAWS, baseline } from "./detector-elements-helpers";
import { bench, run, splitter } from "./detector-elements-step-helpers";

const T_END = 0.1;
const CYCLES = 10;
/** The coarsest rate per drive frequency: a multiple of it (48 kHz for 1 kHz; 40 kHz for 5 kHz, since 48 kHz is not a multiple of 5 kHz). */
const baseRate = (hz: number): number => (48000 % hz === 0 ? 48000 : 40000);
const ratesFor = (hz: number): number[] => [1, 2, 4].map((m) => m * baseRate(hz));
const referenceRate = (hz: number): number => 32 * baseRate(hz);

interface Measured {
  line: number;
  windowMean: number;
  tp67Mean: number;
}

/** Trapezoid weights over samples s0..s1 of the window, normalised by its length. */
function weight(k: number, s0: number, s1: number): number {
  return (k === s0 || k === s1 ? 0.5 : 1) / (s1 - s0);
}

function elementsRun(law: DiodeLaw, band: Band, peak: number, hz: number, rate: number): Measured {
  const h = 1 / rate;
  const s1 = Math.round(T_END * rate);
  const s0 = s1 - CYCLES * Math.round(rate / hz);
  let line = NaN;
  let windowMean = 0;
  let tp67Mean = 0;
  run(bench(law, CARD_ELEMENTS, band), s1, (k) => splitter(peak * Math.sin(2 * Math.PI * hz * k * h)), (k, r) => {
    if (k < s0) return;
    const w = weight(k, s0, s1);
    windowMean += w * (r.line ?? NaN);
    tp67Mean += w * (r.tp67 ?? NaN);
    if (k === s1) line = r.line ?? NaN;
  }, h);
  return { line, windowMean, tp67Mean };
}

function classicRun(law: DiodeLaw, band: Band, peak: number, hz: number, rate: number): Measured {
  const h = 1 / rate;
  const s1 = Math.round(T_END * rate);
  const s0 = s1 - CYCLES * Math.round(rate / hz);
  const d = classicDetector(band, baseline(band), h, law, "base");
  let line = NaN;
  let windowMean = 0;
  let tp67Mean = 0;
  for (let k = 1; k <= s1; k++) {
    const l = d.trial(peak * Math.sin(2 * Math.PI * hz * k * h));
    d.accept();
    if (k < s0) continue;
    const w = weight(k, s0, s1);
    windowMean += w * l;
    tp67Mean += w * d.sample().tp67;
    if (k === s1) line = l;
  }
  return { line, windowMean, tp67Mean };
}

type Quantity = "line" | "windowMean";
const QUANTITIES: readonly Quantity[] = ["line", "windowMean"];

/** e(h) for h = 1/48k, 1/96k, 1/192k against the h/32 reference, per quantity. */
function errors(hz: number, runAt: (rate: number) => Measured): { errors: Record<Quantity, number[]>; reference: Measured } {
  const reference = runAt(referenceRate(hz));
  const runs = ratesFor(hz).map(runAt);
  return {
    reference,
    errors: { line: runs.map((r) => Math.abs(r.line - reference.line)), windowMean: runs.map((r) => Math.abs(r.windowMean - reference.windowMean)) },
  };
}

const fmt = (xs: readonly number[]): string => xs.map((x) => x.toExponential(2)).join(" ");

describe("the elements step as h halves (decision 13)", () => {
  for (const law of LAWS) {
    test(`${law}: bands 2 and 3, 1 and 5 kHz, 0.3 and 1.5 V`, () => {
      for (const band of [2, 3] as const) {
        for (const peak of [0.3, 1.5]) {
          for (const hz of [1000, 5000]) {
            const el = errors(hz, (rate) => elementsRun(law, band, peak, hz, rate));
            const where = `${law} band ${band} ${peak} V ${hz} Hz`;
            if (peak === 0.3) expect(el.reference.tp67Mean).toBeGreaterThan(1e-3);
            if (law === "exponential-all" && hz === 1000) {
              const [e1, e2, e4] = el.errors.windowMean;
              if (e1 === undefined || e2 === undefined || e4 === undefined) throw new Error("missing error");
              console.log(`${where} windowMean (asserted): e(h, h/2, h/4) ${fmt([e1, e2, e4])}; ratios ${(e2 / e1).toFixed(3)} ${(e4 / e2).toFixed(3)}`);
              console.log(`${where} line (printed): e(h, h/2, h/4) ${fmt(el.errors.line)}`);
              expect(e2 / e1).toBeLessThanOrEqual(0.3);
              expect(e4 / e2).toBeLessThanOrEqual(0.3);
              expect(e2).toBeLessThan(10e-6);
              continue;
            }
            const cl = errors(hz, (rate) => classicRun(law, band, peak, hz, rate));
            for (const q of QUANTITIES) console.log(`${where} ${q} (printed): elements e(h, h/2, h/4) ${fmt(el.errors[q])}; classic ${fmt(cl.errors[q])}`);
          }
        }
      }
    }, 900_000);
  }
});

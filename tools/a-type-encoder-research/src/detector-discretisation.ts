// Sensitivity only: not scored, not adopted, not used to tune. The detector's discretisation error
// at 48 kHz, as a stated numerical uncertainty for the detector-stages report (the elements plan
// docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md, decision 13 and Task 10
// Step 1b, operator 2026-12-15). No reading uses it, and it enters no count.
//
// The method is test/detector-convergence.test.ts's: the splitter driven at A·sin(2πft) from the
// rest, CARD_ELEMENTS for the elements detector and the classic detector (classicDetector, the
// base placement) on the same signed drive; two quantities, the line at t = 0.1 s and the
// trapezoid-weighted mean of the line over the last 10 whole cycles ending there; the error at
// h = 1/48000 s is |Q(h) − Q(h/32)|. Here baselineControlV is the band's gain law's (the test
// takes rounded constants). Only a drive frequency that divides 48 kHz has a sample-synchronous
// window at 48 kHz; any other is refused (5 kHz: the test runs it on a 40 kHz family instead).
//
// Omitted: nothing is modelled here; both detectors are the model's own.
import type { DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { CARD_ELEMENTS, elementsCircuit } from "@/detector-elements-circuit";
import { elementsRestState, elementsStep } from "@/detector-elements-step";
import { classicDetector } from "@/detector-model";
import { detectorRestFor } from "@/detector-rest";

export const DISCRETISATION_RATE_HZ = 48000;
/** The reference: the same run at h/32. */
export const DISCRETISATION_REFERENCE_RATE_HZ = 32 * DISCRETISATION_RATE_HZ;
export const DISCRETISATION_T_END_S = 0.1;
export const DISCRETISATION_CYCLES = 10;

/** The two quantities, at one rate. */
export interface LineQuantities {
  /** The line at t = 0.1 s, in the detector's own frame. */
  line: number;
  /** The trapezoid-weighted mean of the line over the last 10 whole cycles ending at t = 0.1 s. */
  windowMean: number;
}

/** One case's errors at 48 kHz against the h/32 reference, for both detectors (volts). */
export interface DiscretisationError {
  law: DiodeLaw;
  band: Band;
  peakVolts: number;
  hz: number;
  elements: LineQuantities;
  classic: LineQuantities;
}

/** True when the drive frequency has a sample-synchronous window at 48 kHz. */
export function synchronousAt48k(hz: number): boolean {
  return Number.isInteger(hz) && hz > 0 && DISCRETISATION_RATE_HZ % hz === 0;
}

/** The window's samples and weights: k from s0 to s1, trapezoid-weighted, normalised by its length. */
function windowOf(rate: number, hz: number): { s0: number; s1: number; weight: (k: number) => number } {
  const s1 = Math.round(DISCRETISATION_T_END_S * rate);
  const s0 = s1 - DISCRETISATION_CYCLES * Math.round(rate / hz);
  return { s0, s1, weight: (k) => (k === s0 || k === s1 ? 0.5 : 1) / (s1 - s0) };
}

function line(v: number | null, where: string): number {
  if (v === null) throw new Error(`${where}: the elements step gives no line`);
  return v;
}

/** The elements detector (CARD_ELEMENTS) at one rate. */
export function elementsQuantities(law: DiodeLaw, band: Band, peakVolts: number, hz: number, rate: number, baselineControlV: number): LineQuantities {
  const where = `elementsQuantities ${law} band ${band} ${peakVolts} V ${hz} Hz at ${rate} Hz`;
  const h = 1 / rate;
  const c = elementsCircuit(band, law, CARD_ELEMENTS, baselineControlV);
  const rest = detectorRestFor(band, law, CARD_ELEMENTS, baselineControlV);
  const { s0, s1, weight } = windowOf(rate, hz);
  let state = elementsRestState(rest);
  let last = NaN;
  let windowMean = 0;
  for (let k = 1; k <= s1; k++) {
    const r = elementsStep(c, rest, state, { node: "splitter", a: peakVolts * Math.sin(2 * Math.PI * hz * k * h) }, h);
    state = r.next;
    if (k < s0) continue;
    const l = line(r.line, where);
    windowMean += weight(k) * l;
    if (k === s1) last = l;
  }
  return { line: last, windowMean };
}

/** The classic detector (the base variant's laws, base placement) at one rate. */
export function classicQuantities(law: DiodeLaw, band: Band, peakVolts: number, hz: number, rate: number, baselineControlV: number): LineQuantities {
  const h = 1 / rate;
  const d = classicDetector(band, baselineControlV, h, law, "base");
  const { s0, s1, weight } = windowOf(rate, hz);
  let last = NaN;
  let windowMean = 0;
  for (let k = 1; k <= s1; k++) {
    const l = d.trial(peakVolts * Math.sin(2 * Math.PI * hz * k * h));
    d.accept();
    if (k < s0) continue;
    windowMean += weight(k) * l;
    if (k === s1) last = l;
  }
  return { line: last, windowMean };
}

const errorOf = (at: LineQuantities, reference: LineQuantities): LineQuantities => ({
  line: Math.abs(at.line - reference.line),
  windowMean: Math.abs(at.windowMean - reference.windowMean),
});

/** Both detectors' errors at 48 kHz against their own h/32 runs. Refuses a frequency with no synchronous window at 48 kHz. */
export function discretisationAt48k(law: DiodeLaw, band: Band, peakVolts: number, hz: number, baselineControlV: number): DiscretisationError {
  if (!synchronousAt48k(hz)) throw new Error(`discretisationAt48k: ${hz} Hz has no sample-synchronous window at ${DISCRETISATION_RATE_HZ} Hz`);
  const run = (q: typeof elementsQuantities): LineQuantities =>
    errorOf(q(law, band, peakVolts, hz, DISCRETISATION_RATE_HZ, baselineControlV), q(law, band, peakVolts, hz, DISCRETISATION_REFERENCE_RATE_HZ, baselineControlV));
  return { law, band, peakVolts, hz, elements: run(elementsQuantities), classic: run(classicQuantities) };
}

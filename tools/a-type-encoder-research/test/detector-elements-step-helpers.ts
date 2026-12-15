// Test-only helpers for the detector elements' step (detector-elements-step.ts): the circuit and
// its rest for a law and topology, a run of committed steps from rest with a visitor (nothing is
// stored, so long runs stay small), absolute node voltages from the step's relative ones, and
// the drives the tests impose. Nothing here derives an expectation; the tests do.
import type { DiodeLaw } from "@/compressor-sim";
import { elementsCircuit, type ElementsCircuit, type ElementsTopology } from "@/detector-elements-circuit";
import type { Drive } from "@/detector-elements-system";
import { elementsRestState, elementsStep, type ElementsResult, type ElementsState } from "@/detector-elements-step";
import { detectorRestFor, type DetectorRest } from "@/detector-rest";
import { BAND, H, baseline } from "./detector-elements-helpers";

export interface Bench {
  c: ElementsCircuit;
  rest: DetectorRest;
}

export function bench(law: DiodeLaw, topology: ElementsTopology, band: number = BAND): Bench {
  return { c: elementsCircuit(band, law, topology, baseline(band)), rest: detectorRestFor(band, law, topology, baseline(band)) };
}

/** R3's topology: tp66 imposed, Qn09, the integrator and the leak. */
export const TP66_DRIVEN: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" };

export function num(v: number | null, name: string): number {
  if (v === null) throw new Error(`test: ${name} is null`);
  return v;
}

/** A node's absolute volts: the rest's plus the step's departure from it. */
export function absolute(rest: DetectorRest, r: ElementsResult, node: "tp67" | "tp66" | "tp65" | "line" | "anode1" | "anode2"): number {
  return num(rest.volts[node], `rest ${node}`) + num(r[node], node);
}

/**
 * Committed steps n = 1..samples from the rest, each visited with the result and the state it
 * stepped from. Returns the last committed state.
 */
export function run(
  b: Bench, samples: number, driveAt: (n: number) => Drive, visit?: (n: number, r: ElementsResult, from: ElementsState) => void, h: number = H,
): ElementsState {
  let state = elementsRestState(b.rest);
  for (let n = 1; n <= samples; n++) {
    const r = elementsStep(b.c, b.rest, state, driveAt(n), h);
    visit?.(n, r, state);
    state = r.next;
  }
  return state;
}

/** tp66 relative to its rest: a linear ramp of `by` volts over `samples` samples, then held. */
export function ramp(by: number, samples: number, from: number = 0): (n: number) => number {
  return (n) => from + by * Math.min(1, n / samples);
}

export const tp66 = (volts: number): Drive => ({ node: "tp66", volts });
export const splitter = (a: number): Drive => ({ node: "splitter", a });

/** A 1 kHz sine of the given peak on the splitter, sampled at H. */
export const sine1k = (peak: number) => (n: number): Drive => splitter(peak * Math.sin(2 * Math.PI * 1000 * n * H));


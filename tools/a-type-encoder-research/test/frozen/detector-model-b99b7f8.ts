// A frozen snapshot of detector-model.ts at b99b7f8 (the elements detector (and the classic one beside it)), before the elements detector's speed-up
// (the elements plan, operator decision 13 at the Task 7 gate), kept only as the reference for
// test/detector-elements-speedup.test.ts's side-by-side bit-identity diffs. Not model code: nothing
// in src/ imports it. Everything below the imports is a verbatim copy (git show
// b99b7f8:tools/a-type-encoder-research/src/detector-model.ts); the test checks that. Its imports of the
// elements step, solve and rest point at the frozen copies beside it.
import type { DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { CARD_ELEMENTS, elementsCircuit } from "@/detector-elements-circuit";
import { elementsRestState, elementsStep, type ElementsResult, type ElementsState } from "./detector-elements-step-b99b7f8";
import { detectorRest, detectorRestFor } from "./detector-rest-b99b7f8";
import { detectorCircuit, integratorStep, preIntegratorStep, restLevel, restState, type DetectorCircuit, type DetectorState, type IntegratorResult, type PreIntegratorResult } from "@/detector-step";
import { diodePair, exponentialIntegratorStep, exponentialPreNetwork, integratorDiodes } from "@/detector-exp-network";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState } from "@/detector-exp";

/** The detector's nodes at the last trial, in its own frame. */
export interface DetectorNodes {
  tp67: number;
  tp66: number;
  tp65: number;
  line: number;
}

export interface DetectorModel {
  /** The frame's rest: every node's value at zero signal. */
  rest: number;
  /**
   * One trial step with signed drive gain·mix from the committed state: the stepped line in the
   * detector's own frame. A pure function of the committed state; the trial's sample is kept.
   */
  trial(drive: number): number;
  /** Commits the last trial. */
  accept(): void;
  /** The committed line, in the detector's own frame. */
  line(): number;
  /**
   * The last trial's nodes, read at accept. The object is the detector's own and is overwritten
   * by the next call: copy it to keep it.
   */
  sample(): Readonly<DetectorNodes>;
}

/** "base": eb = theveninEb − baselineControlV (detectorCircuit). "solved": the rest-only control's eb (header). */
export type RestPlacement = "base" | "solved";

/** The rest-only control's eb: theveninEb − T_rest, T_rest the CARD_ELEMENTS rest's absolute tp65. */
export function solvedRestEb(band: Band, baselineControlV: number, diodeLaw: DiodeLaw): number {
  const rest = detectorRestFor(band, diodeLaw, CARD_ELEMENTS, baselineControlV);
  const tRest = rest.volts.tp65;
  if (tRest === null) throw new Error(`rest-only control: the CARD_ELEMENTS rest has no tp65 (band ${band}, law ${diodeLaw})`);
  return elementsCircuit(band, diodeLaw, CARD_ELEMENTS, baselineControlV).theveninEb - tRest;
}

/** The classic PWL circuit with eb placed as `placement` says; "base" is detectorCircuit's own object. */
export function placedCircuit(band: Band, baselineControlV: number, diodeLaw: DiodeLaw, placement: RestPlacement): DetectorCircuit {
  const base = detectorCircuit(band, baselineControlV);
  return placement === "base" ? base : { ...base, eb: solvedRestEb(band, baselineControlV, diodeLaw) };
}

/** The block model's detector (PWL) or an exponential-diode sensitivity: the classic steps. */
export function classicDetector(band: Band, baselineControlV: number, h: number, diodeLaw: DiodeLaw, placement: RestPlacement): DetectorModel {
  const pwlCircuit: DetectorCircuit = placedCircuit(band, baselineControlV, diodeLaw, placement);
  const exponential = diodeLaw === "pwl" ? null : exponentialRectifier(band);
  const preNetwork = diodeLaw === "exponential-all" ? exponentialPreNetwork(diodePair("1N914", "1N914")) : null;
  const intDiodes = diodeLaw === "exponential-all" ? integratorDiodes() : null;
  const circuit: DetectorCircuit = exponential === null ? pwlCircuit : exponentialCircuit(pwlCircuit, exponential);
  const rest = exponential === null ? restLevel(circuit) : 0;
  let state: DetectorState = exponential === null ? restState(circuit) : exponentialRestState();
  const preStep = (s: number): PreIntegratorResult =>
    exponential === null
      ? preIntegratorStep(circuit, state, s, h)
      : preNetwork === null
        ? exponentialPreIntegratorStep(circuit, exponential, state, s, h)
        : exponentialPreIntegratorStep(circuit, exponential, state, s, h, preNetwork);
  const lineStep = (tp66: number): IntegratorResult =>
    intDiodes === null ? integratorStep(circuit, state, tp66, h) : exponentialIntegratorStep(circuit, intDiodes, state, tp66, h);
  let trialPre: PreIntegratorResult = { v10: 0, i10: 0, tp66: 0, tp67: 0 };
  let trialLine: IntegratorResult = { line: 0, i06: 0, tp65: 0 };
  const nodes: DetectorNodes = { tp67: rest, tp66: rest, tp65: rest, line: rest };
  return {
    rest,
    trial(drive: number): number {
      const s = Math.abs(drive);
      trialPre = preStep(s);
      trialLine = lineStep(trialPre.tp66);
      return trialLine.line;
    },
    accept(): void {
      state = { v10: trialPre.v10, i10: trialPre.i10, tp66: trialPre.tp66, line: trialLine.line, i06: trialLine.i06 };
    },
    line(): number {
      return state.line;
    },
    sample(): Readonly<DetectorNodes> {
      nodes.tp67 = trialPre.tp67;
      nodes.tp66 = trialPre.tp66;
      nodes.tp65 = trialLine.tp65;
      nodes.line = trialLine.line;
      return nodes;
    },
  };
}

/** Sees each accepted elements result (test-only); it changes nothing. */
export type ElementsObserver = (result: Readonly<ElementsResult>) => void;

function present(v: number | null, name: string, band: Band, diodeLaw: DiodeLaw): number {
  if (v === null) throw new Error(`elements detector: the step gave no ${name} (band ${band}, law ${diodeLaw})`);
  return v;
}

/** The detector with its omitted elements, in the CARD_ELEMENTS topology (header). */
export function elementsDetector(band: Band, baselineControlV: number, h: number, diodeLaw: DiodeLaw, observer?: ElementsObserver): DetectorModel {
  const circuit = elementsCircuit(band, diodeLaw, CARD_ELEMENTS, baselineControlV);
  const rest = detectorRest(circuit, null);
  let state: ElementsState = elementsRestState(rest);
  let last: ElementsResult | null = null;
  let committedLine = 0;
  const nodes: DetectorNodes = { tp67: 0, tp66: 0, tp65: 0, line: 0 };
  return {
    rest: 0,
    trial(drive: number): number {
      last = elementsStep(circuit, rest, state, { node: "splitter", a: drive }, h);
      return present(last.line, "line", band, diodeLaw);
    },
    accept(): void {
      if (last === null) throw new Error(`elements detector: accept() before any trial (band ${band}, law ${diodeLaw})`);
      state = last.next;
      committedLine = present(last.line, "line", band, diodeLaw);
      if (observer !== undefined) observer(last);
    },
    line(): number {
      return committedLine;
    },
    sample(): Readonly<DetectorNodes> {
      if (last === null) throw new Error(`elements detector: sample() before any trial (band ${band}, law ${diodeLaw})`);
      nodes.tp67 = present(last.tp67, "tp67", band, diodeLaw);
      nodes.tp66 = last.tp66;
      nodes.tp65 = present(last.tp65, "tp65", band, diodeLaw);
      nodes.line = present(last.line, "line", band, diodeLaw);
      return nodes;
    },
  };
}

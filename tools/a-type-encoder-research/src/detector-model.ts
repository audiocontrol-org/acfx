// The detector as the compressor reaches it (compressor-sim.ts): one interface over the detector
// laws, so that the compressor's loop solve evaluates trial steps and commits only the accepted
// one. classicDetector is the block model's detector and its exponential-diode sensitivities,
// moved verbatim out of createCompressor (the PWL steps of detector-step.ts, the exponential
// rectifier of detector-exp.ts and the exponential pre-integrator pair and integrator diodes of
// detector-exp-network.ts).
//
// elementsDetector is the detector with its omitted elements (design
// 2026-12-14-a-type-encoder-detector-omissions-design.md): the elements circuit
// (detector-elements-circuit.ts) in the CARD_ELEMENTS topology, from its own solved rest
// (detector-rest.ts), stepped by elementsStep (detector-elements-step.ts). Sensitivity only: not
// scored, not adopted, not used to tune. Its frame is each node relative to its own solved rest
// (the elements plan's decision 3), so its rest is 0. A trial never changes the committed state;
// accept() commits the last trial's `next` (design §10).
//
// The rest-only control (the elements plan's decision 4(b)) is classicDetector with one change:
// the Rn38/Rn39 Thevenin voltage eb placed by the solved rest, eb = theveninEb − T_rest, with
// T_rest the absolute tp65 of the CARD_ELEMENTS rest for the same band and diode law, in place of
// theveninEb − baselineControlV. It is a diagnostic, not a variant.
//
// Frames: trial() returns the stepped line in the detector's own frame, whose rest is `rest`
// (restLevel for the classic PWL law, 0 for the exponential laws). The drive is signed, gain·mix;
// the classic rectifier takes its magnitude.
//
// Omitted: as each law's own module states.
import type { DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { CARD_ELEMENTS, elementsCircuit } from "@/detector-elements-circuit";
import {
  checkElementsTrial, elementsRestState, elementsTrial, elementsTrialLine, elementsTrialNext, elementsTrialNodes, elementsTrialResult,
  type ElementsResult, type ElementsState, type ElementsTrial,
} from "@/detector-elements-step";
import { detectorRest, detectorRestFor } from "@/detector-rest";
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

/**
 * The detector with its omitted elements, in the CARD_ELEMENTS topology (header). Each trial is
 * elementsTrial (the step's solve without its on-return residual check); the trial accepted is
 * checked (checkElementsTrial) before its state is committed, so a failing check throws as
 * elementsStep would, before anything changes. A trial whose drive is the last trial's, bit for
 * bit, from the same committed state, is that trial (the compressor's loop re-evaluates its last
 * point before accepting it). Every value is elementsStep's own (the speed-up of the elements
 * plan's decision 13; test/detector-elements-speedup.test.ts).
 */
export function elementsDetector(band: Band, baselineControlV: number, h: number, diodeLaw: DiodeLaw, observer?: ElementsObserver): DetectorModel {
  const circuit = elementsCircuit(band, diodeLaw, CARD_ELEMENTS, baselineControlV);
  const rest = detectorRest(circuit, null);
  let state: ElementsState = elementsRestState(rest);
  let last: ElementsTrial | null = null;
  let lastDrive = NaN;
  let lastLine = NaN;
  let committedLine = 0;
  const nodes: DetectorNodes = { tp67: 0, tp66: 0, tp65: 0, line: 0 };
  const scratchNodes: DetectorNodes = { tp67: 0, tp66: 0, tp65: 0, line: 0 };
  return {
    rest: 0,
    trial(drive: number): number {
      if (last !== null && Object.is(drive, lastDrive)) return lastLine;
      last = elementsTrial(circuit, rest, state, { node: "splitter", a: drive }, h);
      lastDrive = drive;
      lastLine = elementsTrialLine(last);
      return lastLine;
    },
    accept(): void {
      if (last === null) throw new Error(`elements detector: accept() before any trial (band ${band}, law ${diodeLaw})`);
      checkElementsTrial(last);
      // Everything that can throw comes before any write, so a throw leaves nodes and state as they were.
      const next = elementsTrialNext(last);
      elementsTrialNodes(last, scratchNodes);
      nodes.tp67 = scratchNodes.tp67;
      nodes.tp66 = scratchNodes.tp66;
      nodes.tp65 = scratchNodes.tp65;
      nodes.line = scratchNodes.line;
      state = next;
      committedLine = lastLine;
      if (observer !== undefined) observer(elementsTrialResult(last));
      last = null;
    },
    line(): number {
      return committedLine;
    },
    sample(): Readonly<DetectorNodes> {
      return nodes;
    },
  };
}

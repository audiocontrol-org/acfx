// The detector as the compressor reaches it (compressor-sim.ts): one interface over the detector
// laws, so that the compressor's loop solve evaluates trial steps and commits only the accepted
// one. classicDetector is the block model's detector and its exponential-diode sensitivities,
// moved verbatim out of createCompressor (the PWL steps of detector-step.ts, the exponential
// rectifier of detector-exp.ts and the exponential pre-integrator pair and integrator diodes of
// detector-exp-network.ts).
//
// Frames: trial() returns the stepped line in the detector's own frame, whose rest is `rest`
// (restLevel for the classic PWL law, 0 for the exponential laws). The drive is signed, gain·mix;
// the classic rectifier takes its magnitude.
//
// Omitted: as each law's own module states.
import type { DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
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

/** The block model's detector (PWL) or an exponential-diode sensitivity: the classic steps. */
export function classicDetector(band: Band, baselineControlV: number, h: number, diodeLaw: DiodeLaw): DetectorModel {
  const pwlCircuit: DetectorCircuit = detectorCircuit(band, baselineControlV);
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

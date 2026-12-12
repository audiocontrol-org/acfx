// The block model's two linear summing networks as netlists (mna.ts), from block-model.md:
//
// 1. The correction sum: each band that is on drives the common line through Rn09 from its
//    compressor output (an ideal voltage source, input "y<n>"); the line carries G_L and C530
//    to ground. An off band's Rn09 is removed (the band-off rule).
// 2. The addition stage, driven by the common line (input "line"): the addition-stage.ts
//    network at the refit card's operating point, to pin 8 and, through the record link, pin 7
//    and Q540's emitter (tp61).
//
// The output sum is then pin 4 = A·(v(tp33) + k·v(tp61)), A = 1 + R548/R547 and
// k = α·R541/re' (the record branch's collector current through R541's scale). C541 into the
// 1e12-ohm pin 4 load is a short.
import { cardValue } from "@/card-values";
import { additionBias, type AdditionOperatingPoint } from "@/addition-stage";
import type { Netlist } from "@/mna";
import { GROUND } from "@/mna";
import { output2Gain, recordPath } from "@/output-sum";
import { BANDS, mixingResistor, type Band } from "@/summation";

/** G_L, fitted to the Simulated full-node run (block-model.md, "The correction sum"). */
export const LINE_LOAD_SIEMENS = 51.391e-6;
/**
 * The refit card's addition-stage operating point (block-model.md, "Against Simulated":
 * audio-circuits encoder-bias-diagnostic.md, "Fitted values", "Refit card"); Simulated.
 */
export const REFIT_OPERATING_POINT: AdditionOperatingPoint = { tp59Volts: 6.948, tp60Volts: 2.725, tp58Volts: 2.746 };
/** Q540's emitter DC (audio-circuits transcription-simulated.md, "Output 2 amplifier"); Simulated. */
export const TP61_VOLTS = 1.174;

export function bandInput(band: Band): string {
  return `y${band}`;
}

export function lineNetlist(bandsOn: readonly boolean[]): Netlist {
  if (bandsOn.length !== 4) throw new Error(`bandsOn must have 4 entries, got ${bandsOn.length}`);
  const on = BANDS.filter((_, i) => bandsOn[i] === true);
  return {
    inputs: BANDS.map(bandInput),
    conductances: [
      ...on.map((b) => ({ a: bandInput(b), b: "line", g: 1 / mixingResistor(b) })),
      { a: "line", b: GROUND, g: LINE_LOAD_SIEMENS },
    ],
    capacitors: [{ a: "line", b: GROUND, c: cardValue("C530") }],
    vccs: [],
  };
}

export function additionNetlist(): Netlist {
  const bias = additionBias(REFIT_OPERATING_POINT);
  const rec = recordPath(TP61_VOLTS);
  const c531 = cardValue("C531");
  const c532 = cardValue("C532");
  return {
    inputs: ["line"],
    conductances: [
      { a: "line", b: "tp59", g: 1 / bias.q530ReOhm },
      { a: "tp59", b: "q531_base", g: 1 / cardValue("R531") },
      { a: "q531_base", b: "tp60", g: 1 / cardValue("R532") },
      { a: "q531_base", b: GROUND, g: 1 / cardValue("R533") + 1 / bias.q531RpiOhm },
      { a: "tp60", b: GROUND, g: 1 / cardValue("R530") },
      { a: "tp60", b: "tp58", g: 1 / cardValue("R537") },
      { a: "output", b: GROUND, g: 1 / cardValue("R534") },
      { a: "output", b: "pin8", g: 1 / cardValue("R535") },
      { a: "pin8", b: GROUND, g: 1 / cardValue("R544") },
      { a: "record_coupled", b: "tp61", g: 1 / cardValue("R542") },
      { a: "tp61", b: GROUND, g: 1 / cardValue("R543") + 1 / rec.emitterInputOhm },
    ],
    capacitors: [
      { a: "line", b: "tp58", c: (c531 * c532) / (c531 + c532) },
      { a: "tp59", b: "output", c: cardValue("C533") },
      { a: "pin8", b: "record_coupled", c: cardValue("C540") },
    ],
    vccs: [{ from: "tp60", to: GROUND, control: "q531_base", gm: bias.q531GmS }],
  };
}

export interface OutputSum {
  /** A = 1 + R548/R547. */
  gain: number;
  /** k: the record branch at the summing node per volt at tp61, in the direct branch's units. */
  recordScale: number;
}

export function outputSum(): OutputSum {
  const rec = recordPath(TP61_VOLTS);
  return { gain: output2Gain(), recordScale: (rec.alpha * cardValue("R541")) / rec.emitterInputOhm };
}

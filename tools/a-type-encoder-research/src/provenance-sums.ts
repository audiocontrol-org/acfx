// Provenance rows for the correction sum, the addition stage and the output sum
// (block-model.md, "The two sums"). G_L is the one fit here: to an audio-circuits Simulated run,
// so it is classed Estimated with that run named as its data. The generator refits it from the
// two Simulated figures and throws if the constant the block model uses has drifted from them.
import { abs } from "@/analog";
import { additionTransfer } from "@/addition-stage";
import { cardValue } from "@/card-values";
import { recordPath, output2Gain } from "@/output-sum";
import { sig, type OtherInput, type RowSpec } from "@/provenance";
import { BANDS, correctionWeight, impliedLineLoad, type Band } from "@/summation";
import { LINE_LOAD_SIEMENS, REFIT_OPERATING_POINT, TP61_VOLTS } from "@/summing-network";

const GROUP = "Summation and output";
const SRC = "`src/summation.ts`, `src/summing-network.ts`; `scripts/block-model-report.ts`; block-model.md";

// audio-circuits docs/cat22/transcription-simulated.md, "Lift at the full summing node"
// (Simulated): line / drive at 1 kHz, stock, the other outputs held at 0 V. The same figures
// as scripts/block-model-report.ts.
const FULL_NODE_1KHZ: ReadonlyArray<{ band: Band; stock: number }> = [
  { band: 3, stock: 0.25133 },
  { band: 4, stock: 0.23393 },
];

const MIXING = BANDS.map((b) => `R${b}09`);
const OP: OtherInput = { name: "refit-card operating point tp59/tp60/tp58", evidenceClass: "Simulated" };
const TP61: OtherInput = { name: "tp61 DC", evidenceClass: "Simulated" };
const VT: OtherInput = { name: "VT at 300.15 K", evidenceClass: "Estimated" };

function refitLineLoad(): number {
  const all: Band[] = [...BANDS];
  const fits = FULL_NODE_1KHZ.map((r) => impliedLineLoad(r.band, all, r.stock, cardValue("C530"), 1000));
  const mean = fits.reduce((s, x) => s + x, 0) / fits.length;
  if (Math.abs(mean - LINE_LOAD_SIEMENS) > 0.01e-6) {
    throw new Error(`G_L refit ${mean} S differs from LINE_LOAD_SIEMENS ${LINE_LOAD_SIEMENS} S`);
  }
  return LINE_LOAD_SIEMENS;
}

export function sumRows(): RowSpec[] {
  const gl = refitLineLoad();
  const all: Band[] = [...BANDS];
  const weights: RowSpec[] = BANDS.map((b) => ({
    group: GROUP,
    name: `band ${b}: correction-sum weight, stock, resistive`,
    value: sig(correctionWeight(b, all, 0), 5),
    unit: "none",
    card: MIXING,
    method: "formula",
    obtained: "G_n/ΣG over the bands on (G_n = 1/Rn09); the band-off rule removes Rn09, so the other weights rise. The block model adds G_L + sC530 to the denominator",
    source: SRC,
  }));
  const addition = additionTransfer(REFIT_OPERATING_POINT, TP61_VOLTS, 1000);
  const rec = recordPath(TP61_VOLTS);
  const additionCard = [
    "Q530",
    "Q531",
    "R530",
    "R531",
    "R532",
    "R533",
    "R534",
    "R535",
    "R537",
    "R542",
    "R543",
    "R544",
    "R540",
    "R545",
    "C531",
    "C532",
    "C533",
    "C540",
    "BC168.BF",
    "BC169.BF",
    "rail_18v",
  ];
  return [
    ...weights,
    {
      group: GROUP,
      name: "common-line load G_L",
      value: sig(gl * 1e6, 5),
      unit: "µS",
      card: [...MIXING, "C530"],
      other: [{ name: "full-node run", evidenceClass: "Simulated" }],
      method: "fit",
      obtained:
        "Fitted to the audio-circuits Simulated full-node run (transcription-simulated.md, \"Lift at the full summing node\"), the 1 kHz stock line/drive of bands 3 and 4 (0.25133, 0.23393), with C530 in the admittance; the mean of the two. Magnitude only: its phase is unchecked (open question A16)",
      source: SRC,
    },
    {
      group: GROUP,
      name: "common-line capacitance C530",
      value: sig(cardValue("C530") * 1e12, 4),
      unit: "pF",
      card: ["C530"],
      method: "card value",
      obtained: "Printed",
      source: SRC,
    },
    {
      group: GROUP,
      name: "addition stage, pin 8 / common line, 1 kHz",
      value: sig(abs(addition.pin8), 5),
      unit: "none",
      card: additionCard,
      other: [OP, TP61, VT],
      method: "formula",
      obtained:
        "Nodal solution at the refit card's operating point (Q530 follower, Q531 inverter, C533, R535 into the pin-7 load); transistor capacitances, Early effect and D531/D532 conduction left out (open question A17)",
      source: "`src/addition-stage.ts`; `scripts/block-model-report.ts`; block-model.md, \"The addition stage\"",
    },
    {
      group: GROUP,
      name: "output sum gain A",
      value: sig(output2Gain()),
      unit: "none",
      card: ["R548", "R547"],
      method: "formula",
      obtained: "1 + R548/R547, the Q541-Q542 series-feedback pair",
      source: "`src/output-sum.ts`; block-model.md, \"The output sum\"",
    },
    {
      group: GROUP,
      name: "output sum record weight w_rec",
      value: sig(rec.weightAtSum),
      unit: "none",
      card: ["Q540", "R541", "R542", "R543", "R540", "R545", "BC169.BF"],
      other: [TP61, VT],
      method: "formula",
      obtained:
        "α·R543/(R543 + re')/(R542 + re' ∥ R543)·R541, re' = VT/Ie + (R540 ∥ R545)/(BF + 1); 0.44% above the Simulated 1.36854 (open question A17)",
      source: "`src/output-sum.ts`; block-model.md, \"The output sum\"",
    },
  ];
}

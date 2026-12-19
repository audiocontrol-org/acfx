// Provenance rows for the input low-pass and the band filters (Task 3, filters.md): the
// analog parameters from card values, and the zero-latency realisation read from
// data/filters-report.txt.
import { secondOrderParameters } from "@/analog";
import { band1, band2CouplingResistance, band2Weights, band3, band4, rcLadderLowPass, sallenKeyLowPass } from "@/band-filters";
import { cardValue } from "@/card-values";
import { loadRealisations, realisationOrder, REPORT_RATES, type ReportBlock } from "@/filters-report-file";
import { sig, type RowSpec } from "@/provenance";

const GROUP = "Band filters";
const SRC = "`src/band-filters.ts`; `scripts/filters-report.ts`; filters.md";
const REALISATION_SRC =
  "`src/realisation.ts`, `src/sos-design.ts`; `scripts/filters-report.ts` (coefficients in `data/filters-report.txt`); filters.md, \"Realisation\"";

const LADDER = ["R506", "C503", "R507", "C504"] as const;
const INPUT_SK = ["R510", "R511", "C505", "C506"] as const;
const BAND1 = ["R180", "R181", "C180", "C181"] as const;
const BAND3 = ["C380", "C381", "R382", "R380"] as const;
const BAND4 = ["C480", "C481", "R482", "R480"] as const;
const BAND2_WEIGHTS = ["R280", "R282", "R287", "R288"] as const;
const BAND2_COUPLING = ["C281", "R284", "R285"] as const;

function secondOrderRows(
  label: string,
  den: readonly number[],
  card: readonly string[],
  formula: string,
): RowSpec[] {
  const p = secondOrderParameters(den);
  return [
    {
      group: GROUP,
      name: `${label}: f0`,
      value: sig(p.f0Hz),
      unit: "Hz",
      card,
      method: "formula",
      obtained: `${formula}; f0 from the denominator`,
      source: SRC,
    },
    {
      group: GROUP,
      name: `${label}: Q`,
      value: sig(p.q, 4),
      unit: "none",
      card,
      method: "formula",
      obtained: `${formula}; Q from the denominator`,
      source: SRC,
    },
  ];
}

function realisationRow(block: ReportBlock, card: readonly string[]): RowSpec {
  const all = loadRealisations();
  const orders = REPORT_RATES.map((r) => `${realisationOrder(all, block, r)} at ${r / 1000} kHz`).join(", ");
  return {
    group: GROUP,
    name: `${block}: zero-latency realisation`,
    value: `order ${orders}`,
    unit: "IIR coefficients",
    card,
    method: "numerical realisation",
    obtained:
      "Second-order sections optimised (Levenberg-Marquardt) against the analog transfer function, not against any data; " +
      "full band within 0.1 dB / 1 deg at 88.2/96 kHz, band-limited at 44.1/48 kHz (filters.md, \"Results\")",
    source: REALISATION_SRC,
  };
}

export function filterRows(): RowSpec[] {
  const ladder = rcLadderLowPass(cardValue("R506"), cardValue("C503"), cardValue("R507"), cardValue("C504"));
  const inputSk = sallenKeyLowPass(cardValue("R510"), cardValue("R511"), cardValue("C505"), cardValue("C506"));
  const w = band2Weights();
  const couplingOhm = band2CouplingResistance();
  const corner = 1 / (2 * Math.PI * cardValue("C281") * couplingOhm);
  const band2Card = [...BAND2_WEIGHTS, ...BAND2_COUPLING, ...BAND1, ...BAND3];
  return [
    ...secondOrderRows("input low-pass, RC ladder (tp35 to Q502)", ladder.den, LADDER, "Two RC sections into an ideal buffer"),
    ...secondOrderRows(
      "input low-pass, Sallen-Key (to tp34)",
      inputSk.den,
      INPUT_SK,
      "Unity-gain Sallen-Key low-pass, ideal follower",
    ),
    ...secondOrderRows("band 1 low-pass (tp33 to tp78)", band1().den, BAND1, "Unity-gain Sallen-Key low-pass, ideal follower"),
    ...secondOrderRows("band 3 high-pass (tp33 to tp32)", band3().den, BAND3, "Unity-gain Sallen-Key high-pass, ideal follower"),
    ...secondOrderRows(
      "band 4 high-pass (tp33 to tp14)",
      band4().den,
      BAND4,
      "Unity-gain Sallen-Key high-pass, ideal follower; R482 is Estimated (audio-circuits U1)",
    ),
    {
      group: GROUP,
      name: "band 2: subtraction weight w1 (band 1)",
      value: sig(w.band1),
      unit: "none",
      card: BAND2_WEIGHTS,
      method: "formula",
      obtained: "(R280/R282)·R287/(R287 + R288), ideal transistors (alpha 1, no re); Q281's operating point is not derived (open question A15)",
      source: SRC,
    },
    {
      group: GROUP,
      name: "band 2: subtraction weight w3 (band 3)",
      value: sig(w.band3),
      unit: "none",
      card: BAND2_WEIGHTS,
      method: "formula",
      obtained: "(R280/R282)·R288/(R287 + R288), ideal transistors (alpha 1, no re)",
      source: SRC,
    },
    {
      group: GROUP,
      name: "band 2: C281 coupling corner",
      value: sig(corner, 4),
      unit: "Hz",
      card: BAND2_COUPLING,
      method: "formula",
      obtained: "1/(2π·C281·(R284 ∥ R285)); Q281's base impedance left out (open question A14)",
      source: SRC,
    },
    realisationRow("input low-pass", [...LADDER, ...INPUT_SK]),
    realisationRow("band 1", BAND1),
    realisationRow("band 2", band2Card),
    realisationRow("band 3", BAND3),
    realisationRow("band 4", BAND4),
  ];
}

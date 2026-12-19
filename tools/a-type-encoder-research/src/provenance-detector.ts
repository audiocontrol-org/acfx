// Provenance rows for the detector, rectifier and integrator (Task 4, detector.md) and the
// detector's rest point that the block model maps onto the control voltage (gain-law.md,
// "Composition").
import { cardValue } from "@/card-values";
import { amplifierGain, BANDS, DIODE_REFERENCE_CURRENTS, detectorTimeConstants, detectorWeights, type Band } from "@/detector";
import { finiteAmplifierGain } from "@/detector-amplifier";
import { detectorCircuit, restLevel } from "@/detector-step";
import { pwlDiode, THERMAL_VOLTAGE, NOMINAL_KELVIN } from "@/diode";
import { loadGainLaws, lawFor } from "@/gain-law-file";
import { sig, type RowSpec } from "@/provenance";

const GROUP = "Detector, rectifier and integrator";
const SRC = "`src/detector.ts`; `scripts/detector-report.ts`; detector.md";
const DIODE_SRC = "`src/diode.ts`; `scripts/detector-report.ts`; detector.md, \"Diodes (Estimated)\"";

const D1N914 = ["1N914.IS", "1N914.N", "1N914.RS"] as const;
const DSFD108 = ["SFD108.IS", "SFD108.N", "SFD108.RS", "SFD108.ISR", "SFD108.NR"] as const;

const part = (band: Band, prefix: "R" | "C" | "D", num: string): string => `${prefix}${band}${num}`;
const parts = (bands: readonly Band[], prefix: "R" | "C" | "D", nums: readonly string[]): string[] =>
  bands.flatMap((b) => nums.map((n) => part(b, prefix, n)));

/** The same value in every band listed, or throw: one row then stands for all of them. */
function common(bands: readonly Band[], f: (b: Band) => number, what: string): number {
  const values = bands.map(f);
  const first = values[0];
  if (first === undefined) throw new Error(`${what}: no bands`);
  for (const v of values) {
    if (Math.abs(v - first) > 1e-12 * Math.max(1, Math.abs(first))) throw new Error(`${what} differs between bands ${bands.join(", ")}`);
  }
  return first;
}

function mixRows(): RowSpec[] {
  const mix = parts(BANDS, "R", ["25", "26"]);
  const w = (b: Band): ReturnType<typeof detectorWeights> => detectorWeights(b);
  return [
    {
      group: GROUP,
      name: "all bands: detector input weight w_in",
      value: sig(common(BANDS, (b) => w(b).input, "w_in")),
      unit: "none",
      card: mix,
      method: "formula",
      obtained: "Rn25/(Rn25 + Rn26): the resistive mix at the Cn07 node, Qn07's base an AC ground",
      source: SRC,
    },
    {
      group: GROUP,
      name: "all bands: detector output weight w_out",
      value: sig(common(BANDS, (b) => w(b).output, "w_out")),
      unit: "none",
      card: mix,
      method: "formula",
      obtained: "Rn26/(Rn25 + Rn26)",
      source: SRC,
    },
    {
      group: GROUP,
      name: "all bands: detector amplifier gain (ideal, used)",
      value: sig(common(BANDS, amplifierGain, "amplifier gain")),
      unit: "none",
      card: [...mix, ...parts(BANDS, "R", ["28", "31", "32", "33", "34"])],
      method: "formula",
      obtained:
        "Rn28/(Rn25 ∥ Rn26), ideal shunt feedback, splitter drives equal (Rn31 = Rn32, Rn33 = Rn34). The block model uses this ideal value (open question A2)",
      source: SRC,
    },
    {
      group: GROUP,
      name: "all bands: detector amplifier finite-gain correction (not applied)",
      value: sig(20 * Math.log10(common(BANDS, (b) => finiteAmplifierGain(b), "finite gain") / common(BANDS, amplifierGain, "gain")), 3),
      unit: "dB",
      card: [...mix, ...parts(BANDS, "R", ["27", "28", "29", "30", "31", "34"]), "BC169.BF", "rail_18v"],
      other: [{ name: "Vbe 0.65 V", evidenceClass: "Estimated" }],
      method: "formula",
      obtained:
        "Nodal solution of Qn07 with Vbe 0.65 V and BF 400; −0.94 to −1.01 dB over Vbe 0.6-0.7 V, −0.90 to −1.44 dB over BF 100-800. Reported as a sensitivity in plausibility.md, not applied (open question A2)",
      source: "`src/detector-amplifier.ts`; `scripts/detector-report.ts`; detector.md, \"Corrections not in the record\"",
    },
  ];
}

function diodeRows(): RowSpec[] {
  const ref = DIODE_REFERENCE_CURRENTS;
  const rect = pwlDiode("1N914", ref.rectifier);
  const integ = pwlDiode("1N914", ref.integrator);
  const sfd = pwlDiode("SFD108", ref.integrator);
  const rectDiodes = parts(BANDS, "D", ["02", "03", "04", "05"]);
  const integDiodes = parts(BANDS, "D", ["06", "08"]);
  const sfdDiodes = parts(BANDS, "D", ["07"]);
  const at = (mA: number): string => `tangent of the stand-in model at ${mA} mA (reference current Estimated)`;
  const row = (name: string, value: number, unit: string, card: readonly string[], how: string, digits: number): RowSpec => ({
    group: GROUP,
    name,
    value: sig(value, digits),
    unit,
    card,
    other: [{ name: "reference current", evidenceClass: "Estimated" }],
    method: "formula",
    obtained: how,
    source: DIODE_SRC,
  });
  return [
    {
      group: GROUP,
      name: "PWL diode reference currents",
      value: `rectifier ${ref.rectifier * 1e3} mA, pre-integrator ${ref.preIntegrator * 1e3} mA, integrator ${ref.integrator * 1e3} mA`,
      unit: "A",
      card: [],
      method: "engineering estimate",
      obtained: "Chosen from the currents each diode carries (detector.md); fast attack is sensitive to it (open question A4)",
      source: "`src/detector.ts` (`DIODE_REFERENCE_CURRENTS`); detector.md",
    },
    {
      group: GROUP,
      name: "thermal voltage VT",
      value: sig(THERMAL_VOLTAGE * 1e3, 5),
      unit: "mV",
      card: [],
      method: "engineering estimate",
      obtained: `k·T/q at SPICE's nominal ${NOMINAL_KELVIN} K; the card's temperature is not known`,
      source: "`src/diode.ts`",
    },
    row("Dn02-Dn05 (1N914) threshold", rect.thresholdV, "V", [...rectDiodes, ...D1N914], at(ref.rectifier * 1e3), 4),
    row("Dn02-Dn05 (1N914) on-resistance", rect.onResistanceOhm, "ohm", [...rectDiodes, ...D1N914], at(ref.rectifier * 1e3), 4),
    row("Dn06, Dn08 (1N914) threshold", integ.thresholdV, "V", [...integDiodes, ...D1N914], at(ref.integrator * 1e3), 4),
    row("Dn06, Dn08 (1N914) on-resistance", integ.onResistanceOhm, "ohm", [...integDiodes, ...D1N914], at(ref.integrator * 1e3), 4),
    row(
      "Dn07 (SFD108) threshold",
      sfd.thresholdV,
      "V",
      [...sfdDiodes, ...DSFD108],
      `${at(ref.integrator * 1e3)}; germanium stand-in, no threshold claim may rest on it (audio-circuits devices.md, "SFD108")`,
      4,
    ),
    row("Dn07 (SFD108) on-resistance", sfd.onResistanceOhm, "ohm", [...sfdDiodes, ...DSFD108], at(ref.integrator * 1e3), 4),
  ];
}

function timingRows(bands: readonly Band[]): RowSpec[] {
  const label = `bands ${bands.join("-")}`;
  const t = (f: (x: ReturnType<typeof detectorTimeConstants>) => number, what: string): number =>
    common(bands, (b) => f(detectorTimeConstants(b)), `${label} ${what}`);
  const pre = parts(bands, "R", ["36", "37"]).concat(parts(bands, "C", ["10"]));
  const integ = parts(bands, "R", ["40"]).concat(parts(bands, "C", ["06"]));
  const ms = (x: number): string => sig(x * 1e3, 4);
  const pwl = [...parts(bands, "D", ["02", "04", "05", "06", "07"]), ...D1N914, ...DSFD108];
  const rel = [...parts(bands, "R", ["38", "39"]), ...parts(bands, "D", ["08"]), ...D1N914];
  const base = { group: GROUP, unit: "ms", source: SRC } as const;
  return [
    { ...base, name: `${label}: pre-integrator zero Rn37·Cn10`, value: ms(t((x) => x.preZeroSeconds, "pre zero")), card: pre, method: "formula", obtained: "Rn37·Cn10" },
    {
      ...base,
      name: `${label}: integrator Rn40·Cn06`,
      value: ms(t((x) => x.integratorSlowSeconds, "integrator")),
      card: integ,
      method: "formula",
      obtained: "Rn40·Cn06, every bypass diode off (the control-line leak through Rn10-Rn12, about 1.7%, is left out)",
    },
    {
      ...base,
      name: `${label}: attack (Elmore, fast-attack state)`,
      value: ms(t((x) => x.attackSeconds, "attack")),
      card: [...pre, ...integ, ...pwl],
      method: "formula",
      obtained: "Pole time constants less the zero, Dn04-Dn05 and Dn06-Dn07 conducting (PWL diodes at their reference currents)",
    },
    {
      ...base,
      name: `${label}: release (Elmore)`,
      value: ms(t((x) => x.releaseSeconds, "release")),
      card: [...pre, ...parts(bands, "R", ["35"]), ...integ],
      method: "formula",
      obtained: "(Rn35 + Rn36 + Rn37)·Cn10 + Rn40·Cn06: rectifier off, Qn09 following",
    },
    {
      ...base,
      name: `${label}: fast-release integrator time constant`,
      value: ms(t((x) => x.integratorFastReleaseSeconds, "fast release")),
      card: [...integ, ...rel],
      method: "formula",
      obtained: "(Rn38 ∥ Rn39 + Rn40 ∥ r(Dn08))·Cn06: Qn09 cut off, Dn08 conducting",
    },
  ];
}

function restRows(): RowSpec[] {
  const laws = loadGainLaws();
  return BANDS.map((b) => ({
    group: GROUP,
    name: `band ${b}: detector rest level c_rest`,
    value: sig(restLevel(detectorCircuit(b, lawFor(laws, b).context.baselineControlV)) * 1e3, 4),
    unit: "mV",
    card: [
      part(b, "R", "35"),
      part(b, "R", "33"),
      part(b, "R", "34"),
      part(b, "D", "02"),
      part(b, "D", "03"),
      ...D1N914,
      "rail_3v8",
      "rail_3v2",
    ],
    method: "formula",
    obtained:
      "The zero-signal equilibrium of the PWL rectifier against Rn35's pull toward 3.2 V; Vc = Vc0 + (c − c_rest) maps it onto the sweep's baseline (open question A3)",
    source: "`src/detector-step.ts` (`restLevel`); gain-law.md, \"Composition\"",
  }));
}

/**
 * Qn09's BC169 stand-in parameters, read only by the detector-elements variants (plan
 * 2026-12-14-a-type-encoder-detector-elements, decisions 1 and 2(b)).
 */
function qn09Rows(): RowSpec[] {
  const limits =
    "Read from the BC169 model file, whose parameters are a stand-in (the Zetex BC414B set; the drawing prints BC169C). No claim rests on the absolute Vbe";
  const row = (name: string, key: string, unit: string, purpose: string): RowSpec => ({
    group: GROUP,
    name,
    value: sig(cardValue(key), 4),
    unit,
    card: [key],
    method: "card value",
    obtained: `${limits}; ${purpose}`,
    source: "`src/qn09.ts`; detector-omissions design §4, as amended by the detector-elements plan's decision 2(b)",
  });
  return [
    row(
      "all bands: Qn09 saturation current IS (detector-elements variants only; enters the increments only through ln(1 + I_C/IS))",
      "BC169.IS",
      "A",
      "I_C = IS·(e^(Vbe/(NF·V_T)) − 1)",
    ),
    row(
      "all bands: Qn09 emission coefficient NF (detector-elements variants only; sets the Vbe slope NF·V_T)",
      "BC169.NF",
      "none",
      "the collector current's emission coefficient",
    ),
    row(
      "all bands: Qn09 base-emitter recombination saturation current ISE (detector-elements variants only; the base current's second term ISE·(e^(Vbe/(NE·V_T)) − 1))",
      "BC169.ISE",
      "A",
      "I_B = I_C/BF + ISE·(e^(Vbe/(NE·V_T)) − 1)",
    ),
    row(
      "all bands: Qn09 base-emitter recombination emission coefficient NE (detector-elements variants only)",
      "BC169.NE",
      "none",
      "the recombination term's emission coefficient",
    ),
  ];
}

export function detectorRows(): RowSpec[] {
  return [...mixRows(), ...diodeRows(), ...timingRows([1, 2]), ...timingRows([3, 4]), ...restRows(), ...qn09Rows()];
}

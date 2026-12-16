// The C++ lab's generated parameter and filter headers (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 2), and the number log every
// generated header and the fixture share. Part of scripts/cpp-reference.ts, the one addition to
// the frozen reference (design 2026-12-16 §3.4); it reads the tool's own modules and types no
// value: every number below comes from a module of src/ or from the vendored data through one.
//
// Numbers are printed with toPrecision(17) (a double's exact round trip; -0 keeps its sign). The
// coefficient hash covers every number a header prints, as printed, in output order: doubles as
// that 17-digit text, integers (orders, counts, indices) as decimal text.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { abs as cabs, response, type TransferFunction } from "@/analog";
import { band1, band2, band3, band4, inputLowPass } from "@/band-filters";
import { bilinear } from "@/bilinear";
import { cardValue } from "@/card-values";
import { CARD_ELEMENTS, elementsCircuit, type BranchLaw, type ElementsCircuit } from "@/detector-elements-circuit";
import { amplifierGain, BANDS, detectorWeights, type Band } from "@/detector";
import { GAIN_CORRECTION } from "@/detector-variants";
import type { DigitalFilter } from "@/digital";
import { diodeModel, NOMINAL_KELVIN, THERMAL_VOLTAGE, type DiodeModel } from "@/diode";
import { attenuatorParts, makeupTransfer } from "@/gain-element";
import type { GainLaw } from "@/gain-law";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { limiterNetwork } from "@/limiter";
import { qn09Model } from "@/qn09";
import { bandLimitHz, discretise } from "@/realisation";
import { outputSum } from "@/summing-network";
import { mixingResistor } from "@/summation";

/** The rates generated (plan decision 6): 48 kHz for everything, 64 and 320 kHz for plan B's C6. */
export const GENERATED_RATES_HZ: readonly number[] = [48000, 64000, 320000];

/** Every number the generated outputs print, in output order: the coefficient hash's input. */
export class NumberLog {
  readonly texts: string[] = [];

  /** A double as its 17-significant-digit text, logged. */
  real(x: number, what: string): string {
    if (!Number.isFinite(x)) throw new Error(`generator: ${what} is not finite (${x})`);
    const text = Object.is(x, -0) ? `-${(0).toPrecision(17)}` : x.toPrecision(17);
    if (Number(text) !== x) throw new Error(`generator: ${what} does not round-trip through ${text}`);
    this.texts.push(text);
    return text;
  }

  /** An integer as decimal text, logged. */
  int(n: number, what: string): string {
    if (!Number.isSafeInteger(n)) throw new Error(`generator: ${what} is not an integer (${n})`);
    const text = String(n);
    this.texts.push(text);
    return text;
  }
}

/** Doubles as a brace list, four to a line, each line indented. */
export function realList(log: NumberLog, xs: readonly number[], what: string, indent: string): string {
  const texts = xs.map((x, i) => log.real(x, `${what}[${i}]`));
  const lines: string[] = [];
  for (let i = 0; i < texts.length; i += 4) lines.push(`${indent}${texts.slice(i, i + 4).join(", ")},`);
  return lines.length === 0 ? "{}" : `{\n${lines.join("\n")}\n${indent.slice(4)}}`;
}

function ensure(cond: boolean, what: string): void {
  if (!cond) throw new Error(`generator: ${what}`);
}

// ---------------------------------------------------------------------------------------------
// a-type-encoder-card-parameters.h

const TOOL_SRC = resolve(import.meta.dir, "../src");

/** A `const NAME = <number>;` of diode.ts, read from its bytes (the constant is not exported). */
function diodeConstant(name: string): number {
  const text = readFileSync(resolve(TOOL_SRC, "diode.ts"), "utf8");
  const m = new RegExp(`^const ${name} = ([0-9.e+-]+);$`, "m").exec(text);
  const literal = m?.[1];
  if (literal === undefined) throw new Error(`generator: diode.ts declares no numeric constant ${name}`);
  return Number(literal);
}

interface BandInputs {
  band: Band;
  circuit: ElementsCircuit;
  law: GainLaw;
}

interface BandField {
  name: string;
  doc: string;
  read: (x: BandInputs) => { value: number; note: string };
}

const designator = (x: BandInputs, prefix: string, num: string): string => `${prefix}${x.band}${num}`;

/** A raw card value, read by designator. */
function raw(name: string, prefix: "R" | "C", num: string, doc: string): BandField {
  return { name, doc: `${prefix}n${num}: ${doc}`, read: (x) => ({ value: cardValue(designator(x, prefix, num)), note: designator(x, prefix, num) }) };
}

/** A raw card value as elementsCircuit carries it, checked against its designator. */
function circuitRaw(name: keyof ElementsCircuit, prefix: "R" | "C", num: string, doc: string): BandField {
  return {
    name,
    doc: `${prefix}n${num}: ${doc} (elementsCircuit)`,
    read: (x) => {
      const v = x.circuit[name];
      const d = designator(x, prefix, num);
      ensure(typeof v === "number" && v === cardValue(d), `elementsCircuit.${name} is not ${d}`);
      return { value: cardValue(d), note: d };
    },
  };
}

function derived(name: string, doc: string, read: (x: BandInputs) => number): BandField {
  return { name, doc, read: (x) => ({ value: read(x), note: name }) };
}

const BAND_FIELDS: readonly BandField[] = [
  circuitRaw("r33", "R", "33", "anode 2 bias resistor, 3.8 V rail to anode 2"),
  circuitRaw("r34", "R", "34", "anode 1 bias resistor, 3.8 V rail to anode 1"),
  circuitRaw("c08", "C", "08", "coupling capacitor, splitter (-a) to anode 2"),
  circuitRaw("c09", "C", "09", "coupling capacitor, splitter (+a) to anode 1"),
  circuitRaw("r35", "R", "35", "cathode pull-down, tp67 to the 3.2 V rail"),
  circuitRaw("r36", "R", "36", "pre-integrator resistor, tp67 to tp66 (bypassed by Dn04-Dn05)"),
  circuitRaw("r37", "R", "37", "pre-integrator resistor in series with Cn10, at tp66"),
  circuitRaw("c10", "C", "10", "pre-integrator capacitor behind Rn37"),
  circuitRaw("r40", "R", "40", "integrator resistor, tp65 to the line (bypassed by Dn06-Dn07, Dn08)"),
  circuitRaw("c06", "C", "06", "integrator capacitor, the line to AC ground"),
  raw("r38", "R", "38", "Qn09 emitter resistor to ground"),
  raw("r39", "R", "39", "Qn09 emitter resistor from the 9.1 V rail"),
  raw("r10", "R", "10", "control-line leak, the line to Qn02's gate divider"),
  raw("r11", "R", "11", "Qn02 gate divider leg"),
  raw("r12", "R", "12", "Qn02 gate divider leg"),
  raw("r25", "R", "25", "detector mix resistor from the compressor output"),
  raw("r26", "R", "26", "detector mix resistor from the compressor input"),
  raw("r28", "R", "28", "Qn07 feedback resistor"),
  raw("r06", "R", "06", "attenuator series resistor (attenuatorParts)"),
  raw("r07", "R", "07", "attenuator resistor in series with Qn01 (attenuatorParts)"),
  raw("r08", "R", "08", "attenuator resistor to the output, shunted by Qn02 (attenuatorParts)"),
  raw("r19", "R", "19", "limiter return resistor (limiterNetwork)"),
  raw("r20", "R", "20", "limiter drive resistor (limiterNetwork)"),
  { name: "rail38", doc: "rail_3v8: the anode bias rail (elementsCircuit)", read: (x) => ({ value: x.circuit.rail38, note: "rail_3v8" }) },
  { name: "rail32", doc: "rail_3v2: the cathode pull-down rail (elementsCircuit)", read: (x) => ({ value: x.circuit.rail32, note: "rail_3v2" }) },
  { name: "rail91", doc: "rail_9v1: the rail behind Rn39", read: () => ({ value: cardValue("rail_9v1"), note: "rail_9v1" }) },
  { name: "mixingResistorOhm", doc: "Rn09: band output to the common line (summation.ts mixingResistor)", read: (x) => ({ value: mixingResistor(x.band), note: designator(x, "R", "09") }) },
  derived("theveninEb", "rail_9v1·Rn38/(Rn38 + Rn39) (elementsCircuit)", (x) => x.circuit.theveninEb),
  derived("rb", "Rn38 ∥ Rn39 (elementsCircuit)", (x) => x.circuit.rb),
  derived("leakOhm", "Rn10 + Rn11 ∥ Rn12 (elementsCircuit)", (x) => x.circuit.leakOhm),
  derived("detectorWeightInput", "Rn25/(Rn25 + Rn26) (detector.ts detectorWeights.input)", (x) => detectorWeights(x.band).input),
  derived("detectorWeightOutput", "Rn26/(Rn25 + Rn26) (detector.ts detectorWeights.output)", (x) => detectorWeights(x.band).output),
  derived("amplifierGain", "Rn28/(Rn25 ∥ Rn26) (detector.ts amplifierGain)", (x) => amplifierGain(x.band)),
  derived("gainCorrection", "10^(-0.97/20) (detector-variants.ts GAIN_CORRECTION)", () => GAIN_CORRECTION),
  derived("r0Ohm", "fitted r0 (gain-law-file.ts lawFor)", (x) => x.law.r0Ohm),
  derived("pinchOffV", "fitted pinch-off Vp (gain-law-file.ts lawFor)", (x) => x.law.pinchOffV),
  derived("seriesOhm", "fitted series resistance Rs (gain-law-file.ts lawFor)", (x) => x.law.seriesOhm),
  derived("gateScaleQn01", "Qn01's gate scale, 1 (gain-law.ts gainLawFromParameters)", (x) => x.law.gateScale.qn01),
  derived("gateScaleQn02", "Rn10/(Rn10 + Rn11 ∥ Rn12) (gain-law.ts gainLawFromParameters)", (x) => x.law.gateScale.qn02),
  derived("sourceVoltsQn01", "gateScaleQn01·baselineControlV − baselineVgsQn01 (gain-law.ts)", (x) => x.law.sourceVolts.qn01),
  derived("sourceVoltsQn02", "gateScaleQn02·baselineControlV − baselineVgsQn02 (gain-law.ts)", (x) => x.law.sourceVolts.qn02),
  derived("baselineControlV", "context.baselineControlV (gain-law-fit.json via lawFor)", (x) => x.law.context.baselineControlV),
  derived("baselineVgsQn01", "context.baselineVgs.qn01 (gain-law-fit.json via lawFor)", (x) => x.law.context.baselineVgs.qn01),
  derived("baselineVgsQn02", "context.baselineVgs.qn02 (gain-law-fit.json via lawFor)", (x) => x.law.context.baselineVgs.qn02),
  derived("baselineGainDb1k", "context.baselineGainDb1k (gain-law-fit.json via lawFor)", (x) => x.law.context.baselineGainDb1k),
  derived("limiterRthOhm", "Rn19 ∥ Rn20 (limiter.ts limiterNetwork.rthOhm)", (x) => limiterNetwork(x.band).rthOhm),
];

const sameDiode = (a: DiodeModel, b: DiodeModel): boolean =>
  a.type === b.type && a.is === b.is && a.n === b.n && a.rs === b.rs && a.isr === b.isr && a.nr === b.nr;

function junctionsOf(law: BranchLaw, what: string): readonly DiodeModel[] {
  if (law.kind === "junction") return [law.model];
  if (law.kind === "junctions") return law.models;
  throw new Error(`generator: the ${what} branch is PWL under exponential-all`);
}

/** The branch laws the header's comments state, asserted against the circuit. */
function checkBranchLaws(c: ElementsCircuit): void {
  const n914 = diodeModel("1N914");
  const sfd = diodeModel("SFD108");
  const want = (law: BranchLaw, kind: BranchLaw["kind"], models: readonly DiodeModel[], what: string): void => {
    const got = junctionsOf(law, what);
    ensure(law.kind === kind && got.length === models.length && got.every((m, i) => { const w = models[i]; return w !== undefined && sameDiode(m, w); }),
      `band ${c.band}: the ${what} branch is not ${models.map((m) => m.type).join(" + ")} (${kind})`);
  };
  want(c.rectifierDiode, "junction", [n914], "rectifier");
  want(c.pre, "junctions", [n914, n914], "pre-integrator");
  want(c.attack, "junctions", [n914, sfd], "attack");
  want(c.release, "junctions", [n914], "release");
  const q = qn09Model();
  ensure(c.qn09.is === q.is && c.qn09.nf === q.nf && c.qn09.bf === q.bf && c.qn09.ise === q.ise && c.qn09.ne === q.ne, `band ${c.band}: Qn09 is not qn09Model()`);
  ensure(c.topology.rectifier === "two-diodes-bias-path" && c.topology.downstream === "elements" && c.topology.drive === "splitter", `band ${c.band}: topology is not CARD_ELEMENTS`);
}

function bandInputs(band: Band): BandInputs {
  const law = lawFor(loadGainLaws(), band);
  const circuit = elementsCircuit(band, "exponential-all", CARD_ELEMENTS, law.context.baselineControlV);
  checkBranchLaws(circuit);
  const parts = attenuatorParts(band);
  ensure(parts.r06 === cardValue(`R${band}06`) && parts.r07 === cardValue(`R${band}07`) && parts.r08 === cardValue(`R${band}08`), `band ${band}: attenuatorParts differ from the card`);
  ensure(parts.gateScaleQn02 === law.gateScale.qn02, `band ${band}: attenuatorParts.gateScaleQn02 differs from the law's`);
  const net = limiterNetwork(band);
  ensure(net.rn19 === cardValue(`R${band}19`) && net.rn20 === cardValue(`R${band}20`), `band ${band}: limiterNetwork differs from the card`);
  return { band, circuit, law };
}

export function cardParametersBody(log: NumberLog): string {
  const k = diodeConstant("BOLTZMANN");
  const q = diodeConstant("ELECTRON_CHARGE");
  ensure((k * NOMINAL_KELVIN) / q === THERMAL_VOLTAGE, "diode.ts's constants do not reproduce THERMAL_VOLTAGE");
  const diode = (name: string, m: DiodeModel): string =>
    `inline constexpr DiodeParameters ${name}{${[m.is, m.n, m.rs, m.isr, m.nr].map((x, i) => log.real(x, `${name}[${i}]`)).join(", ")}};`;
  const qm = qn09Model();
  const out: string[] = [];
  out.push(
    "// Physical constants (diode.ts, read from its source and checked: k·T/q equals its THERMAL_VOLTAGE",
    "// bit for bit). The lab forms V_T = kBoltzmann·kNominalKelvin/kElectronCharge in that order.",
    `inline constexpr double kBoltzmann = ${log.real(k, "kBoltzmann")};`,
    `inline constexpr double kElectronCharge = ${log.real(q, "kElectronCharge")};`,
    `inline constexpr double kNominalKelvin = ${log.real(NOMINAL_KELVIN, "kNominalKelvin")};`,
    `inline constexpr double kThermalVoltage = ${log.real(THERMAL_VOLTAGE, "kThermalVoltage")};  // diode.ts THERMAL_VOLTAGE`,
    "",
    "// I = is·expm1(vj/(n·V_T)) + isr·expm1(vj/(nr·V_T)) (the second term absent when isr = 0); the",
    "// terminal voltage is vj + rs·I (diode.ts diodeModel).",
    "struct DiodeParameters {",
    "    double is, n, rs, isr, nr;",
    "};",
    diode("kDiode1N914", diodeModel("1N914")),
    diode("kDiodeSfd108", diodeModel("SFD108")),
    "",
    "// Qn09, the BC169 stand-in's forward-active law (qn09.ts qn09Model).",
    "struct Qn09Parameters {",
    "    double is, nf, bf, ise, ne;",
    "};",
    `inline constexpr Qn09Parameters kQn09{${[qm.is, qm.nf, qm.bf, qm.ise, qm.ne].map((x, i) => log.real(x, `kQn09[${i}]`)).join(", ")}};`,
    "",
    "// Detector branch laws under exponential-all with CARD_ELEMENTS (asserted by the generator):",
    "// rectifier Dn02, Dn03: one 1N914 junction each, no series resistance;",
    "// pre-integrator Dn04-Dn05: two 1N914 junctions in series, each with its rs;",
    "// attack Dn06-Dn07: 1N914 then SFD108 in series, each with its rs; release Dn08: one 1N914 with its rs.",
    "",
    "// One band's values: the raw card values the lab reads (each instance commented with its",
    "// designator), then the derived scalars (each commented here with the function it came from).",
    "struct BandParameters {",
    "    int band;",
  );
  for (const f of BAND_FIELDS) out.push(`    double ${f.name};  // ${f.doc}`);
  out.push("};", "", "inline constexpr BandParameters kBandParameters[4] = {");
  for (const band of BANDS) {
    const x = bandInputs(band);
    out.push("    {", `        ${log.int(band, "band")},  // band`);
    for (const f of BAND_FIELDS) {
      const r = f.read(x);
      out.push(`        ${log.real(r.value, `band ${band} ${f.name}`)},  // ${f.name}: ${r.note}`);
    }
    out.push("    },");
  }
  const sum = outputSum();
  out.push(
    "};",
    "",
    "// The output sum (summing-network.ts outputSum): pin 4 = outputSumGain·(v33 + outputSumRecordScale·tp61).",
    `inline constexpr double kOutputSumGain = ${log.real(sum.gain, "outputSumGain")};`,
    `inline constexpr double kOutputSumRecordScale = ${log.real(sum.recordScale, "outputSumRecordScale")};`,
  );
  return out.join("\n");
}

// ---------------------------------------------------------------------------------------------
// a-type-encoder-filter-tables.h

const BAND_TRANSFERS: readonly (() => TransferFunction)[] = [band1, band2, band3, band4];

function transferOf(band: Band): TransferFunction {
  const f = BAND_TRANSFERS[band - 1];
  if (f === undefined) throw new Error(`generator: no band filter ${band}`);
  return f();
}

/** The make-up section as compressor-sim.ts forms it: the bilinear of M(s)/|M(1 kHz)|. */
function makeupFilter(band: Band, sampleRateHz: number): DigitalFilter {
  const m = makeupTransfer(band);
  const m1k = cabs(response(m, 1000));
  return bilinear({ num: m.num.map((x) => x / m1k), den: m.den }, sampleRateHz);
}

interface RateFilters {
  sampleRateHz: number;
  inputLowPass: DigitalFilter;
  bandFilter: DigitalFilter[];
  makeup: DigitalFilter[];
}

function rateFilters(sampleRateHz: number): RateFilters {
  return {
    sampleRateHz,
    inputLowPass: discretise(inputLowPass(), sampleRateHz),
    bandFilter: BANDS.map((b) => discretise(transferOf(b), sampleRateHz)),
    makeup: BANDS.map((b) => makeupFilter(b, sampleRateHz)),
  };
}

const orderOf = (f: DigitalFilter): number => Math.max(f.b.length, f.a.length) - 1;

function filterInit(log: NumberLog, f: DigitalFilter, rate: number, what: string): string {
  ensure(f.a[0] === 1, `${what}: a[0] is not 1`);
  const indent = "                ";
  return [
    "        {",
    `            ${log.real(rate, `${what} rate`)}, ${log.int(orderOf(f), `${what} order`)},  // ${what}`,
    `            ${realList(log, f.b, `${what} b`, indent)},`,
    `            ${realList(log, f.a, `${what} a`, indent)},`,
    "        },",
  ].join("\n");
}

export function filterTablesBody(log: NumberLog): string {
  const rates = GENERATED_RATES_HZ.map(rateFilters);
  const maxOrder = Math.max(...rates.flatMap((r) => [r.inputLowPass, ...r.bandFilter, ...r.makeup].map(orderOf)));
  const out: string[] = [
    "// B(z)/A(z) in ascending powers of z^-1, a[0] = 1, run as direct form II transposed with",
    "// max(len b, len a) − 1 = order states (block-sim.ts iir; compressor-sim.ts's make-up section).",
    "// Entries past a filter's own b or a are zero (aggregate initialisation), as block-sim.ts reads",
    "// a missing coefficient as 0.",
    `inline constexpr int kMaxFilterOrder = ${log.int(maxOrder, "kMaxFilterOrder")};`,
    "",
    "struct DigitalFilterTable {",
    "    double sampleRateHz;",
    "    int order;",
    "    double b[kMaxFilterOrder + 1];",
    "    double a[kMaxFilterOrder + 1];",
    "};",
    "",
    "// Per rate: the input low-pass and the four band filters (realisation.ts discretise, the chosen",
    "// realisation from the optimiser's design cache), and the four make-up sections (the bilinear",
    "// transform of M(s)/|M(1 kHz)|, gain-element.ts makeupTransfer, as compressor-sim.ts forms it).",
    "struct RateFilterTables {",
    "    double sampleRateHz;",
    "    DigitalFilterTable inputLowPass;",
    "    DigitalFilterTable bandFilter[4];",
    "    DigitalFilterTable makeup[4];",
    "};",
    "",
    `inline constexpr int kGeneratedRateCount = ${log.int(rates.length, "kGeneratedRateCount")};`,
    `inline constexpr double kGeneratedRatesHz[kGeneratedRateCount] = {${GENERATED_RATES_HZ.map((r, i) => log.real(r, `rate ${i}`)).join(", ")}};`,
    "",
    "inline constexpr RateFilterTables kFilterTables[kGeneratedRateCount] = {",
  ];
  for (const r of rates) {
    const fs = r.sampleRateHz;
    out.push("    {", `        ${log.real(fs, `rate ${fs}`)},  // sample rate, Hz`);
    out.push(filterInit(log, r.inputLowPass, fs, `${fs} Hz input low-pass`));
    out.push("        {");
    r.bandFilter.forEach((f, i) => out.push(filterInit(log, f, fs, `${fs} Hz band ${i + 1} filter`).replace(/^/gm, "    ")));
    out.push("        },", "        {");
    r.makeup.forEach((f, i) => out.push(filterInit(log, f, fs, `${fs} Hz band ${i + 1} make-up`).replace(/^/gm, "    ")));
    out.push("        },", "    },");
  }
  out.push(
    "};",
    "",
    "// Band limits at 48 kHz for plan B's P9: realisation.ts bandLimitHz(tf, 48000, 0.1 dB, 1 deg), Hz.",
    "struct BandLimits {",
    "    double inputLowPass;",
    "    double band[4];",
    "};",
    `inline constexpr BandLimits kBandLimit48kHz{${log.real(bandLimitHz(inputLowPass(), 48000, 0.1, 1), "band limit input low-pass")}, ` +
      `{${BANDS.map((b) => log.real(bandLimitHz(transferOf(b), 48000, 0.1, 1), `band limit band ${b}`)).join(", ")}}};`,
  );
  return out.join("\n");
}

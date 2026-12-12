// Provenance rows for the FET gain stage (gain-law.md) and the in-band limiter
// (block-model.md, "The limiter"). The fitted law comes from data/gain-law-fit.json, written by
// scripts/fit-gain-law.ts: its r0, Vp and Rs are fits to the vendored gain-stage sweep and are
// classed Estimated here, with that sweep named as their data.
import { readFileSync } from "node:fs";
import { abs, response } from "@/analog";
import { BANDS, type Band } from "@/detector";
import { attenuatorParts, makeupTransfer } from "@/gain-element";
import { GAIN_LAW_FIT_PATH, lawFor, loadGainLaws } from "@/gain-law-file";
import { limiterKnee, limiterNetwork } from "@/limiter";
import { limiterTable } from "@/limiter-table";
import { sig, type OtherInput, type RowSpec } from "@/provenance";

const GROUP = "Gain law";
const LIMITER = "Limiter";
const FIT_SRC = "`scripts/fit-gain-law.ts`, `src/gain-law.ts` (`data/gain-law-fit.json`); gain-law.md";
const LIMITER_SRC = "`src/limiter.ts`, `src/limiter-table.ts`; `scripts/block-model-report.ts`; block-model.md, \"The limiter\"";

interface FitMeta {
  sourceCommit: string;
  approvedAt: string;
  fitPoints: ReadonlyMap<Band, number>;
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function readFitMeta(path: string = GAIN_LAW_FIT_PATH): FitMeta {
  const raw: unknown = JSON.parse(readFileSync(path, "utf8"));
  if (!isRecord(raw) || !isRecord(raw.sweepSource) || !Array.isArray(raw.bands)) {
    throw new Error(`${path}: needs sweepSource and bands`);
  }
  const { sourceCommit, approvedAt } = raw.sweepSource;
  if (typeof sourceCommit !== "string" || typeof approvedAt !== "string") {
    throw new Error(`${path}: sweepSource needs sourceCommit and approvedAt`);
  }
  const fitPoints = new Map<Band, number>();
  for (const b of raw.bands) {
    if (!isRecord(b) || typeof b.band !== "number" || typeof b.fitPoints !== "number") {
      throw new Error(`${path}: every band needs band and fitPoints`);
    }
    const band = BANDS.find((x) => x === b.band);
    if (band === undefined) throw new Error(`${path}: band ${String(b.band)} is not 1-4`);
    fitPoints.set(band, b.fitPoints);
  }
  return { sourceCommit, approvedAt, fitPoints };
}

const SWEEP: OtherInput = { name: "gain-stage sweep", evidenceClass: "Simulated" };

function bandRows(band: Band, meta: FitMeta): RowSpec[] {
  const law = lawFor(loadGainLaws(), band);
  const points = meta.fitPoints.get(band);
  if (points === undefined) throw new Error(`gain-law-fit.json: no fitPoints for band ${band}`);
  const data =
    `Fitted to the vendored gain-stage sweep (\`tests/fixtures/a-type-encoder/gain-stage/\`, audio-circuits ${meta.sourceCommit.slice(0, 8)}, ` +
    `approved at ${meta.approvedAt.slice(0, 8)}), gainDb of ${points} points with both limiter flags false; ` +
    `fit residual max ${sig(law.residualDb.max, 3)} dB, RMS ${sig(law.residualDb.rms, 3)} dB`;
  const p = (num: string): string => `R${band}${num}`;
  const fets = [`Q${band}01`, `Q${band}02`];
  const fitCard = [...fets, p("06"), p("07"), p("08"), "SPF321_SHUNT.VTO", "SPF321_SHUNT.BETA"];
  const gate = [p("10"), p("11"), p("12")];
  const makeup = [p("15"), p("16"), p("17"), p("18"), `C${band}02`, ...(band === 1 ? [] : [`C${band}03`])];
  const m1k = 20 * Math.log10(abs(response(makeupTransfer(band), 1000)));
  const parts = attenuatorParts(band);
  const base = { group: GROUP } as const;
  const name = (s: string): string => `band ${band}: ${s}`;
  return [
    { ...base, name: name("r0"), value: sig(law.r0Ohm), unit: "ohm", card: fitCard, other: [SWEEP], method: "fit", obtained: `${data}. Rds = Rs + r0/(1 − Vgs/Vp) in each FET, inside the printed Rn06/Rn07/Rn08 divider`, source: FIT_SRC },
    { ...base, name: name("Vp"), value: sig(law.pinchOffV), unit: "V", card: fitCard, other: [SWEEP], method: "fit", obtained: data, source: FIT_SRC },
    {
      ...base,
      name: name("Rs (series term)"),
      value: sig(law.seriesOhm),
      unit: "ohm",
      card: fitCard,
      other: [SWEEP],
      method: "fit",
      obtained: `${data}. An effective parameter with no identified part (open question A10)`,
      source: FIT_SRC,
    },
    {
      ...base,
      name: name("G0 at 1 kHz"),
      value: sig(law.context.baselineGainDb1k),
      unit: "dB",
      card: [],
      other: [SWEEP],
      method: "simulation",
      obtained: "The sweep's baselineSmallSignalGainDb at 1 kHz; 0.74-0.79 dB below the card-value make-up gain (open question A11)",
      source: FIT_SRC,
    },
    {
      ...base,
      name: name("baseline control voltage Vc0"),
      value: sig(law.context.baselineControlV),
      unit: "V",
      card: [],
      other: [SWEEP],
      method: "simulation",
      obtained: "The range file's baseline row (.op V(ctl), integrator charge held); Vc = Vc0 + (c − c_rest)",
      source: FIT_SRC,
    },
    {
      ...base,
      name: name("source voltage Vs (Qn01, Qn02)"),
      value: `${sig(law.sourceVolts.qn01)}, ${sig(law.sourceVolts.qn02)}`,
      unit: "V",
      card: gate,
      other: [SWEEP],
      method: "formula",
      obtained: "k·Vc0 − Vgs at the baseline row (Vgs Simulated), so the law reproduces every recorded Vgs within 0.63 mV",
      source: FIT_SRC,
    },
    {
      ...base,
      name: name("gate scale k (Qn02)"),
      value: sig(parts.gateScaleQn02),
      unit: "none",
      card: gate,
      method: "formula",
      obtained: "Rn10/(Rn10 + Rn11 ∥ Rn12); Qn01's gate scale is 1. Rn11, Rn12 are AOT (audio-circuits U2)",
      source: "`src/gain-element.ts` (`attenuatorParts`); gain-law.md",
    },
    {
      ...base,
      name: name("make-up amplifier M(s), |M(1 kHz)|"),
      value: sig(m1k, 5),
      unit: "dB",
      card: makeup,
      method: "formula",
      obtained:
        "M(s) from Rn15-Rn18, Cn02 (and Cn03 in bands 2-4), ideal amplifier; the law uses only the shape M(f)/M(1 kHz) on top of G0. Rn17 is AOT (audio-circuits U2)",
      source: "`src/gain-element.ts` (`makeupTransfer`); gain-law.md, \"Form\"",
    },
  ];
}

function limiterRows(): RowSpec[] {
  const common = (f: (b: Band) => number, what: string): number => {
    const v = BANDS.map(f);
    const first = v[0];
    if (first === undefined || v.some((x) => Math.abs(x - first) > 1e-12 * Math.max(1, Math.abs(first)))) {
      throw new Error(`limiter ${what} differs between bands`);
    }
    return first;
  };
  const net = BANDS.flatMap((b) => [`R${b}19`, `R${b}20`]);
  const diodes = [...BANDS.flatMap((b) => [`D${b}00`, `D${b}01`]), "1N914.IS", "1N914.N", "1N914.RS"];
  const vt: OtherInput = { name: "VT at 300.15 K", evidenceClass: "Estimated" };
  return [
    {
      group: LIMITER,
      name: "all bands: divider Rn19/(Rn20 + Rn19)",
      value: sig(common((b) => limiterNetwork(b).divider, "divider")),
      unit: "none",
      card: net,
      method: "formula",
      obtained: "In band (Cn04, Cn05 shorts), the base node's Thevenin gain; already inside the sweep's G0",
      source: LIMITER_SRC,
    },
    {
      group: LIMITER,
      name: "all bands: source resistance Rn20 ∥ Rn19",
      value: sig(common((b) => limiterNetwork(b).rthOhm, "Rth")),
      unit: "ohm",
      card: net,
      method: "formula",
      obtained: "Rn20 ∥ Rn19",
      source: LIMITER_SRC,
    },
    {
      group: LIMITER,
      name: "all bands: knee, Thevenin drive",
      value: sig(common((b) => limiterKnee(b).ampVolts * limiterNetwork(b).divider, "knee"), 4),
      unit: "V",
      card: [...net, ...diodes],
      other: [vt],
      method: "formula",
      obtained: "Where the 1N914 pair's incremental conductance equals 1/Rth (the clipper's incremental gain halved); instantaneous volts. Qn05's base current neglected",
      source: LIMITER_SRC,
    },
    {
      group: LIMITER,
      name: "all bands: clipper small-signal gain",
      value: sig(common((b) => limiterTable(b).smallSignalGain, "small-signal gain")),
      unit: "none",
      card: [...net, ...diodes],
      other: [vt],
      method: "formula",
      obtained: "1/(1 + Rth·G_pair(0)); the block model drives the clipper with G0 divided by it, so it is not counted twice",
      source: "`src/limiter-table.ts`; gain-law.md, \"Through the clipper\"",
    },
  ];
}

export function gainRows(): RowSpec[] {
  const meta = readFitMeta();
  return [...BANDS.flatMap((b) => bandRows(b, meta)), ...limiterRows()];
}

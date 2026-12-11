import { readFileSync } from "node:fs";
import { join } from "node:path";
import type {
  CardEvidenceClass,
  CardUnit,
  CardValue,
  Semiconductor,
} from "@/card-values";

/** The sheet default tolerance (the sheet's key), applied to a part with no mark. */
export const TOLERANCE_DEFAULTS = { resistor: 0.05, capacitor: 0.2 } as const;

const CAT22 = "circuits/cat22";
const IO_FILE = `${CAT22}/sheet/io-and-filters.ts`;
const COMPRESSORS_FILE = `${CAT22}/sheet/compressors.ts`;
const SUMMATION_FILE = `${CAT22}/sheet/summation-and-outputs.ts`;
const FITTED_FILE = `${CAT22}/fitted-values.ts`;
const SUPPLIED_FILE = `${CAT22}/supplied-basis.ts`;
const SPF321_FILE = "lib/sim/models/SPF321.spice";

/** Every checkout path the reader reads; the revision check requires all of them clean. */
export const AUDITED_PATHS: readonly string[] = [
  CAT22,
  SPF321_FILE,
];

export interface AuditExtract {
  entries: CardValue[];
  semiconductors: Semiconductor[];
}

type Kind = "resistor" | "capacitor";

/** "4.75K" / "2200pF" / "0.047µF" to SI. Exponents are applied as text so 2200pF is exactly 2.2e-9. */
export function parseSheetValue(print: string, kind: Kind): { value: number; unit: CardUnit } {
  const m = /^(\d+(?:\.\d+)?|\.\d+)(K|k|M|pF|nF|µF|uF|F)?$/.exec(print.trim());
  const mantissa = m?.[1];
  if (m === null || mantissa === undefined) throw new Error(`Cannot parse ${kind} value "${print}"`);
  const suffix = m[2] ?? "";
  if (kind === "resistor") {
    const exp = suffix === "" ? 0 : suffix === "K" || suffix === "k" ? 3 : suffix === "M" ? 6 : null;
    if (exp === null) throw new Error(`Unit "${suffix}" is not valid for a resistor value "${print}"`);
    return { value: Number(`${mantissa}e${exp}`), unit: "ohm" };
  }
  const exp = suffix === "pF" ? -12 : suffix === "nF" ? -9 : suffix === "µF" || suffix === "uF" ? -6 : suffix === "F" ? 0 : null;
  if (exp === null) throw new Error(`Capacitor value "${print}" needs an explicit unit`);
  return { value: Number(`${mantissa}e${exp}`), unit: "F" };
}

export function parseTolerance(mark: string): number {
  const m = /^(\d+(?:\.\d+)?)%$/.exec(mark);
  const pct = m?.[1];
  if (pct === undefined) throw new Error(`Cannot parse tolerance mark "${mark}"`);
  return Number(`${pct}e-2`);
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function isEvidence(v: unknown): v is CardEvidenceClass {
  return v === "Documented" || v === "Derived" || v === "Simulated" || v === "Estimated";
}

type SheetValue = { printed: string } | { aot: true } | { unprinted: true };

interface SheetPartLike {
  designator: string;
  kind: string;
  value: SheetValue;
  type: string | undefined;
  tolerance: string | undefined;
  evidence: CardEvidenceClass;
}

function readSheetValue(v: unknown, who: string): SheetValue {
  if (isRecord(v)) {
    if (typeof v.printed === "string") return { printed: v.printed };
    if (v.aot === true) return { aot: true };
    if (v.unprinted === true) return { unprinted: true };
  }
  throw new Error(`${who}: unrecognised sheet value`);
}

function readSheetPart(v: unknown): SheetPartLike {
  if (!isRecord(v) || typeof v.designator !== "string" || typeof v.kind !== "string") {
    throw new Error("audio-circuits sheet part is malformed");
  }
  if (!isEvidence(v.evidence)) throw new Error(`${v.designator}: unrecognised evidence class`);
  if (v.type !== undefined && typeof v.type !== "string") throw new Error(`${v.designator}: type is not a string`);
  if (v.tolerance !== undefined && typeof v.tolerance !== "string") {
    throw new Error(`${v.designator}: tolerance is not a string`);
  }
  return {
    designator: v.designator,
    kind: v.kind,
    value: readSheetValue(v.value, v.designator),
    type: v.type,
    tolerance: v.tolerance,
    evidence: v.evidence,
  };
}

function readBlock(v: unknown, name: string): SheetPartLike[] {
  if (!isRecord(v) || !Array.isArray(v.parts)) throw new Error(`audio-circuits block ${name} is malformed`);
  return v.parts.map(readSheetPart);
}

async function loadModule(root: string, file: string): Promise<Record<string, unknown>> {
  const mod: unknown = await import(join(root, file));
  if (!isRecord(mod)) throw new Error(`${file} did not load as a module`);
  return mod;
}

function exported(mod: Record<string, unknown>, name: string, file: string): unknown {
  if (!(name in mod)) throw new Error(`${file} does not export ${name}`);
  return mod[name];
}

function blocksOf(mod: Record<string, unknown>, file: string, names: readonly string[]): SheetPartLike[][] {
  return names.map((n) => readBlock(exported(mod, n, file), n));
}

interface Fitted {
  value: string;
  evidence: CardEvidenceClass;
}

function readFitted(mod: Record<string, unknown>): Map<string, Fitted> {
  const table = exported(mod, "CAT22_FITTED_VALUES", FITTED_FILE);
  if (!isRecord(table)) throw new Error("CAT22_FITTED_VALUES is not a record");
  const out = new Map<string, Fitted>();
  for (const [d, f] of Object.entries(table)) {
    if (!isRecord(f) || typeof f.value !== "string" || !isEvidence(f.evidence)) {
      throw new Error(`CAT22_FITTED_VALUES.${d} is malformed`);
    }
    out.set(d, { value: f.value, evidence: f.evidence });
  }
  return out;
}

interface Working {
  value: string;
  evidence: CardEvidenceClass;
}

function readWorking(mod: Record<string, unknown>): Map<string, Working> {
  const table = exported(mod, "CAT22_WORKING_VALUES", SUPPLIED_FILE);
  if (!isRecord(table)) throw new Error("CAT22_WORKING_VALUES is not a record");
  const out = new Map<string, Working>();
  for (const [d, w] of Object.entries(table)) {
    if (!isRecord(w) || typeof w.value !== "string" || !isEvidence(w.evidence)) {
      throw new Error(`CAT22_WORKING_VALUES.${d} is malformed`);
    }
    out.set(d, { value: w.value, evidence: w.evidence });
  }
  return out;
}

function modelLineParameter(line: string, name: string, file: string): number {
  const m = new RegExp(`\\b${name}=([^\\s)]+)`, "i").exec(line);
  const raw = m?.[1];
  if (raw === undefined) throw new Error(`${file}: model line has no ${name}`);
  const sci = /^(-?[\d.]+(?:[eE][-+]?\d+)?)(p)?$/.exec(raw);
  const num = sci?.[1];
  if (sci === null || num === undefined) throw new Error(`${file}: cannot parse ${name}=${raw}`);
  const n = Number(num);
  const value = sci[2] === "p" ? Number(`${num}e-12`) : n;
  if (!Number.isFinite(value)) throw new Error(`${file}: ${name}=${raw} is not a number`);
  return value;
}

function readSpf321(root: string): CardValue[] {
  const text = readFileSync(join(root, SPF321_FILE), "utf8");
  const lines = text.split("\n").filter((l) => /^\.model\s+SPF321\s/i.test(l));
  const line = lines[0];
  if (lines.length !== 1 || line === undefined) {
    throw new Error(`${SPF321_FILE}: expected exactly one ".model SPF321" line, found ${lines.length}`);
  }
  if (!/EVIDENCE CLASS: ESTIMATED/.test(text)) {
    throw new Error(`${SPF321_FILE}: header no longer states EVIDENCE CLASS: ESTIMATED`);
  }
  const params: ReadonlyArray<readonly [string, CardUnit]> = [
    ["VTO", "V"],
    ["BETA", "A/V^2"],
    ["LAMBDA", "1/V"],
    ["CGS", "F"],
    ["CGD", "F"],
  ];
  return params.map(([name, unit]) => ({
    designator: `SPF321.${name}`,
    value: modelLineParameter(line, name, SPF321_FILE),
    unit,
    tolerance: null,
    evidenceClass: "Estimated",
    method: "derived",
    source: SPF321_FILE,
  }));
}

/** Read every card value the write-up cites from an audio-circuits checkout. */
export async function readAuditEntries(root: string): Promise<AuditExtract> {
  const io = await loadModule(root, IO_FILE);
  const comp = await loadModule(root, COMPRESSORS_FILE);
  const sum = await loadModule(root, SUMMATION_FILE);
  const fittedMod = await loadModule(root, FITTED_FILE);
  const suppliedMod = await loadModule(root, SUPPLIED_FILE);

  const compressors = exported(comp, "COMPRESSORS", COMPRESSORS_FILE);
  if (!Array.isArray(compressors)) throw new Error("COMPRESSORS is not an array");
  const groups: Array<{ parts: SheetPartLike[]; source: string }> = [
    ...blocksOf(io, IO_FILE, [
      "INPUT_STAGES", "FILTER_DRIVER", "BAND1_FILTER", "BAND2_DERIVATION", "BAND3_FILTER", "BAND4_FILTER",
    ]).map((parts) => ({ parts, source: IO_FILE })),
    ...compressors.map((b, i) => ({ parts: readBlock(b, `COMPRESSORS[${i}]`), source: COMPRESSORS_FILE })),
    ...blocksOf(sum, SUMMATION_FILE, ["SUMMATION", "TONE_SWITCH", "OUTPUT2_AMPLIFIER", "METER_AMPLIFIER"]).map(
      (parts) => ({ parts, source: SUMMATION_FILE }),
    ),
  ];

  const fitted = readFitted(fittedMod);
  const working = readWorking(suppliedMod);
  const entries: CardValue[] = [];
  const semiconductors: Semiconductor[] = [];
  const seen = new Set<string>();
  const usedFitted = new Set<string>();

  for (const { parts, source } of groups) {
    for (const p of parts) {
      if (seen.has(p.designator)) throw new Error(`Duplicate designator ${p.designator} in audio-circuits sheet`);
      seen.add(p.designator);
      if (p.kind === "bjt" || p.kind === "jfet" || p.kind === "diode") {
        const w = working.get(p.designator);
        if ("unprinted" in p.value) {
          if (w === undefined) throw new Error(`${p.designator}: unprinted type with no working value`);
          semiconductors.push({ designator: p.designator, type: w.value, evidenceClass: w.evidence, source: SUPPLIED_FILE });
        } else if (p.type !== undefined) {
          semiconductors.push({ designator: p.designator, type: p.type, evidenceClass: p.evidence, source });
        } else throw new Error(`${p.designator}: semiconductor with no type`);
        continue;
      }
      if (p.kind !== "resistor" && p.kind !== "capacitor") {
        throw new Error(`${p.designator}: unsupported kind ${p.kind}`);
      }
      if ("printed" in p.value) {
        const { value, unit } = parseSheetValue(p.value.printed, p.kind);
        const tolerance = p.tolerance === undefined ? TOLERANCE_DEFAULTS[p.kind] : parseTolerance(p.tolerance);
        entries.push({ designator: p.designator, value, unit, tolerance, evidenceClass: p.evidence, method: "printed", source });
        continue;
      }
      if (p.kind !== "resistor") throw new Error(`${p.designator}: non-resistor with no printed value`);
      const f = fitted.get(p.designator);
      if (f !== undefined) {
        usedFitted.add(p.designator);
        const { value, unit } = parseSheetValue(f.value, "resistor");
        entries.push({ designator: p.designator, value, unit, tolerance: null, evidenceClass: f.evidence, method: "fitted", source: FITTED_FILE });
        continue;
      }
      const w = working.get(p.designator);
      if (w === undefined) throw new Error(`${p.designator}: no printed, fitted or supplied value`);
      const { value, unit } = parseSheetValue(w.value, "resistor");
      const method = w.evidence === "Derived" ? "derived" : "supplied";
      entries.push({ designator: p.designator, value, unit, tolerance: null, evidenceClass: w.evidence, method, source: SUPPLIED_FILE });
    }
  }
  for (const d of fitted.keys()) {
    if (!usedFitted.has(d)) throw new Error(`Fitted value ${d} matches no sheet part`);
  }

  const fet = exported(fittedMod, "CAT22_FITTED_FET", FITTED_FILE);
  if (!isRecord(fet) || typeof fet.vto !== "number" || typeof fet.beta !== "number") {
    throw new Error("CAT22_FITTED_FET is malformed");
  }
  // CAT22_FITTED_FET carries no evidence field; fitted-values.ts classes the fit Estimated.
  const fitMeta = { tolerance: null, evidenceClass: "Estimated", method: "fitted", source: FITTED_FILE } as const;
  entries.push({ designator: "SPF321_SHUNT.VTO", value: fet.vto, unit: "V", ...fitMeta });
  entries.push({ designator: "SPF321_SHUNT.BETA", value: fet.beta, unit: "A/V^2", ...fitMeta });
  entries.push(...readSpf321(root));

  return { entries, semiconductors };
}

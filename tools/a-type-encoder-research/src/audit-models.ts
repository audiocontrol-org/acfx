// Device-model parameters and rail voltages read from an audio-circuits checkout: the SPICE
// model lines the card's parts map to (lib/sim/models) and the encoder's nominal rails
// (circuits/cat22/composition.ts, CAT22_ENCODER_RAILS).
import { readFileSync } from "node:fs";
import { join } from "node:path";
import type { CardEvidenceClass, CardUnit, CardValue } from "@/card-values";

export const MODELS_DIR = "lib/sim/models";
export const COMPOSITION_FILE = "circuits/cat22/composition.ts";

interface ModelSpec {
  /** The .model name, also the file stem under lib/sim/models. */
  model: string;
  /** The header text that must still state the file's evidence basis. */
  header: RegExp;
  params: ReadonlyArray<readonly [string, CardUnit]>;
}

/**
 * The model files the reader reads. Each parameter is classed Estimated: SPF321 and SFD108
 * are stand-ins by their own headers; 1N914 is an alias of a manufacturer's 1N4148 model,
 * used here for a type, not a measured part; BC168 and BC169 take the same stand-in
 * parameter set (Zetex BC414B).
 */
export const MODEL_SPECS: readonly ModelSpec[] = [
  {
    model: "SPF321",
    header: /EVIDENCE CLASS: ESTIMATED/,
    params: [["VTO", "V"], ["BETA", "A/V^2"], ["LAMBDA", "1/V"], ["CGS", "F"], ["CGD", "F"]],
  },
  { model: "1N914", header: /EVIDENCE CLASS: an ALIAS/, params: [["IS", "A"], ["N", "none"], ["RS", "ohm"]] },
  {
    model: "SFD108",
    header: /EVIDENCE CLASS: ESTIMATED/,
    params: [["IS", "A"], ["N", "none"], ["RS", "ohm"], ["ISR", "A"], ["NR", "none"]],
  },
  { model: "BC168", header: /the PARAMETERS are a stand-in/, params: [["BF", "none"]] },
  {
    model: "BC169",
    header: /the PARAMETERS are a stand-in/,
    params: [
      ["BF", "none"],
      ["IS", "A"],
      ["NF", "none"],
      ["ISE", "A"],
      ["NE", "none"],
    ],
  },
];

export const MODEL_FILES: readonly string[] = MODEL_SPECS.map((s) => `${MODELS_DIR}/${s.model}.spice`);

const SCALE: Readonly<Record<string, number>> = { "": 0, f: -15, p: -12, n: -9, u: -6, m: -3, k: 3 };

/** A SPICE number: "4.352e-9", ".6458", "19.43u", "3p". Unknown suffixes (including "meg") throw. */
export function parseSpiceNumber(raw: string): number {
  const m = /^(-?(?:\d+\.?\d*|\.\d+))([eE][-+]?\d+)?([a-zA-Z]*)$/.exec(raw.trim());
  const mantissa = m?.[1];
  const suffix = (m?.[3] ?? "").toLowerCase();
  if (m === null || mantissa === undefined) throw new Error(`Cannot parse SPICE number "${raw}"`);
  const exp = SCALE[suffix];
  if (exp === undefined) throw new Error(`Unsupported SPICE scale suffix "${suffix}" in "${raw}"`);
  const own = m[2];
  const value = own === undefined ? Number(`${mantissa}e${exp}`) : Number(`${mantissa}${own}`) * Math.pow(10, exp);
  if (!Number.isFinite(value)) throw new Error(`SPICE number "${raw}" is not finite`);
  return value;
}

/** The value of `name` (case-insensitive) on a .model line. */
export function modelLineParameter(line: string, name: string, file: string): number {
  const m = new RegExp(`(?:^|[\\s(])${name}=([^\\s)]+)`, "i").exec(line);
  const raw = m?.[1];
  if (raw === undefined) throw new Error(`${file}: model line has no ${name}`);
  return parseSpiceNumber(raw);
}

function readModel(root: string, spec: ModelSpec): CardValue[] {
  const file = `${MODELS_DIR}/${spec.model}.spice`;
  const text = readFileSync(join(root, file), "utf8");
  const lines = text.split("\n").filter((l) => new RegExp(`^\\.model\\s+${spec.model}\\s`, "i").test(l));
  const line = lines[0];
  if (lines.length !== 1 || line === undefined) {
    throw new Error(`${file}: expected exactly one ".model ${spec.model}" line, found ${lines.length}`);
  }
  if (!spec.header.test(text)) throw new Error(`${file}: header no longer matches ${spec.header}`);
  return spec.params.map(([name, unit]) => ({
    designator: `${spec.model}.${name}`,
    value: modelLineParameter(line, name, file),
    unit,
    tolerance: null,
    evidenceClass: "Estimated",
    method: "derived",
    source: file,
  }));
}

export function readModels(root: string): CardValue[] {
  return MODEL_SPECS.flatMap((s) => readModel(root, s));
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function isEvidence(v: unknown): v is CardEvidenceClass {
  return v === "Documented" || v === "Derived" || v === "Simulated" || v === "Estimated";
}

/** Every rail in CAT22_ENCODER_RAILS as a nominal voltage ("printed": the sheet's labels). */
export async function readRails(root: string): Promise<CardValue[]> {
  const mod: unknown = await import(join(root, COMPOSITION_FILE));
  if (!isRecord(mod) || !isRecord(mod.CAT22_ENCODER_RAILS)) {
    throw new Error(`${COMPOSITION_FILE} does not export CAT22_ENCODER_RAILS as a record`);
  }
  return Object.entries(mod.CAT22_ENCODER_RAILS).map(([name, rail]): CardValue => {
    if (!isRecord(rail) || typeof rail.volts !== "number" || !isEvidence(rail.evidence)) {
      throw new Error(`CAT22_ENCODER_RAILS.${name} is malformed`);
    }
    return {
      designator: name,
      value: rail.volts,
      unit: "V",
      tolerance: null,
      evidenceClass: rail.evidence,
      method: "printed",
      source: COMPOSITION_FILE,
    };
  });
}

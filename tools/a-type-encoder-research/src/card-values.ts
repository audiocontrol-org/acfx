import { readFileSync } from "node:fs";
import { resolve } from "node:path";

export type CardUnit = "ohm" | "F" | "V" | "A" | "A/V^2" | "1/V" | "none";
export type CardEvidenceClass = "Documented" | "Derived" | "Simulated" | "Estimated";
export type CardMethod = "printed" | "derived" | "fitted" | "supplied";

export interface CardValue {
  designator: string;
  value: number;
  unit: CardUnit;
  tolerance: number | null;
  evidenceClass: CardEvidenceClass;
  method: CardMethod;
  source: string;
}

/** A transistor or diode: a printed type, not a numeric value. */
export interface Semiconductor {
  designator: string;
  type: string;
  evidenceClass: CardEvidenceClass;
  source: string;
}

export interface CardValuesFile {
  auditCommit: string;
  toleranceDefaults: { resistor: number; capacitor: number };
  entries: readonly CardValue[];
  semiconductors: readonly Semiconductor[];
}

export const CARD_VALUES_PATH: string = resolve(
  import.meta.dir,
  "../../../docs/a-type-encoder/research/data/card-values.json",
);

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function isUnit(v: unknown): v is CardUnit {
  return v === "ohm" || v === "F" || v === "V" || v === "A" || v === "A/V^2" || v === "1/V" || v === "none";
}

function isEvidence(v: unknown): v is CardEvidenceClass {
  return v === "Documented" || v === "Derived" || v === "Simulated" || v === "Estimated";
}

function isMethod(v: unknown): v is CardMethod {
  return v === "printed" || v === "derived" || v === "fitted" || v === "supplied";
}

export function isCardValue(v: unknown): v is CardValue {
  return (
    isRecord(v) &&
    typeof v.designator === "string" &&
    typeof v.value === "number" &&
    Number.isFinite(v.value) &&
    isUnit(v.unit) &&
    (v.tolerance === null || typeof v.tolerance === "number") &&
    isEvidence(v.evidenceClass) &&
    isMethod(v.method) &&
    typeof v.source === "string"
  );
}

export function isSemiconductor(v: unknown): v is Semiconductor {
  return (
    isRecord(v) &&
    typeof v.designator === "string" &&
    typeof v.type === "string" &&
    isEvidence(v.evidenceClass) &&
    typeof v.source === "string"
  );
}

export function parseCardValuesFile(raw: unknown, where: string): CardValuesFile {
  if (!isRecord(raw)) throw new Error(`Invalid card values ${where}: not an object`);
  const { auditCommit, toleranceDefaults, entries, semiconductors } = raw;
  if (typeof auditCommit !== "string" || !/^[0-9a-f]{40}$/.test(auditCommit)) {
    throw new Error(`Invalid card values ${where}: auditCommit must be a 40-hex commit id`);
  }
  if (
    !isRecord(toleranceDefaults) ||
    typeof toleranceDefaults.resistor !== "number" ||
    typeof toleranceDefaults.capacitor !== "number"
  ) {
    throw new Error(`Invalid card values ${where}: toleranceDefaults must give resistor and capacitor`);
  }
  if (!Array.isArray(entries)) throw new Error(`Invalid card values ${where}: entries must be an array`);
  if (!Array.isArray(semiconductors)) {
    throw new Error(`Invalid card values ${where}: semiconductors must be an array`);
  }
  const seen = new Set<string>();
  const parsedEntries: CardValue[] = [];
  for (const [i, e] of entries.entries()) {
    if (!isCardValue(e)) throw new Error(`Invalid card values ${where}: entries[${i}] is malformed`);
    if (seen.has(e.designator)) throw new Error(`Invalid card values ${where}: duplicate ${e.designator}`);
    seen.add(e.designator);
    parsedEntries.push(e);
  }
  const parsedSemis: Semiconductor[] = [];
  for (const [i, s] of semiconductors.entries()) {
    if (!isSemiconductor(s)) throw new Error(`Invalid card values ${where}: semiconductors[${i}] is malformed`);
    parsedSemis.push(s);
  }
  return {
    auditCommit,
    toleranceDefaults: { resistor: toleranceDefaults.resistor, capacitor: toleranceDefaults.capacitor },
    entries: parsedEntries,
    semiconductors: parsedSemis,
  };
}

export function loadCardValuesFile(path: string = CARD_VALUES_PATH): CardValuesFile {
  const raw: unknown = JSON.parse(readFileSync(path, "utf8"));
  return parseCardValuesFile(raw, path);
}

export function loadCardValues(path: string = CARD_VALUES_PATH): ReadonlyMap<string, CardValue> {
  return new Map(loadCardValuesFile(path).entries.map((e) => [e.designator, e]));
}

export function cardValue(designator: string, values: ReadonlyMap<string, CardValue> = loadCardValues()): number {
  const found = values.get(designator);
  if (found === undefined) throw new Error(`No card value for designator ${designator}`);
  return found.value;
}

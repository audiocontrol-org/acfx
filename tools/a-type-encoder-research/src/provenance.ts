// The parameter provenance table (docs/a-type-encoder/research/provenance.md): one row per
// DSP parameter, with its value, unit, the card values it rests on, its evidence class, how
// it was obtained and the code that computes it.
//
// The evidence class is computed, not declared, so an Estimated input can never be promoted
// silently (input spec §5.3):
// - a card value keeps the class card-values.json gives it;
// - a fit is Estimated, whatever it was fitted to (audio-circuits classes its own fitted
//   values the same way); the row names the data it was fitted to;
// - an engineering estimate is Estimated;
// - a value read from a simulation is Simulated;
// - a formula or a numerical realisation takes the weakest class among its inputs:
//   Estimated if any input is Estimated, else Simulated if any input is Simulated, else
//   Derived.
import { resolve } from "node:path";
import type { CardValuesFile } from "@/card-values";

export type EvidenceClass = "Documented" | "Derived" | "Measured" | "Simulated" | "Estimated";

export type Method = "card value" | "formula" | "numerical realisation" | "fit" | "simulation" | "engineering estimate";

/** An input that is not a card value: a Simulated figure, a fit or an engineering choice. */
export interface OtherInput {
  name: string;
  evidenceClass: EvidenceClass;
}

export interface RowSpec {
  group: string;
  name: string;
  value: string;
  unit: string;
  /** Keys of card-values.json (designators, model parameters, rails) the value rests on. */
  card: readonly string[];
  other?: readonly OtherInput[];
  method: Method;
  /** How the value was obtained: the formula, the card value, or the fit and its data. */
  obtained: string;
  /** The code that computes it, and the write-up section that derives it. */
  source: string;
}

export interface ProvenanceRow {
  group: string;
  name: string;
  value: string;
  unit: string;
  /** The card-values.json keys the value rests on. */
  inputs: readonly string[];
  evidenceClass: EvidenceClass;
  method: Method;
  obtained: string;
  source: string;
}

export const PROVENANCE_DOC_PATH: string = resolve(import.meta.dir, "../../../docs/a-type-encoder/research/provenance.md");

export function classFor(method: Method, inputs: readonly EvidenceClass[]): EvidenceClass {
  switch (method) {
    case "fit":
    case "engineering estimate":
      return "Estimated";
    case "simulation":
      return "Simulated";
    case "card value": {
      const only = inputs[0];
      if (inputs.length !== 1 || only === undefined) {
        throw new Error(`a card-value row rests on exactly one card value, got ${inputs.length}`);
      }
      return only;
    }
    case "formula":
    case "numerical realisation":
      if (inputs.length === 0) throw new Error(`a ${method} row needs at least one input`);
      if (inputs.includes("Estimated")) return "Estimated";
      if (inputs.includes("Simulated")) return "Simulated";
      return "Derived";
  }
}

function cardClass(key: string, card: CardValuesFile): EvidenceClass {
  const entry = card.entries.find((e) => e.designator === key);
  if (entry !== undefined) return entry.evidenceClass;
  const semi = card.semiconductors.find((s) => s.designator === key);
  if (semi !== undefined) return semi.evidenceClass;
  throw new Error(`provenance: ${key} is not in card-values.json`);
}

export function buildRow(spec: RowSpec, card: CardValuesFile): ProvenanceRow {
  const classes = [...spec.card.map((k) => cardClass(k, card)), ...(spec.other ?? []).map((o) => o.evidenceClass)];
  return {
    group: spec.group,
    name: spec.name,
    value: spec.value,
    unit: spec.unit,
    inputs: [...spec.card],
    evidenceClass: classFor(spec.method, classes),
    method: spec.method,
    obtained: spec.obtained,
    source: spec.source,
  };
}

/** A finite number to `digits` significant figures; throws on NaN or infinity. */
export function sig(x: number, digits: number = 6): string {
  if (!Number.isFinite(x)) throw new Error(`provenance: value ${x} is not finite`);
  return x.toPrecision(digits);
}

function cell(text: string, field: string, row: ProvenanceRow): string {
  if (text.trim().length === 0) throw new Error(`provenance row "${row.group} | ${row.name}": empty ${field}`);
  return text.replaceAll("|", "\\|");
}

/** The card-value keys, listed in full (every designator stays checkable). */
function inputsCell(row: ProvenanceRow): string {
  return row.inputs.length === 0 ? "none (no card value)" : row.inputs.join(", ");
}

export function renderProvenanceTable(rows: readonly ProvenanceRow[]): string {
  const lines: string[] = [];
  let group = "";
  for (const row of rows) {
    if (row.group !== group) {
      group = row.group;
      if (lines.length > 0) lines.push("");
      lines.push(`### ${cell(group, "group", row)}`, "");
      lines.push("| Parameter | Value | Unit | Card values | Class | Method | How obtained | Computed by |");
      lines.push("|---|---|---|---|---|---|---|---|");
    }
    lines.push(
      `| ${cell(row.name, "name", row)} | ${cell(row.value, "value", row)} | ${cell(row.unit, "unit", row)} | ` +
        `${cell(inputsCell(row), "inputs", row)} | ${cell(row.evidenceClass, "evidence class", row)} | ` +
        `${cell(row.method, "method", row)} | ${cell(row.obtained, "obtained", row)} | ${cell(row.source, "source", row)} |`,
    );
  }
  return lines.join("\n");
}

function classCounts(rows: readonly ProvenanceRow[]): string {
  const order: readonly EvidenceClass[] = ["Documented", "Derived", "Measured", "Simulated", "Estimated"];
  return order.map((c) => `${c} ${rows.filter((r) => r.evidenceClass === c).length}`).join(", ");
}

export function renderProvenanceDoc(rows: readonly ProvenanceRow[], auditCommit: string): string {
  const fits = rows.filter((r) => r.method === "fit").length;
  return [
    "# Parameter provenance",
    "",
    "<!-- Generated by tools/a-type-encoder-research/scripts/provenance-table.ts. Do not edit by hand: change the generator and rerun it. -->",
    "",
    "One row per DSP parameter of the block model: its value, unit, the card values it rests on, its evidence class (input spec §5.3), how it was obtained and the code that computes it. The derivations are in the sections each row names.",
    "",
    `- **Card values** are keys of [\`data/card-values.json\`](data/card-values.json), audited against audio-circuits commit ${auditCommit}. The generator throws if a key is missing, so every designator here is in the card values.`,
    "- **Class is computed, not declared**, so an Estimated input is never promoted silently:",
    "  - a card value keeps its own class;",
    "  - a **fit** is **Estimated**, whatever it was fitted to, and the row names the data it was fitted to. No fitted value is presented as Derived;",
    "  - an engineering estimate is Estimated, and a value read from a simulation is Simulated;",
    "  - a formula, or a numerical realisation of one, takes the weakest class of its inputs: Estimated if any input is Estimated, else Simulated if any is Simulated, else Derived.",
    "- Where a section of the write-up gives a value a stronger label (for example \"Derived, BF Estimated\", or \"Derived: fitted to Simulated data\"), **this table's class is the one that binds**.",
    "- **Method** says how the value was obtained: card value, formula, numerical realisation (an optimised digital filter against a formula, not against data), fit, simulation or engineering estimate.",
    "- No parameter is fitted to C1-C6. The fits are the gain law (to the vendored gain-stage sweep only) and the common-line load G_L (to one audio-circuits Simulated run).",
    "- **Not in this table:** the plugin calibration relation (U37, Dolby Level ≈ 300 mV RMS at pin 10 at 850 Hz; [`calibration.md`](calibration.md)) and the test level scale (1.0 V RMS at pin 10 = 0 dBFS RMS; [`validation-method.md`](validation-method.md)). Both carry numeric values the operator decided on 2026-12-11, but neither is a parameter of the block model: one sets the plugin's level reference, the other the level at which the tests drive the model. Their classes are stated where they are defined.",
    "",
    `${rows.length} rows: ${classCounts(rows)}. Fits: ${fits}.`,
    "",
    renderProvenanceTable(rows),
    "",
  ].join("\n");
}

import { readFileSync } from "node:fs";
import { resolve } from "node:path";

export type Cell = number | string | boolean | null;

export interface FixtureSeries {
  variant: string;
  label: string;
  coordinates: Readonly<Record<string, number>>;
  columns: readonly string[];
  rows: readonly (readonly Cell[])[];
  internalCorrectnessOnly: boolean;
}

export interface Tolerance {
  quantity: string;
  plusMinus: number | null;
  unit: "dB" | "deg" | "percent";
  appliesTo: string;
  status: "approved" | "provisional";
  note: string;
}

export type CurveId = "C1" | "C2" | "C3" | "C4" | "C5" | "C6" | "gain-stage" | "control-voltage" | "detector-stages";

export const GAIN_STAGE_VALIDATION_CLASS = "fitting data (not an acceptance curve)";
export const CONTROL_VOLTAGE_VALIDATION_CLASS = "diagnostic (not fitting data, not an acceptance curve)";
export const DETECTOR_STAGES_VALIDATION_CLASS = "diagnostic (not fitting data, not an acceptance curve)";

export interface Fixture {
  curve: CurveId;
  quantity: string;
  provenance: Readonly<Record<string, unknown>>;
  tolerances: readonly Tolerance[];
  series: readonly FixtureSeries[];
  notes: readonly string[];
}

export const FIXTURE_DIR: string = resolve(
  import.meta.dir,
  "../../../tests/fixtures/a-type-encoder/reference",
);

export const GAIN_STAGE_DIR: string = resolve(
  import.meta.dir,
  "../../../tests/fixtures/a-type-encoder/gain-stage",
);

export const CONTROL_VOLTAGE_DIR: string = resolve(
  import.meta.dir,
  "../../../tests/fixtures/a-type-encoder/control-voltage",
);

export const DETECTOR_STAGES_DIR: string = resolve(
  import.meta.dir,
  "../../../tests/fixtures/a-type-encoder/detector-stages",
);

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function isCell(v: unknown): v is Cell {
  return v === null || typeof v === "number" || typeof v === "string" || typeof v === "boolean";
}

function isCurveId(v: unknown): v is CurveId {
  return (
    v === "C1" || v === "C2" || v === "C3" || v === "C4" || v === "C5" || v === "C6" || v === "gain-stage" ||
    v === "control-voltage" ||
    v === "detector-stages"
  );
}

function isStringArray(v: unknown): v is string[] {
  return Array.isArray(v) && v.every((x) => typeof x === "string");
}

function fail(file: string, field: string, expected: string): never {
  throw new Error(`Invalid fixture ${file}: field "${field}" ${expected}`);
}

function field(file: string, obj: Record<string, unknown>, name: string, path: string): unknown {
  if (!(name in obj)) fail(file, `${path}${name}`, "is missing");
  return obj[name];
}

function str(file: string, obj: Record<string, unknown>, name: string, path: string): string {
  const v = field(file, obj, name, path);
  if (typeof v !== "string") fail(file, `${path}${name}`, "must be a string");
  return v;
}

function parseTolerance(file: string, v: unknown, path: string): Tolerance {
  if (!isRecord(v)) return fail(file, path, "must be an object");
  const p = `${path}.`;
  const pm = field(file, v, "plusMinus", p);
  if (pm !== null && typeof pm !== "number") fail(file, `${p}plusMinus`, "must be a number or null");
  const unit = field(file, v, "unit", p);
  if (unit !== "dB" && unit !== "deg" && unit !== "percent") {
    return fail(file, `${p}unit`, 'must be "dB", "deg" or "percent"');
  }
  const status = field(file, v, "status", p);
  if (status !== "approved" && status !== "provisional") {
    return fail(file, `${p}status`, 'must be "approved" or "provisional"');
  }
  return {
    quantity: str(file, v, "quantity", p),
    plusMinus: pm,
    unit,
    appliesTo: str(file, v, "appliesTo", p),
    status,
    note: str(file, v, "note", p),
  };
}

function parseSeries(file: string, v: unknown, path: string): FixtureSeries {
  if (!isRecord(v)) return fail(file, path, "must be an object");
  const p = `${path}.`;
  const coords = field(file, v, "coordinates", p);
  if (!isRecord(coords)) return fail(file, `${p}coordinates`, "must be an object");
  const coordinates: Record<string, number> = {};
  for (const [k, c] of Object.entries(coords)) {
    if (typeof c !== "number") return fail(file, `${p}coordinates.${k}`, "must be a number");
    coordinates[k] = c;
  }
  const columns = field(file, v, "columns", p);
  if (!isStringArray(columns)) return fail(file, `${p}columns`, "must be an array of strings");
  const rawRows = field(file, v, "rows", p);
  if (!Array.isArray(rawRows)) return fail(file, `${p}rows`, "must be an array");
  const rows: Cell[][] = [];
  rawRows.forEach((r: unknown, i: number) => {
    if (!Array.isArray(r)) return fail(file, `${p}rows[${i}]`, "must be an array");
    const cells: Cell[] = [];
    r.forEach((c: unknown, j: number) => {
      if (!isCell(c)) return fail(file, `${p}rows[${i}][${j}]`, "must be a number, string, boolean or null");
      cells.push(c);
    });
    if (cells.length !== columns.length) {
      return fail(file, `${p}rows[${i}]`, `has ${cells.length} cells, expected ${columns.length}`);
    }
    rows.push(cells);
  });
  const ico = field(file, v, "internalCorrectnessOnly", p);
  if (typeof ico !== "boolean") return fail(file, `${p}internalCorrectnessOnly`, "must be a boolean");
  return {
    variant: str(file, v, "variant", p),
    label: str(file, v, "label", p),
    coordinates,
    columns,
    rows,
    internalCorrectnessOnly: ico,
  };
}

export function loadFixture(path: string): Fixture {
  const parsed: unknown = JSON.parse(readFileSync(path, "utf8"));
  if (!isRecord(parsed)) return fail(path, "(root)", "must be an object");
  const curve = field(path, parsed, "curve", "");
  if (!isCurveId(curve)) return fail(path, "curve", "must be one of C1..C6, gain-stage, control-voltage or detector-stages");
  const quantity = str(path, parsed, "quantity", "");
  const provenance = field(path, parsed, "provenance", "");
  if (!isRecord(provenance)) return fail(path, "provenance", "must be an object");
  if (curve === "gain-stage") {
    const vc = field(path, provenance, "validationClass", "provenance.");
    if (vc !== GAIN_STAGE_VALIDATION_CLASS) {
      return fail(path, "provenance.validationClass", `must be "${GAIN_STAGE_VALIDATION_CLASS}"`);
    }
  }
  if (curve === "control-voltage") {
    const vc = field(path, provenance, "validationClass", "provenance.");
    if (vc !== CONTROL_VOLTAGE_VALIDATION_CLASS) {
      return fail(path, "provenance.validationClass", `must be "${CONTROL_VOLTAGE_VALIDATION_CLASS}"`);
    }
  }
  if (curve === "detector-stages") {
    const vc = field(path, provenance, "validationClass", "provenance.");
    if (vc !== DETECTOR_STAGES_VALIDATION_CLASS) {
      return fail(path, "provenance.validationClass", `must be "${DETECTOR_STAGES_VALIDATION_CLASS}"`);
    }
  }
  const tols = field(path, parsed, "tolerances", "");
  if (!Array.isArray(tols)) return fail(path, "tolerances", "must be an array");
  const series = field(path, parsed, "series", "");
  if (!Array.isArray(series)) return fail(path, "series", "must be an array");
  const notes = field(path, parsed, "notes", "");
  if (!isStringArray(notes)) return fail(path, "notes", "must be an array of strings");
  if (curve === "gain-stage" && tols.length > 0) {
    return fail(path, "tolerances", "must be empty for a gain-stage fixture (fitting data)");
  }
  if (curve === "control-voltage" && tols.length > 0) {
    return fail(path, "tolerances", "must be empty for a control-voltage fixture (diagnostic)");
  }
  if (curve === "detector-stages" && tols.length > 0) {
    return fail(path, "tolerances", "must be empty for a detector-stages fixture (diagnostic)");
  }
  return {
    curve,
    quantity,
    provenance,
    tolerances: tols.map((t: unknown, i: number) => parseTolerance(path, t, `tolerances[${i}]`)),
    series: series.map((s: unknown, i: number) => parseSeries(path, s, `series[${i}]`)),
    notes,
  };
}

export function column(series: FixtureSeries, name: string): readonly Cell[] {
  const idx = series.columns.indexOf(name);
  if (idx < 0) {
    throw new Error(`Unknown column "${name}" in series "${series.variant}"; have: ${series.columns.join(", ")}`);
  }
  return series.rows.map((r) => {
    const c = r[idx];
    if (c === undefined) throw new Error(`Row too short for column "${name}"`);
    return c;
  });
}

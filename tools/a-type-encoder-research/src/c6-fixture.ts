// The afterDrive cells of the vendored C6 fixture, as compareC6 reads them, with the reason
// each null cell is excluded (from the fixture's own status and flag columns) and the C6
// tolerance (read from the fixture, not hard-coded).
import { column, type Cell, type Fixture, type FixtureSeries, type Tolerance } from "@/fixtures";
import type { C6Cell, Threshold } from "@/c6-measure";

function at(cells: readonly Cell[], i: number, name: string): Cell {
  const c = cells[i];
  if (c === undefined) throw new Error(`C6 fixture: column ${name} has no row ${i}`);
  return c;
}

function text(cells: readonly Cell[], i: number, name: string): string {
  const c = at(cells, i, name);
  if (typeof c !== "string") throw new Error(`C6 fixture: ${name}[${i}] must be a string, got ${String(c)}`);
  return c;
}

function flag(cells: readonly Cell[], i: number, name: string): boolean {
  const c = at(cells, i, name);
  if (typeof c !== "boolean") throw new Error(`C6 fixture: ${name}[${i}] must be a boolean, got ${String(c)}`);
  return c;
}

function time(cells: readonly Cell[], i: number, name: string): number | null {
  const c = at(cells, i, name);
  if (c !== null && typeof c !== "number") throw new Error(`C6 fixture: ${name}[${i}] must be a number or null`);
  return c;
}

function exclusion(series: FixtureSeries, i: number, which: Threshold): string {
  const prefix = which === "t10" ? "afterDriveT10" : "afterDriveT90";
  const status = text(column(series, `${prefix}Status`), i, `${prefix}Status`);
  if (status !== "resolved") return `fixture afterDrive ${which} status is ${status}`;
  if (!flag(column(series, "preSettled"), i, "preSettled")) return "fixture record not preSettled";
  if (!flag(column(series, "settled"), i, "settled")) return "fixture record not settled";
  if (flag(column(series, "afterDriveResolutionLimited"), i, "afterDriveResolutionLimited")) {
    return "fixture afterDriveResolutionLimited (3-cycle resolution rule)";
  }
  throw new Error(`C6 fixture: series ${series.label} row ${i} afterDrive ${which} is null with no recorded reason`);
}

function seriesCells(series: FixtureSeries): C6Cell[] {
  const f = series.coordinates.frequencyHz;
  if (f === undefined) throw new Error(`C6 fixture: series ${series.label} has no frequencyHz coordinate`);
  const sequence = column(series, "sequence");
  const step = column(series, "step");
  const out: C6Cell[] = [];
  for (let i = 0; i < series.rows.length; i++) {
    const s = text(step, i, "step");
    if (s !== "away" && s !== "back") throw new Error(`C6 fixture: step[${i}] is ${s}, not away or back`);
    const record = `${series.variant} ${f} Hz ${text(sequence, i, "sequence")}/${s}`;
    for (const which of ["t10", "t90"] as const) {
      const name = which === "t10" ? "afterDriveT10Seconds" : "afterDriveT90Seconds";
      const seconds = time(column(series, name), i, name);
      out.push({
        id: `${record} afterDrive ${which}`, record, which, step: s, frequencyHz: f, seconds,
        excludedReason: seconds === null ? exclusion(series, i, which) : null,
      });
    }
  }
  return out;
}

/** Every afterDrive cell of a C6 fixture, and its single percent tolerance. */
export function c6FixtureCells(fixture: Fixture): { cells: C6Cell[]; tolerance: Tolerance } {
  if (fixture.curve !== "C6") throw new Error(`c6FixtureCells: fixture is ${fixture.curve}, not C6`);
  const tolerance = fixture.tolerances.find((t) => t.unit === "percent");
  if (tolerance === undefined || fixture.tolerances.length !== 1) {
    throw new Error(`c6FixtureCells: expected one percent tolerance, found ${fixture.tolerances.length} tolerances`);
  }
  return { cells: fixture.series.flatMap(seriesCells), tolerance };
}

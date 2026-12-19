// The circuit side of the control-voltage comparison: the cells of the vendored CAT22
// control-voltage fixture (tests/fixtures/a-type-encoder/control-voltage, diagnostic). Rows are
// selected by the series' band coordinate and the run/inputDbv columns, never by position, and a
// null where a number is needed throws, naming the column. The zero-signal row's compressor and
// rise fields are null by design and are never read.
import { BANDS, isBand, type Band } from "@/detector";
import { column, type Cell, type Fixture, type FixtureSeries } from "@/fixtures";

export type DrivenLevel = -45 | -40 | -30;
export const DRIVEN_LEVELS: readonly DrivenLevel[] = [-45, -40, -30];

export interface CircuitCell {
  band: Band;
  inputDbv: DrivenLevel;
  controlMeanVolts: number;
  controlMinVolts: number;
  controlMaxVolts: number;
  controlRiseVolts: number;
  riseValid: boolean;
  compressorInputRms: number;
  compressorGainDb: number;
}

export interface CircuitZero {
  band: Band;
  controlMeanVolts: number;
}

export interface CircuitCells {
  driven: readonly CircuitCell[];
  zero: readonly CircuitZero[];
}

function seriesFor(fixture: Fixture, band: Band): FixtureSeries {
  const found = fixture.series.filter((s) => s.coordinates["band"] === band);
  if (found.length === 0) throw new Error(`control-voltage fixture: no series for band ${band}`);
  if (found.length > 1) throw new Error(`control-voltage fixture: ${found.length} series for band ${band}`);
  const s = found[0];
  if (s === undefined) throw new Error(`control-voltage fixture: no series for band ${band}`);
  return s;
}

function cellAt(series: FixtureSeries, row: number, name: string): Cell {
  const c = column(series, name)[row];
  if (c === undefined) throw new Error(`control-voltage fixture band ${series.coordinates["band"]}: no row ${row} in column "${name}"`);
  return c;
}

function where(series: FixtureSeries, row: number): string {
  return `control-voltage fixture band ${series.coordinates["band"]}, row ${row}`;
}

function numberAt(series: FixtureSeries, row: number, name: string): number {
  const c = cellAt(series, row, name);
  if (typeof c !== "number") throw new Error(`${where(series, row)}: column "${name}" must be a number, got ${c === null ? "null" : typeof c}`);
  return c;
}

function booleanAt(series: FixtureSeries, row: number, name: string): boolean {
  const c = cellAt(series, row, name);
  if (typeof c !== "boolean") throw new Error(`${where(series, row)}: column "${name}" must be a boolean, got ${c === null ? "null" : typeof c}`);
  return c;
}

/** The index of the one row matching the predicate; throws, naming the run, on none or several. */
function onlyRow(series: FixtureSeries, what: string, match: (run: Cell, level: Cell) => boolean): number {
  const runs = column(series, "run");
  const levels = column(series, "inputDbv");
  const hits: number[] = [];
  runs.forEach((run, i) => {
    if (match(run, levels[i] ?? null)) hits.push(i);
  });
  const band = series.coordinates["band"];
  if (hits.length === 0) throw new Error(`control-voltage fixture band ${band}: no ${what} run`);
  if (hits.length > 1) throw new Error(`control-voltage fixture band ${band}: ${hits.length} ${what} runs`);
  const i = hits[0];
  if (i === undefined) throw new Error(`control-voltage fixture band ${band}: no ${what} run`);
  return i;
}

function drivenCell(series: FixtureSeries, band: Band, level: DrivenLevel): CircuitCell {
  const r = onlyRow(series, `driven ${level} dBV`, (run, lvl) => run === "driven" && lvl === level);
  return {
    band,
    inputDbv: level,
    controlMeanVolts: numberAt(series, r, "controlMeanVolts"),
    controlMinVolts: numberAt(series, r, "controlMinVolts"),
    controlMaxVolts: numberAt(series, r, "controlMaxVolts"),
    controlRiseVolts: numberAt(series, r, "controlRiseVolts"),
    riseValid: booleanAt(series, r, "riseValid"),
    compressorInputRms: numberAt(series, r, "compressorInputRms"),
    compressorGainDb: numberAt(series, r, "compressorGainDb"),
  };
}

/** Each band's driven cells at -45, -40 and -30 dBV and its zero-signal control mean. */
export function circuitCells(fixture: Fixture): CircuitCells {
  if (fixture.curve !== "control-voltage") throw new Error(`circuitCells needs the control-voltage fixture, got ${fixture.curve}`);
  for (const s of fixture.series) {
    const b = s.coordinates["band"];
    if (b === undefined || !isBand(b)) throw new Error(`control-voltage fixture: series "${s.label}" has no band coordinate 1-4`);
  }
  const driven: CircuitCell[] = [];
  const zero: CircuitZero[] = [];
  for (const band of BANDS) {
    const series = seriesFor(fixture, band);
    const z = onlyRow(series, "zero-signal", (run) => run === "zero-signal");
    zero.push({ band, controlMeanVolts: numberAt(series, z, "controlMeanVolts") });
    for (const level of DRIVEN_LEVELS) driven.push(drivenCell(series, band, level));
  }
  return { driven, zero };
}

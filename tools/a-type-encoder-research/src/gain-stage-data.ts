// The vendored CAT22 gain-stage sweep (tests/fixtures/a-type-encoder/gain-stage/) as typed
// points: the sweep series of gain-stage.json, and per band the baseline operating point
// from gain-stage-range.json (its first row: the zero-signal control voltage, both FETs' Vgs
// and the 1 kHz small-signal gain). Levels are dBV at each band's stimulus node.
import { resolve } from "node:path";
import { column, GAIN_STAGE_DIR, loadFixture, type Cell, type Fixture, type FixtureSeries } from "@/fixtures";
import { isBand, type Band } from "@/detector";

export interface SweepPoint {
  band: Band;
  frequencyHz: number;
  controlVolts: number;
  inputDbv: number;
  gainDb: number;
  attenuationDb: number;
  /** baselineSmallSignalGainDb: the series' reference for attenuationDb. */
  baselineGainDb: number;
  settled: boolean;
  limiterActive: boolean;
  limiterAbsoluteActive: boolean;
}

/** A band's zero-signal operating point, from the first row of its range series. */
export interface GainStageContext {
  band: Band;
  baselineControlV: number;
  baselineVgs: { qn01: number; qn02: number };
  baselineGainDb1k: number;
}

export interface RangePoint {
  band: Band;
  controlVolts: number;
  smallSignalGainDb: number;
  attenuationDb: number;
  vgsQn01: number;
  vgsQn02: number;
}

export interface GainStageSweep {
  points: SweepPoint[];
  contexts: GainStageContext[];
  /** The range series (small-signal AC at 1 kHz); absent from synthetic sweeps. */
  range?: RangePoint[];
}

function num(cells: readonly Cell[], i: number, name: string, where: string): number {
  const c = cells[i];
  if (typeof c !== "number") throw new Error(`${where}: ${name}[${i}] must be a number, got ${String(c)}`);
  return c;
}

function bool(cells: readonly Cell[], i: number, name: string, where: string): boolean {
  const c = cells[i];
  if (typeof c !== "boolean") throw new Error(`${where}: ${name}[${i}] must be a boolean, got ${String(c)}`);
  return c;
}

function seriesBand(s: FixtureSeries): Band {
  const b = s.coordinates.band;
  if (b === undefined || !isBand(b)) throw new Error(`gain-stage series ${s.label} has no band 1-4 coordinate`);
  return b;
}

function sweepPoints(fixture: Fixture): SweepPoint[] {
  const out: SweepPoint[] = [];
  for (const s of fixture.series) {
    const band = seriesBand(s);
    const f = s.coordinates.frequencyHz;
    if (f === undefined) throw new Error(`gain-stage series ${s.label} has no frequencyHz coordinate`);
    const names = [
      "controlVolts", "inputDbv", "gainDb", "attenuationDb", "baselineSmallSignalGainDb",
      "settled", "limiterActive", "limiterAbsoluteActive",
    ] as const;
    const [ctl, lvl, gain, att, base, settled, lim, abs] = names.map((n) => column(s, n));
    if (ctl === undefined || lvl === undefined || gain === undefined || att === undefined || base === undefined
      || settled === undefined || lim === undefined || abs === undefined) {
      throw new Error(`gain-stage series ${s.label}: a column is missing`);
    }
    for (let i = 0; i < s.rows.length; i++) {
      out.push({
        band,
        frequencyHz: f,
        controlVolts: num(ctl, i, "controlVolts", s.label),
        inputDbv: num(lvl, i, "inputDbv", s.label),
        gainDb: num(gain, i, "gainDb", s.label),
        attenuationDb: num(att, i, "attenuationDb", s.label),
        baselineGainDb: num(base, i, "baselineSmallSignalGainDb", s.label),
        settled: bool(settled, i, "settled", s.label),
        limiterActive: bool(lim, i, "limiterActive", s.label),
        limiterAbsoluteActive: bool(abs, i, "limiterAbsoluteActive", s.label),
      });
    }
  }
  return out;
}

function rangePoints(fixture: Fixture): { range: RangePoint[]; contexts: GainStageContext[] } {
  const range: RangePoint[] = [];
  const contexts: GainStageContext[] = [];
  for (const s of fixture.series) {
    const band = seriesBand(s);
    const cols = ["controlVolts", "smallSignalGainDb", "attenuationDb", "vgsQn01", "vgsQn02"].map((n) => column(s, n));
    const [ctl, gain, att, v1, v2] = cols;
    if (ctl === undefined || gain === undefined || att === undefined || v1 === undefined || v2 === undefined) {
      throw new Error(`gain-stage range series ${s.label}: a column is missing`);
    }
    for (let i = 0; i < s.rows.length; i++) {
      range.push({
        band,
        controlVolts: num(ctl, i, "controlVolts", s.label),
        smallSignalGainDb: num(gain, i, "smallSignalGainDb", s.label),
        attenuationDb: num(att, i, "attenuationDb", s.label),
        vgsQn01: num(v1, i, "vgsQn01", s.label),
        vgsQn02: num(v2, i, "vgsQn02", s.label),
      });
    }
    const first = range.find((r) => r.band === band);
    if (first === undefined) throw new Error(`gain-stage range series ${s.label} is empty`);
    if (first.attenuationDb !== 0) throw new Error(`gain-stage range series ${s.label}: first row is not the baseline`);
    contexts.push({
      band,
      baselineControlV: first.controlVolts,
      baselineVgs: { qn01: first.vgsQn01, qn02: first.vgsQn02 },
      baselineGainDb1k: first.smallSignalGainDb,
    });
  }
  return { range, contexts };
}

export const GAIN_STAGE_SWEEP_PATH = resolve(GAIN_STAGE_DIR, "gain-stage.json");
export const GAIN_STAGE_RANGE_PATH = resolve(GAIN_STAGE_DIR, "gain-stage-range.json");

export function loadGainStageSweep(): GainStageSweep {
  const sweep = loadFixture(GAIN_STAGE_SWEEP_PATH);
  const rangeFixture = loadFixture(GAIN_STAGE_RANGE_PATH);
  if (sweep.curve !== "gain-stage" || rangeFixture.curve !== "gain-stage") {
    throw new Error("loadGainStageSweep: the vendored files are not gain-stage fixtures");
  }
  const { range, contexts } = rangePoints(rangeFixture);
  return { points: sweepPoints(sweep), contexts, range };
}

export function contextOf(sweep: GainStageSweep, band: Band): GainStageContext {
  const c = sweep.contexts.find((x) => x.band === band);
  if (c === undefined) throw new Error(`the gain-stage sweep has no baseline for band ${band}`);
  return c;
}

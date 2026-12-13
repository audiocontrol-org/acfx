import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import {
  baselineAgrees,
  circuitCells,
  compareVariant,
  eligibleCounts,
  gainLawResidualDb,
  levelAgrees,
  nearBoundary,
  riseAgreement,
  rippleGainSpreadDb,
  riseGainEffectDb,
  type CircuitCell,
  type ComparisonRow,
} from "@/control-voltage-comparison";
import type { BandControl } from "@/detector-variants";
import { CONTROL_VOLTAGE_DIR, loadFixture, type Cell, type Fixture } from "@/fixtures";
import { gainDb } from "@/gain-law";
import { GAIN_LAW_FIT_PATH, lawFor, loadGainLaws } from "@/gain-law-file";
import type { Band } from "@/detector";
import { readFileSync } from "node:fs";

const fixture = (): Fixture => loadFixture(join(CONTROL_VOLTAGE_DIR, "control-voltage.json"));
const laws = loadGainLaws();

function cellAt(cells: readonly CircuitCell[], band: Band, level: number): CircuitCell {
  const c = cells.find((x) => x.band === band && x.inputDbv === level);
  if (c === undefined) throw new Error(`no cell for band ${band} at ${level}`);
  return c;
}

/** The fixture with one driven row's cell replaced. */
function withCell(f: Fixture, band: number, level: number, name: string, value: Cell): Fixture {
  return {
    ...f,
    series: f.series.map((s) => {
      if (s.coordinates["band"] !== band) return s;
      const idx = s.columns.indexOf(name);
      const lvl = s.columns.indexOf("inputDbv");
      return { ...s, rows: s.rows.map((r) => (r[lvl] === level ? r.map((c, j) => (j === idx ? value : c)) : r)) };
    }),
  };
}

/** Block-model control means at -40 dBV (data/detector-sensitivity-report.txt). */
const REPORT_MEANS: Readonly<Record<Band, number>> = { 1: 2.98586, 2: 3.477723, 3: 3.054281, 4: 2.962354 };

function reportModel(change = 1e-6): BandControl[] {
  return ([1, 2, 3, 4] as const).map((band) => ({
    band,
    meanVolts: REPORT_MEANS[band],
    lastWindowChangeVolts: change,
    compressorInputRms: 0.01,
  }));
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

/** A band's baselineControlV read straight from gain-law-fit.json, not through the loader. */
function baselineFromFile(band: Band): number {
  const parsed: unknown = JSON.parse(readFileSync(GAIN_LAW_FIT_PATH, "utf8"));
  if (!isRecord(parsed) || !Array.isArray(parsed.bands)) throw new Error("gain-law-fit.json: no bands");
  for (const b of parsed.bands) {
    if (!isRecord(b) || b.band !== band || !isRecord(b.context)) continue;
    const v = b.context.baselineControlV;
    if (typeof v === "number") return v;
  }
  throw new Error(`gain-law-fit.json: no baselineControlV for band ${band}`);
}

function rowFor(rows: readonly ComparisonRow[], band: Band): ComparisonRow {
  const r = rows.find((x) => x.band === band);
  if (r === undefined) throw new Error(`no row for band ${band}`);
  return r;
}

describe("control-voltage comparison", () => {
  test("circuitCells reads the published -40 dBV control means and rises", () => {
    const { driven } = circuitCells(fixture());
    expect(driven.length).toBe(12);
    const means = [2.981152, 3.423657, 2.992977, 2.954739];
    const risesMv = [0.1697, 442.6788, 38.7652, 0.4696];
    ([1, 2, 3, 4] as const).forEach((band, i) => {
      const c = cellAt(driven, band, -40);
      expect(Math.abs(c.controlMeanVolts - (means[i] ?? NaN))).toBeLessThan(5e-7);
      expect(Math.abs(c.controlRiseVolts * 1000 - (risesMv[i] ?? NaN))).toBeLessThan(5e-5);
      expect(c.riseValid).toBe(true);
    });
    expect(Math.abs(cellAt(driven, 2, -40).controlRiseVolts - 0.4426788)).toBeLessThan(1e-7);
  });

  test("circuitCells reads the zero-signal means", () => {
    const { zero } = circuitCells(fixture());
    const means = [2.980983, 2.980979, 2.954212, 2.954269];
    expect(zero.map((z) => z.band)).toEqual([1, 2, 3, 4]);
    zero.forEach((z, i) => expect(Math.abs(z.controlMeanVolts - (means[i] ?? NaN))).toBeLessThan(5e-7));
  });

  test("circuitCells refuses a null where a number is needed, naming the column", () => {
    expect(() => circuitCells(withCell(fixture(), 2, -40, "compressorGainDb", null))).toThrow(/compressorGainDb/);
    expect(() => circuitCells(withCell(fixture(), 3, -30, "controlRiseVolts", null))).toThrow(/controlRiseVolts/);
    expect(() => circuitCells(withCell(fixture(), 1, -45, "riseValid", null))).toThrow(/riseValid/);
  });

  test("circuitCells refuses a missing band, run or column", () => {
    const f = fixture();
    expect(() => circuitCells({ ...f, series: f.series.filter((s) => s.coordinates["band"] !== 3) })).toThrow(/band 3/);
    const noZero: Fixture = {
      ...f,
      series: f.series.map((s) => ({ ...s, rows: s.rows.filter((r) => r[0] !== "zero-signal") })),
    };
    expect(() => circuitCells(noZero)).toThrow(/zero-signal/);
    const noLevel: Fixture = { ...f, series: f.series.map((s) => ({ ...s, rows: s.rows.filter((r) => r[1] !== -30) })) };
    expect(() => circuitCells(noLevel)).toThrow(/-30/);
    const noColumn: Fixture = {
      ...f,
      series: f.series.map((s) => ({ ...s, columns: s.columns.map((c) => (c === "controlMinVolts" ? "other" : c)) })),
    };
    expect(() => circuitCells(noColumn)).toThrow(/controlMinVolts/);
  });

  test("circuitCells gives the same cells when the series are reordered", () => {
    const f = fixture();
    const reordered: Fixture = { ...f, series: [...f.series].reverse().map((s) => ({ ...s, rows: [...s.rows].reverse() })) };
    expect(circuitCells(reordered)).toEqual(circuitCells(f));
  });

  test("a cell with riseValid false is excluded", () => {
    const circuit = circuitCells(withCell(fixture(), 3, -40, "riseValid", false));
    const rows = compareVariant("block-model", reportModel(), -40, circuit, laws);
    const r = rowFor(rows, 3);
    expect(r.excluded).toBe("circuit rise not valid");
    expect(r.riseAgrees).toBeNull();
    const counts = eligibleCounts(rows);
    expect(counts.excluded.map((e) => [e.row.band, e.reason])).toEqual([[3, "circuit rise not valid"]]);
  });

  test("a drifting model band is excluded", () => {
    const model = reportModel().map((b) => (b.band === 2 ? { ...b, lastWindowChangeVolts: -0.001 } : b));
    const rows = compareVariant("block-model", model, -40, circuitCells(fixture()), laws);
    expect(rowFor(rows, 2).excluded).toBe("model not stable");
    expect(rowFor(rows, 2).riseAgrees).toBeNull();
    expect(rowFor(rows, 1).excluded).toBeNull();
    // Both failing: the circuit's reason is reported.
    const both = compareVariant("block-model", model, -40, circuitCells(withCell(fixture(), 2, -40, "riseValid", false)), laws);
    expect(rowFor(both, 2).excluded).toBe("circuit rise not valid");
  });

  test("a zero circuit rise gives a null ratio and the absolute rule", () => {
    const a = riseAgreement(0.0005, 0);
    expect(a.rule).toBe("absolute-1mV");
    expect(a.ratio).toBeNull();
    expect(a.differenceVolts).toBe(0.0005);
    expect(a.agrees).toBe(true);
    expect(riseAgreement(0.0015, 0).agrees).toBe(false);
  });

  test("exactly 10 mV takes the relative rule", () => {
    const a = riseAgreement(0.0105, 0.01);
    expect(a.rule).toBe("relative-10pct");
    expect(a.ratio).toBeCloseTo(1.05, 12);
    expect(a.agrees).toBe(true);
    expect(riseAgreement(0.0115, 0.01).agrees).toBe(false);
    expect(riseAgreement(0.0105, 0.0099999).rule).toBe("absolute-1mV");
  });

  test("eligibleCounts uses the eligible denominator", () => {
    const model = reportModel().map((b) => (b.band === 4 ? { ...b, lastWindowChangeVolts: 0.002 } : b));
    const rows = compareVariant("block-model", model, -40, circuitCells(withCell(fixture(), 3, -40, "riseValid", false)), laws);
    const counts = eligibleCounts(rows);
    expect(counts.eligible).toBe(2);
    expect(counts.excluded.length).toBe(2);
    const agreeing = rows.filter((r) => r.excluded === null && r.riseAgrees === true).length;
    expect(counts.agrees).toBe(agreeing);
  });

  test("gainLawResidualDb is the law's gain at the circuit's mean control voltage and input level minus the circuit's gain", () => {
    const { driven } = circuitCells(fixture());
    for (const c of driven) {
      const law = lawFor(laws, c.band);
      const inDbv = 20 * Math.log10(c.compressorInputRms);
      expect(gainLawResidualDb(law, c)).toBe(gainDb(law, c.controlMeanVolts, inDbv, 1000) - c.compressorGainDb);
      expect(rippleGainSpreadDb(law, c)).toBe(gainDb(law, c.controlMinVolts, inDbv, 1000) - gainDb(law, c.controlMaxVolts, inDbv, 1000));
      expect(riseGainEffectDb(law, c, 0.01)).toBe(gainDb(law, c.controlMeanVolts, inDbv, 1000) - gainDb(law, c.controlMeanVolts + 0.01, inDbv, 1000));
      // The model rising more than the card loses gain: never a negative effect (the law is
      // flat below its control-voltage knee, so many cells give exactly 0).
      expect(riseGainEffectDb(law, c, 0.01)).toBeGreaterThanOrEqual(0);
    }
    // Where the law is active (band 2 at -40 dBV), a positive difference gives a positive effect.
    expect(riseGainEffectDb(lawFor(laws, 2), cellAt(driven, 2, -40), 0.01)).toBeGreaterThan(0);
    expect(() => gainLawResidualDb(lawFor(laws, 1), cellAt(driven, 2, -40))).toThrow(/band/);
  });

  test("gain-law reading is unresolved when the ripple spread is at least 0.25 dB", () => {
    const rows = compareVariant("block-model", reportModel(), -40, circuitCells(fixture()), laws);
    for (const r of rows) {
      if (Math.abs(r.gainLawResidualDb) <= 0.5) expect(r.gainLawReading).toBe("agrees");
      else if (Math.abs(r.rippleGainSpreadDb) >= 0.25) expect(r.gainLawReading).toBe("unresolved");
      else expect(r.gainLawReading).toBe("supports gain law");
    }
    // Band 2 at -40 dBV: the circuit's ripple spans about 9.5 mV of control voltage.
    const band2 = rowFor(rows, 2);
    expect(band2.rippleGainSpreadDb).toBeGreaterThan(0);
    // A synthetic cell whose gain is far from the law, with a wide ripple, is unresolved;
    // narrowing the ripple to nothing makes it support the gain law.
    const wide = circuitCells(withCell(withCell(fixture(), 2, -40, "compressorGainDb", 0), 2, -40, "controlMinVolts", 3.2));
    expect(rowFor(compareVariant("v", reportModel(), -40, wide, laws), 2).gainLawReading).toBe("unresolved");
    const c = cellAt(circuitCells(fixture()).driven, 2, -40);
    const narrow = circuitCells(
      withCell(withCell(withCell(fixture(), 2, -40, "compressorGainDb", 0), 2, -40, "controlMinVolts", c.controlMeanVolts), 2, -40, "controlMaxVolts", c.controlMeanVolts),
    );
    expect(rowFor(compareVariant("v", reportModel(), -40, narrow, laws), 2).gainLawReading).toBe("supports gain law");
  });

  test("agreement thresholds and the boundary band", () => {
    expect(baselineAgrees(0.0009)).toBe(true);
    expect(baselineAgrees(-0.001)).toBe(false);
    expect(levelAgrees(0.5)).toBe(true);
    expect(levelAgrees(-0.51)).toBe(false);
    expect(nearBoundary(0.5, 1)).toBe(true);
    expect(nearBoundary(-1.5, 1)).toBe(true);
    expect(nearBoundary(0.49, 1)).toBe(false);
    expect(nearBoundary(1.51, 1)).toBe(false);
  });

  test("compareVariant on the block model's -40 dBV report values gives band 2 model rise 0.496744 V", () => {
    const fileBaseline = baselineFromFile(2);
    expect(lawFor(laws, 2).context.baselineControlV).toBe(fileBaseline);
    const rows = compareVariant("block-model", reportModel(), -40, circuitCells(fixture()), laws);
    const r = rowFor(rows, 2);
    expect(r.modelRiseVolts).toBe(3.477723 - fileBaseline);
    expect(r.modelRiseVolts).toBeCloseTo(0.496744, 6);
    expect(r.circuitRiseVolts).toBeCloseTo(0.4426788, 7);
    expect(r.riseRule).toBe("relative-10pct");
    expect(r.riseRatio).toBeCloseTo(r.modelRiseVolts / r.circuitRiseVolts, 12);
    expect(r.variant).toBe("block-model");
    expect(r.inputDbv).toBe(-40);
    expect(r.baselineDifferenceVolts).toBe(fileBaseline - 2.9809786266161225);
    expect(r.modelInputDbv).toBe(20 * Math.log10(0.01));
    expect(r.inputLevelDifferenceDb).toBe(r.modelInputDbv - r.circuitInputDbv);
  });
});

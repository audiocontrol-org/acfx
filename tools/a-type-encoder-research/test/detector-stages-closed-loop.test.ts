import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import { acRms } from "@/ac-rms";
import { circuitCells, riseGainEffectDb } from "@/control-voltage-comparison";
import { BANDS, type Band } from "@/detector";
import { modelGainDb } from "@/detector-replay";
import { cardStageCells, cardTheveninGainDb, cardTransfers, circuitCellFor, replayDrive, theveninMix, type CardStageCell } from "@/detector-stages-card";
import {
  C_READINGS,
  cardDriveCell,
  compareClosedLoop,
  eligibleCounts,
  NOT_DISCRIMINATING,
  type CardDriveCell,
  type ClosedLoopRow,
} from "@/detector-stages-comparison";
import { loadDetectorStagesTraces, traceFor } from "@/detector-stages-traces";
import { GAIN_CORRECTION, type BandStages } from "@/detector-variants";
import { CONTROL_VOLTAGE_DIR, DETECTOR_STAGES_DIR, loadFixture } from "@/fixtures";
import { lawFor, loadGainLaws } from "@/gain-law-file";

const laws = loadGainLaws();
const card = cardStageCells(loadFixture(join(DETECTOR_STAGES_DIR, "detector-stages.json")));
const circuits = circuitCells(loadFixture(join(CONTROL_VOLTAGE_DIR, "control-voltage.json")));
const traces = loadDetectorStagesTraces(join(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));
const drives: CardDriveCell[] = BANDS.flatMap((b) => [-45, -40, -30].map((l) => cardDriveCell(traceFor(traces, b, l))));

function cardAt(band: Band, level: number): CardStageCell {
  const c = card.driven.find((x) => x.band === band && x.inputDbv === level);
  if (c === undefined) throw new Error(`no card cell for band ${band} at ${level}`);
  return c;
}

function driveAt(band: Band, level: number): CardDriveCell {
  const d = drives.find((x) => x.band === band && x.inputDbv === level);
  if (d === undefined) throw new Error(`no drive cell for band ${band} at ${level}`);
  return d;
}

/** Model stages equal to the card's at -40 dBV, with the drive equal to the card's a (so the efficiencies match). */
function cardLike(level: number, change = 0, tp66Scale = 1): BandStages[] {
  return BANDS.map((band) => {
    const c = cardAt(band, level);
    const d = driveAt(band, level);
    return {
      band,
      theveninMixRms: d.theveninMixRms,
      driveRms: d.differentialRms,
      rises: { tp67: c.rises.rectifier, tp66: c.rises.preIntegrator * tp66Scale, tp65: c.rises.follower, line: c.rises.control },
      lastWindowChanges: { tp67: 0, tp66: 0, tp65: change, line: 0 },
    };
  });
}

function rowOf(rows: readonly ClosedLoopRow[], band: Band, quantity: string): ClosedLoopRow {
  const r = rows.find((x) => x.band === band && x.quantity === quantity);
  if (r === undefined) throw new Error(`no ${quantity} row for band ${band}`);
  return r;
}

describe("the card's drive cell", () => {
  test("cardDriveCell is the Thevenin mix's AC RMS, the Thevenin gains and a's AC RMS of the trace", () => {
    const t = traceFor(traces, 2, -40);
    const d = cardDriveCell(t);
    expect(d.band).toBe(2);
    expect(d.inputDbv).toBe(-40);
    expect(d.theveninMixRms).toBe(acRms(theveninMix(t)));
    expect(d.theveninGainDb).toEqual(cardTheveninGainDb(t));
    expect(d.differentialRms).toBe(replayDrive(t).differentialRms);
    expect(() => cardDriveCell(traceFor(traces, 2, null))).toThrow(/driven/);
  });
});

describe("(C) closed loop", () => {
  test("every quantity is reported per band; no first stage is named", () => {
    const rows = compareClosedLoop("block-model", cardLike(-40), -40, card.driven, drives, circuits, laws);
    const quantities = [
      "thevenin mix", "running gain (emitter)", "running gain (collector)",
      "tp67 rise", "tp66 rise", "tp65 rise", "line rise",
      "rectifier efficiency", "tp66/tp67", "tp65/tp66", "line/tp65",
    ];
    for (const band of BANDS) expect(rows.filter((r) => r.band === band).map((r): string => r.quantity)).toEqual(quantities);
    expect(JSON.stringify(rows)).not.toMatch(/first stage/i);
    for (const r of rows) expect(r.variant).toBe("block-model");
  });

  test("a model equal to the card agrees, and its transfer ratios read \"weakens ...\" where discriminating", () => {
    const rows = compareClosedLoop("block-model", cardLike(-40), -40, card.driven, drives, circuits, laws);
    const mix = rowOf(rows, 2, "thevenin mix");
    expect(mix.kind).toBe("mix");
    expect(mix.agrees).toBe(true);
    for (const q of ["tp66/tp67", "tp65/tp66", "line/tp65", "rectifier efficiency"]) {
      const r = rowOf(rows, 2, q);
      expect(r.discriminating).toBe(true);
      expect(r.agrees).toBe(true);
      expect(r.reading).toBe("weakens that stage, under that variant, as a source of the excess");
    }
    expect(C_READINGS.weakens).toBe("weakens that stage, under that variant, as a source of the excess");
    const rise = rowOf(rows, 2, "tp67 rise");
    expect(rise.agrees).toBe(true);
    expect(rise.reading).toBeNull();
    for (const q of ["tp67 rise", "tp66/tp67"]) {
      const flat = rowOf(rows, 1, q);
      expect(flat.discriminating).toBe(false);
      expect(flat.agrees).toBeNull();
      expect(flat.reading).toBe(NOT_DISCRIMINATING);
    }
  });

  test("a transfer ratio that does not agree reads \"supports ...\", carried at the card's rise into that stage", () => {
    const rows = compareClosedLoop("gain-corrected", cardLike(-40, 0, 1.03), -40, card.driven, drives, circuits, laws);
    const c = cardAt(2, -40);
    const t = cardTransfers(c);
    const r = rowOf(rows, 2, "tp66/tp67");
    if (r.kind !== "transfer") throw new Error("tp66/tp67 is a transfer row");
    expect(r.model).toBeCloseTo((1.03 * c.rises.preIntegrator) / c.rises.rectifier, 12);
    expect(r.card).toBe(t.tp66OverTp67);
    expect(r.lineEquivalentVolts).toBeCloseTo((r.model - r.card) * c.rises.rectifier * t.tp65OverTp66 * t.lineOverTp65, 12);
    expect(r.gainEffectDb).toBe(riseGainEffectDb(lawFor(laws, 2), circuitCellFor(circuits, 2, -40), r.lineEquivalentVolts));
    expect(r.agrees).toBe(false);
    expect(r.reading).toBe("supports that stage, under that variant, as a source of the excess");
    const rise = rowOf(rows, 2, "tp66 rise");
    if (rise.kind !== "rise") throw new Error("tp66 rise is a rise row");
    expect(rise.lineEquivalentVolts).toBeCloseTo(0.03 * c.rises.preIntegrator * t.tp65OverTp66 * t.lineOverTp65, 12);
    expect(rise.rule).toBe("relative-10pct");
    expect(rise.ruleAgrees).toBe(true);
  });

  test("the running gain is beside the card's Thevenin gains and the variant's defined gain", () => {
    const rows = compareClosedLoop("gain-corrected", cardLike(-40), -40, card.driven, drives, circuits, laws);
    const r = rowOf(rows, 2, "running gain (emitter)");
    if (r.kind !== "gain") throw new Error("running gain is a gain row");
    const d = driveAt(2, -40);
    expect(r.modelDb).toBeCloseTo(20 * Math.log10(d.differentialRms / d.theveninMixRms), 12);
    expect(r.cardDb).toBe(d.theveninGainDb.emitter);
    expect(r.differenceDb).toBeCloseTo(r.modelDb - r.cardDb, 12);
    expect(r.definedGainDb).toBe(modelGainDb(2, GAIN_CORRECTION));
    expect(r.discriminating).toBeNull();
    expect(r.reading).toBeNull();
    expect(() => compareClosedLoop("no-such-variant", cardLike(-40), -40, card.driven, drives, circuits, laws)).toThrow(/no-such-variant/);
  });

  test("a drifting model output excludes the cell; counts use the eligible denominator per band", () => {
    const stages = cardLike(-40).map((s) => (s.band === 3 ? { ...s, lastWindowChanges: { ...s.lastWindowChanges, line: 0.0015 } } : s));
    const rows = compareClosedLoop("block-model", stages, -40, card.driven, drives, circuits, laws);
    for (const r of rows.filter((x) => x.band === 3)) {
      expect(r.excluded).toBe("model not stable");
      expect(r.agrees).toBeNull();
      expect(r.reading).toBeNull();
    }
    const counts = eligibleCounts(rows);
    expect(counts.perBand.get(3)).toEqual({ eligible: 0, discriminating: 0, agrees: 0 });
    expect(counts.excluded.length).toBe(11);
    expect(counts.total.eligible).toBe(33);
  });

  test("an unstable card node excludes the cell", () => {
    const c = cardAt(2, -40);
    const drifting: CardStageCell = { ...c, changes: { ...c.changes, preIntegrator: { at: -0.0011, zeroSignal: 0 } } };
    const cells = card.driven.map((x) => (x.band === 2 && x.inputDbv === -40 ? drifting : x));
    const rows = compareClosedLoop("block-model", cardLike(-40), -40, cells, drives, circuits, laws);
    for (const r of rows.filter((x) => x.band === 2)) expect(r.excluded).toBe("card node not stable");
  });
});

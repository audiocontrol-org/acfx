import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import { acRms } from "@/ac-rms";
import { circuitCells, riseGainEffectDb } from "@/control-voltage-comparison";
import { BANDS, type Band } from "@/detector";
import { modelGainDb } from "@/detector-replay";
import { cardStageCells, cardTheveninGainDb, cardTransfers, circuitCellFor, replayDrive, theveninMix, type CardStageCell } from "@/detector-stages-card";
import {
  byConstructionReading,
  cSupports,
  cWeakens,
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

  test("a model close to the card agrees; the ratios that are 1 by construction give no reading (operator, 2026-12-14, Task 6 review I1)", () => {
    const rows = compareClosedLoop("block-model", cardLike(-40, 0, 1.001), -40, card.driven, drives, circuits, laws);
    const mix = rowOf(rows, 2, "thevenin mix");
    expect(mix.kind).toBe("mix");
    expect(mix.agrees).toBe(true);
    const omission = { "tp66/tp67": "Qn09 base current", "tp65/tp66": "follower Vbe", "line/tp65": "control-line leak" } as const;
    for (const band of BANDS) {
      for (const [q, o] of Object.entries(omission)) {
        const r = rowOf(rows, band, q);
        expect(r.kind).toBe("constructed");
        expect(r.discriminating).toBeNull();
        expect(r.agrees).toBeNull();
        expect(r.nearBoundary).toBeNull();
        expect(String(r.reading)).toBe(`no reading: the model's ratio is 1 by construction; this is R3's omission '${o}', sized there (same in every variant)`);
      }
    }
    expect(byConstructionReading("follower Vbe")).toBe("no reading: the model's ratio is 1 by construction; this is R3's omission 'follower Vbe', sized there (same in every variant)");
    expect(cWeakens("rectifier efficiency")).toBe("weakens rectifier efficiency, under this variant, as a source of the excess");
    expect(cSupports("rectifier efficiency")).toBe("supports rectifier efficiency, under this variant, as a source of the excess");
    const rise = rowOf(rows, 2, "tp66 rise");
    expect(rise.agrees).toBe(true);
    expect(rise.reading).toBeNull();
    // Equal to the card exactly: no difference to read (operator, 2026-12-14).
    for (const q of ["tp67 rise", "rectifier efficiency"]) expect(rowOf(rows, 2, q).reading).toBe(NOT_DISCRIMINATING);
    for (const q of ["tp66 rise", "rectifier efficiency"]) {
      const flat = rowOf(rows, 1, q);
      expect(flat.discriminating).toBe(false);
      expect(flat.agrees).toBeNull();
      expect(flat.reading).toBe(NOT_DISCRIMINATING);
    }
  });

  test("the rectifier efficiency close to the card reads \"weakens rectifier efficiency, ...\"", () => {
    const stages = cardLike(-40).map((s) => (s.band === 2 ? { ...s, rises: { ...s.rises, tp67: s.rises.tp67 * 1.001 } } : s));
    const r = rowOf(compareClosedLoop("block-model", stages, -40, card.driven, drives, circuits, laws), 2, "rectifier efficiency");
    expect(r.discriminating).toBe(true);
    expect(r.agrees).toBe(true);
    expect(r.reading).toBe(cWeakens("rectifier efficiency"));
  });

  test("the rectifier efficiency below the card that does not agree reads \"rectifier efficiency, under this variant, departs below the card\"", () => {
    const stages = cardLike(-40).map((s) => (s.band === 2 ? { ...s, rises: { ...s.rises, tp67: s.rises.tp67 * 0.97 } } : s));
    const r = rowOf(compareClosedLoop("gain-corrected", stages, -40, card.driven, drives, circuits, laws), 2, "rectifier efficiency");
    if (r.kind !== "transfer") throw new Error("rectifier efficiency is a transfer row");
    expect(r.gainEffectDb).toBeLessThan(-0.25);
    expect(r.agrees).toBe(false);
    expect(r.reading).toBe("rectifier efficiency, under this variant, departs below the card");
  });

  test("the rectifier efficiency above the card that does not agree reads \"supports ...\", carried at the card's a; the ratios carry their raw figures", () => {
    const stages = cardLike(-40, 0, 1.03).map((s) => (s.band === 2 ? { ...s, rises: { ...s.rises, tp67: s.rises.tp67 * 1.03 } } : s));
    const rows = compareClosedLoop("gain-corrected", stages, -40, card.driven, drives, circuits, laws);
    const c = cardAt(2, -40);
    const d = driveAt(2, -40);
    const t = cardTransfers(c);
    const e = rowOf(rows, 2, "rectifier efficiency");
    if (e.kind !== "transfer") throw new Error("rectifier efficiency is a transfer row");
    expect(e.lineEquivalentVolts).toBeCloseTo((e.model - e.card) * d.differentialRms * t.tp66OverTp67 * t.tp65OverTp66 * t.lineOverTp65, 12);
    expect(e.agrees).toBe(false);
    expect(e.reading).toBe("supports rectifier efficiency, under this variant, as a source of the excess");
    expect(e.cardRiseVolts).toBe(c.rises.rectifier);
    const r = rowOf(rows, 2, "tp66/tp67");
    if (r.kind !== "constructed") throw new Error("tp66/tp67 is a by-construction row");
    expect(r.model).toBeCloseTo(c.rises.preIntegrator / c.rises.rectifier, 12);
    expect(r.card).toBe(t.tp66OverTp67);
    expect(r.lineEquivalentVolts).toBeCloseTo((r.model - r.card) * c.rises.rectifier * t.tp65OverTp66 * t.lineOverTp65, 12);
    expect(r.gainEffectDb).toBe(riseGainEffectDb(lawFor(laws, 2), circuitCellFor(circuits, 2, -40), r.lineEquivalentVolts));
    expect(r.omission).toBe("Qn09 base current");
    const byQuantity = { "tp66/tp67": c.rises.rectifier, "tp65/tp66": c.rises.preIntegrator, "line/tp65": c.rises.follower };
    for (const [q, rise] of Object.entries(byQuantity)) {
      const x = rowOf(rows, 2, q);
      if (x.kind !== "constructed") throw new Error(`${q} is a by-construction row`);
      expect(x.cardRiseVolts).toBe(rise);
    }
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

  test("a drifting model output excludes the rows; counts use the eligible denominator per band", () => {
    const drift = { tp67: 0.0015, tp66: -0.0015, tp65: 0.0015, line: 0.0015 };
    const stages = cardLike(-40).map((s) => (s.band === 3 ? { ...s, lastWindowChanges: drift } : s));
    const rows = compareClosedLoop("block-model", stages, -40, card.driven, drives, circuits, laws);
    for (const r of rows.filter((x) => x.band === 3)) {
      expect(r.excluded).toBe("model not stable");
      expect(r.agrees).toBeNull();
      expect(r.reading).toBeNull();
    }
    const counts = eligibleCounts(rows);
    expect(counts.byKind.get("transfer")?.perBand.get(3)).toEqual({ eligible: 0, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: false });
    expect(counts.byKind.get("constructed")?.perBand.get(3)).toEqual({ eligible: 0, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: false });
    expect(counts.excluded.length).toBe(11);
    expect(counts.byKind.get("transfer")?.total.eligible).toBe(3);
    expect(counts.byKind.get("constructed")?.total.eligible).toBe(9);
  });

  test("counts are by row kind: gains and the mix are not subject to the rule, and the rises' and mix's agreement is counted as reported, not read", () => {
    const rows4 = compareClosedLoop("block-model", cardLike(-40, 0, 1.001), -40, card.driven, drives, circuits, laws);
    const counts = eligibleCounts(rows4);
    expect([...counts.byKind.keys()]).toEqual(["mix", "gain", "rise", "transfer", "constructed"]);
    const mix = counts.byKind.get("mix")?.total;
    expect(mix).toEqual({ eligible: 4, discriminating: 0, notSubject: 4, agrees: 4, reportedOnly: true });
    const gain = counts.byKind.get("gain")?.total;
    expect(gain?.discriminating).toBe(0);
    expect(gain?.notSubject).toBe(8);
    expect(gain?.reportedOnly).toBe(false);
    const rise = counts.byKind.get("rise")?.total;
    expect(rise?.reportedOnly).toBe(true);
    expect(rise?.agrees).toBe(rows4.filter((r) => r.kind === "rise" && r.agrees === true).length);
    expect(rise?.notSubject).toBe(0);
    expect(rise?.discriminating).toBe(1);
    expect(counts.byKind.get("transfer")?.total).toEqual({ eligible: 4, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: false });
    // The ratios that are 1 by construction: not subject to the rule, never agreeing (operator, 2026-12-14, Task 6 review I1).
    expect(counts.byKind.get("constructed")?.total).toEqual({ eligible: 12, discriminating: 0, notSubject: 12, agrees: 0, reportedOnly: false });
  });

  test("each row is gated on the nodes it reads", () => {
    const stages = cardLike(-40).map((s) => (s.band === 2 ? { ...s, lastWindowChanges: { ...s.lastWindowChanges, tp66: 0.002 } } : s));
    const rows = compareClosedLoop("block-model", stages, -40, card.driven, drives, circuits, laws);
    const excludedIn2 = rows.filter((r) => r.band === 2 && r.excluded !== null).map((r): string => r.quantity);
    expect(excludedIn2).toEqual(["tp66 rise", "tp66/tp67", "tp65/tp66"]);
    const c = cardAt(2, -40);
    const splitter: CardStageCell = { ...c, splitterChanges: { ...c.splitterChanges, emitter: { at: 0.0012, zeroSignal: 0 } } };
    const cells = card.driven.map((x) => (x.band === 2 && x.inputDbv === -40 ? splitter : x));
    const byDrive = compareClosedLoop("block-model", cardLike(-40), -40, cells, drives, circuits, laws)
      .filter((r) => r.band === 2 && r.excluded !== null)
      .map((r): string => r.quantity);
    expect(byDrive).toEqual(["running gain (emitter)", "running gain (collector)", "rectifier efficiency"]);
    const lineDrift = cardLike(-40).map((s) => (s.band === 2 ? { ...s, lastWindowChanges: { ...s.lastWindowChanges, line: 0.002 } } : s));
    const byLine = compareClosedLoop("block-model", lineDrift, -40, card.driven, drives, circuits, laws)
      .filter((r) => r.band === 2 && r.excluded !== null)
      .map((r): string => r.quantity);
    expect(byLine).toEqual(["thevenin mix", "running gain (emitter)", "running gain (collector)", "line rise", "rectifier efficiency", "line/tp65"]);
  });

  test("an unstable card node excludes the rows that read it", () => {
    const c = cardAt(2, -40);
    const drifting: CardStageCell = { ...c, changes: { ...c.changes, preIntegrator: { at: -0.0011, zeroSignal: 0 } } };
    const cells = card.driven.map((x) => (x.band === 2 && x.inputDbv === -40 ? drifting : x));
    const rows = compareClosedLoop("block-model", cardLike(-40), -40, cells, drives, circuits, laws).filter((x) => x.band === 2);
    expect(rows.filter((r) => r.excluded === "card node not stable").map((r): string => r.quantity)).toEqual(["tp66 rise", "tp66/tp67", "tp65/tp66"]);
    expect(rows.filter((r) => r.excluded === null).length).toBe(8);
    const invalid = circuits.driven.map((x) => (x.band === 2 && x.inputDbv === -40 ? { ...x, riseValid: false } : x));
    const byRiseValid = compareClosedLoop("block-model", cardLike(-40), -40, card.driven, drives, { ...circuits, driven: invalid }, laws)
      .filter((r) => r.band === 2 && r.excluded !== null)
      .map((r): string => r.quantity);
    expect(byRiseValid).toEqual(["line rise", "line/tp65"]);
  });
});

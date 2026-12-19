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
import { detectorElementsOf } from "@/compressor-sim";
import { DETECTOR_VARIANTS, GAIN_CORRECTION, type BandStages } from "@/detector-variants";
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

/** cardLike(-40) with band 2's nodes from `from` on scaled by k (so only the ratio into `from` moves). */
function scaledFrom(from: "tp66" | "tp65" | "line", k: number): BandStages[] {
  const scaled: Record<typeof from, readonly ("tp66" | "tp65" | "line")[]> = { tp66: ["tp66", "tp65", "line"], tp65: ["tp65", "line"], line: ["line"] };
  return cardLike(-40).map((s) => {
    if (s.band !== 2) return s;
    const rises = { ...s.rises };
    for (const n of scaled[from]) rises[n] = s.rises[n] * k;
    return { ...s, rises };
  });
}

describe("(C) under the detector elements (elements plan decision 9)", () => {
  const RATIOS = [["tp66/tp67", "tp66"], ["tp65/tp66", "tp65"], ["line/tp65", "line"]] as const;

  test("under the existing variants the (C) ratios still read \"no reading: ... by construction\"", () => {
    const existing = DETECTOR_VARIANTS.filter((v) => detectorElementsOf(v.options) === "none");
    expect(existing.map((v) => v.id)).toEqual([
      "block-model", "gain-corrected", "exponential-rectifier", "gain-corrected-exponential-rectifier", "exponential-all", "gain-corrected-exponential-all",
    ]);
    const omission = { "tp66/tp67": "Qn09 base current", "tp65/tp66": "follower Vbe", "line/tp65": "control-line leak" } as const;
    for (const v of existing) {
      for (const [q, from] of RATIOS) {
        const r = rowOf(compareClosedLoop(v.id, scaledFrom(from, 1.03), -40, card.driven, drives, circuits, laws), 2, q);
        expect(r.kind).toBe("constructed");
        expect(r.agrees).toBeNull();
        expect(String(r.reading)).toBe(`no reading: the model's ratio is 1 by construction; this is R3's omission '${omission[q]}', sized there (same in every variant)`);
      }
    }
  });

  test("under a new variant a ratio that agrees reads \"weakens <ratio>, ...\", above \"supports ...\", below \"... departs below the card\"", () => {
    const c = cardAt(2, -40);
    const t = cardTransfers(c);
    // The card's rise into each ratio's stage, and its later ratios (decision 4).
    const into = {
      "tp66/tp67": { card: t.tp66OverTp67, rise: c.rises.rectifier, downstream: t.tp65OverTp66 * t.lineOverTp65 },
      "tp65/tp66": { card: t.tp65OverTp66, rise: c.rises.preIntegrator, downstream: t.lineOverTp65 },
      "line/tp65": { card: t.lineOverTp65, rise: c.rises.follower, downstream: 1 },
    } as const;
    for (const variant of ["block-model-with-elements", "gain-corrected-exponential-all-with-elements"]) {
      for (const [q, from] of RATIOS) {
        for (const [k, expected] of [
          [1.001, `weakens ${q}, under this variant, as a source of the excess`],
          [1.03, `supports ${q}, under this variant, as a source of the excess`],
          [0.97, `${q}, under this variant, departs below the card`],
        ] as const) {
          const r = rowOf(compareClosedLoop(variant, scaledFrom(from, k), -40, card.driven, drives, circuits, laws), 2, q);
          if (r.kind !== "transfer") throw new Error(`${q} under ${variant} is a transfer row`);
          const i = into[q];
          // Hand-derived: the model's ratio is k times the card's; the difference times the card's rise into the stage, carried by its later ratios.
          expect(r.model).toBeCloseTo(k * i.card, 12);
          expect(r.card).toBe(i.card);
          expect(r.cardRiseVolts).toBe(i.rise);
          expect(r.lineEquivalentVolts).toBeCloseTo((k - 1) * i.card * i.rise * i.downstream, 12);
          expect(r.gainEffectDb).toBe(riseGainEffectDb(lawFor(laws, 2), circuitCellFor(circuits, 2, -40), r.lineEquivalentVolts));
          expect(r.discriminating).toBe(true);
          if (k === 1.03) expect(r.gainEffectDb).toBeGreaterThan(0.25);
          if (k === 0.97) expect(r.gainEffectDb).toBeLessThan(-0.25);
          expect(r.agrees).toBe(k === 1.001);
          expect(String(r.reading)).toBe(expected);
        }
      }
    }
  });

  test("near the boundary on a (C) ratio row: about 0.40 dB is not marked, about 0.14 dB is", () => {
    // line/tp65 scaled so its line-equivalent is (k − 1) × the card's line rise: 7 mV and 2.4 mV.
    const lineRise = cardAt(2, -40).rises.control;
    const far = rowOf(compareClosedLoop("block-model-with-elements", scaledFrom("line", 1 + 0.007 / lineRise), -40, card.driven, drives, circuits, laws), 2, "line/tp65");
    if (far.kind !== "transfer") throw new Error("line/tp65 is a transfer row");
    expect(far.gainEffectDb).toBeGreaterThan(0.375);
    expect(far.gainEffectDb).toBeLessThan(0.45);
    expect(far.nearBoundary).toBe(false);
    const near = rowOf(compareClosedLoop("block-model-with-elements", scaledFrom("line", 1 + 0.0024 / lineRise), -40, card.driven, drives, circuits, laws), 2, "line/tp65");
    if (near.kind !== "transfer") throw new Error("line/tp65 is a transfer row");
    expect(near.gainEffectDb).toBeGreaterThan(0.125);
    expect(near.gainEffectDb).toBeLessThan(0.15);
    expect(near.nearBoundary).toBe(true);
  });

  test("a ratio's discriminating rule takes the card's rise into its stage (operator, 2026-12-15)", () => {
    // Band 2's card follower rise set to 9 mV: line/tp65 (rise into it: the follower) cannot discriminate;
    // the efficiency and tp66/tp67 (rise into them: the rectifier, unchanged) still can.
    const c = cardAt(2, -40);
    const low: CardStageCell = { ...c, rises: { ...c.rises, follower: 0.009 } };
    const cells = card.driven.map((x) => (x.band === 2 && x.inputDbv === -40 ? low : x));
    const stages = cardLike(-40).map((s) => (s.band === 2 ? { ...s, rises: { ...s.rises, tp67: s.rises.tp67 * 1.03, line: s.rises.line * 1.5 } } : s));
    const rows = compareClosedLoop("block-model-with-elements", stages, -40, cells, drives, circuits, laws);
    const line = rowOf(rows, 2, "line/tp65");
    if (line.kind !== "transfer") throw new Error("line/tp65 is a transfer row");
    expect(line.cardRiseVolts).toBe(0.009);
    expect(line.gainEffectDb).not.toBe(0);
    expect(line.discriminating).toBe(false);
    expect(line.reading).toBe(NOT_DISCRIMINATING);
    expect(rowOf(rows, 2, "rectifier efficiency").discriminating).toBe(true);
  });

  test("eligible counts include the new rows per band and in total; a drifting band is excluded", () => {
    const drift = { tp67: 0.0015, tp66: -0.0015, tp65: 0.0015, line: 0.0015 };
    const stages = scaledFrom("line", 1.001).map((s) => (s.band === 3 ? { ...s, lastWindowChanges: drift } : s));
    const counts = eligibleCounts(compareClosedLoop("exponential-rectifier-with-elements", stages, -40, card.driven, drives, circuits, laws));
    expect(counts.byKind.has("constructed")).toBe(false);
    const transfer = counts.byKind.get("transfer");
    if (transfer === undefined) throw new Error("no transfer counts");
    // Bands 1, 2 and 4: four rows each (the efficiency and three ratios); band 3 all excluded.
    // Band 2: only line/tp65 differs from the card (by 0.1 %), so it alone discriminates, and it agrees.
    // Every other row equals the card exactly, so it has no difference to read.
    expect(transfer.total).toEqual({ eligible: 12, discriminating: 1, notSubject: 0, agrees: 1, reportedOnly: false });
    expect(transfer.perBand.get(2)).toEqual({ eligible: 4, discriminating: 1, notSubject: 0, agrees: 1, reportedOnly: false });
    expect(transfer.perBand.get(3)).toEqual({ eligible: 0, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: false });
    for (const b of [1, 4] as const) expect(transfer.perBand.get(b)).toEqual({ eligible: 4, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: false });
    expect(counts.excluded.length).toBe(11);
  });
});

import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import { cardValue } from "@/card-values";
import { circuitCells, riseGainEffectDb, type DrivenLevel } from "@/control-voltage-comparison";
import { BANDS, type Band } from "@/detector";
import { CARD_ELEMENTS, RECTIFIER_CONFIGS, type RectifierConfig } from "@/detector-elements-circuit";
import { RECTIFIER_LAWS, type RectifierLaw } from "@/detector-replay";
import { REPLAY_FORMS, type ReplayForm } from "@/detector-replay-elements";
import { detectorRestFor } from "@/detector-rest";
import { anodeBiasEstimateVolts, anodeBiasZeroSignalVolts, cardStageCells, cardTransfers, circuitCellFor, type CardStageCell, type Stage } from "@/detector-stages-card";
import {
  cardDriveCell, compareClosedLoop, compareReplayRectifier, eligibleCounts, NOT_DISCRIMINATING, R2_READINGS, R3E_READINGS, type CardDriveCell,
} from "@/detector-stages-comparison";
import {
  ALREADY_COUNTED,
  anodeBiasTested,
  compareElementsR3,
  compareReplayConfig,
  countedConfigRows,
  countedOnce,
  loadingEffect,
  restDiagnostic,
  restModelColumns,
  restOnlyRows,
  restOnlySteps,
  SAME_CIRCUIT,
  type ConfigRow,
  type ElementsR3Row,
} from "@/detector-stages-elements";
import { loadDetectorStagesTraces, traceFor } from "@/detector-stages-traces";
import type { BandStages } from "@/detector-variants";
import { CONTROL_VOLTAGE_DIR, DETECTOR_STAGES_DIR, loadFixture } from "@/fixtures";
import { lawFor, loadGainLaws } from "@/gain-law-file";

const laws = loadGainLaws();
const card = cardStageCells(loadFixture(join(DETECTOR_STAGES_DIR, "detector-stages.json")));
const circuits = circuitCells(loadFixture(join(CONTROL_VOLTAGE_DIR, "control-voltage.json")));

function cardAt(band: Band, level: DrivenLevel): CardStageCell {
  const c = card.driven.find((x) => x.band === band && x.inputDbv === level);
  if (c === undefined) throw new Error(`no card cell for band ${band} at ${level}`);
  return c;
}

function zeroMeansOf(band: Band): Record<Stage, number> {
  const z = card.zeroMeans.get(band);
  if (z === undefined) throw new Error(`no zero-signal means for band ${band}`);
  return z;
}

/** A configuration replay whose rises are the card's plus the offsets, stable unless a change is given. */
function replayOf(c: CardStageCell, tp67Offset: number, tp66Offset: number, change = 0, tp66Change = 0) {
  return {
    tp67: { meanVolts: c.rises.rectifier + tp67Offset, lastWindowChangeVolts: change },
    tp66: { meanVolts: c.rises.preIntegrator + tp66Offset, lastWindowChangeVolts: tp66Change },
  };
}

function configRows(
  law: RectifierLaw, config: RectifierConfig, form: ReplayForm, tp67Offset: number, tp66Offset: number,
  band: Band = 2, level: DrivenLevel = -40, c: CardStageCell = cardAt(band, level), seam = false, change = 0, tp66Change = 0,
): ConfigRow[] {
  return compareReplayConfig(band, level, law, config, form, replayOf(c, tp67Offset, tp66Offset, change, tp66Change), c, circuitCellFor(circuits, band, level), lawFor(laws, band), seam);
}

function nodeOf<R extends { node: string }>(rows: readonly R[], node: string): R {
  const r = rows.find((x) => x.node === node);
  if (r === undefined) throw new Error(`no ${node} row`);
  return r;
}

describe("R2 under the configurations (decision 8)", () => {
  test("a configuration row reads by decision 4's R2 rule under its heading", () => {
    const supports = nodeOf(configRows("pwl", "two-diodes-bias-path", "loaded", 0.02, 0), "tp67");
    expect(supports.heading).toBe("the rectifier stage as modelled: pwl, two-diodes-bias-path, loaded");
    expect(supports.config).toBe("two-diodes-bias-path");
    expect(supports.form).toBe("loaded");
    expect(supports.gainEffectDb).toBeGreaterThan(0.25);
    expect(supports.reading).toBe("supports the rectifier stage as modelled, under this law, as a source of the excess");
    const below = nodeOf(configRows("exponential-rectifier", "two-diodes", "isolated", -0.02, 0), "tp67");
    expect(below.heading).toBe("the rectifier stage as modelled: exponential-rectifier, two-diodes, isolated");
    expect(below.reading).toBe("the rectifier stage as modelled, under this law, departs below the card");
    const weakens = nodeOf(configRows("exponential-rectifier-and-pre", "single-source", "loaded", 0.001, 0.001), "tp66");
    expect(weakens.heading).toBe("the rectifier stage as modelled: exponential-rectifier-and-pre, single-source, loaded");
    expect(weakens.agrees).toBe(true);
    expect(weakens.reading).toBe(R2_READINGS.weakens);
    // Band 1's card rises are under 10 mV: raw figures, marked not discriminating.
    const flat = nodeOf(configRows("pwl", "two-diodes", "loaded", 0.001, 0, 1), "tp67");
    expect(flat.discriminating).toBe(false);
    expect(flat.agrees).toBeNull();
    expect(flat.reading).toBe(NOT_DISCRIMINATING);
  });

  test("the rule is the parent's R2 rule unchanged: the same figures as compareReplayRectifier on the same rises", () => {
    const c = cardAt(2, -30);
    const circuit = circuitCellFor(circuits, 2, -30);
    const anodeBias = { drivenVolts: anodeBiasEstimateVolts(c, 2), zeroSignalVolts: anodeBiasZeroSignalVolts(zeroMeansOf(2), 2) };
    for (const [o67, o66] of [[0.03, -0.004], [0.0005, 0.0002], [-0.05, 0.01]] as const) {
      const parent = compareReplayRectifier(2, -30, "pwl", replayOf(c, o67, o66), c, circuit, lawFor(laws, 2), anodeBias, false);
      const rows = configRows("pwl", "single-source", "isolated", o67, o66, 2, -30);
      for (const node of ["tp67", "tp66"]) {
        const p = nodeOf(parent, node);
        const r = nodeOf(rows, node);
        for (const k of ["modelRiseVolts", "cardRiseVolts", "differenceVolts", "differencePercent", "lineEquivalentVolts", "gainEffectDb", "rule", "ruleRatio", "ruleAgrees", "excluded", "discriminating", "agrees", "nearBoundary", "reading"] as const) {
          expect(r[k]).toEqual(p[k]);
        }
        expect(r.omissionNote).toEqual(p.omissionNote);
      }
    }
  });

  test("every isolated tp66 row carries the parent's base-current note; tp67 and the loaded rows carry none", () => {
    const c = cardAt(2, -40);
    const t = cardTransfers(c);
    const iso = nodeOf(configRows("pwl", "single-source", "isolated", 0, 0), "tp66");
    const lineEq = (1 - t.tp66OverTp67) * c.rises.rectifier * t.tp65OverTp66 * t.lineOverTp65;
    expect(iso.omissionNote?.omission).toBe("Qn09 base current");
    expect(iso.omissionNote?.lineEquivalentVolts).toBeCloseTo(lineEq, 12);
    expect(nodeOf(configRows("pwl", "single-source", "isolated", 0, 0), "tp67").omissionNote).toBeNull();
    for (const config of RECTIFIER_CONFIGS) expect(nodeOf(configRows("pwl", config, "loaded", 0, 0), "tp66").omissionNote).toBeNull();
    // Operator, 2026-12-15: Qn09 is absent in every isolated configuration, so each carries the note.
    for (const config of RECTIFIER_CONFIGS) {
      for (const law of RECTIFIER_LAWS) {
        const rows = configRows(law, config, "isolated", 0, 0);
        expect(nodeOf(rows, "tp66").omissionNote).toEqual(iso.omissionNote);
        expect(nodeOf(rows, "tp67").omissionNote).toBeNull();
      }
    }
  });

  test("eligibility as decision 3: an unstable card node, a drifting replay and a drive seam each exclude", () => {
    const c = cardAt(2, -40);
    const splitter: CardStageCell = { ...c, splitterChanges: { ...c.splitterChanges, collector: { at: 0.001, zeroSignal: 0 } } };
    for (const r of configRows("pwl", "two-diodes", "loaded", 0.02, 0, 2, -40, splitter)) {
      expect(r.excluded).toBe("card node not stable");
      expect(r.reading).toBeNull();
    }
    for (const r of configRows("pwl", "two-diodes", "loaded", 0.02, 0, 2, -40, c, false, 0.001)) expect(r.excluded).toBe("model not stable");
    for (const r of configRows("pwl", "two-diodes", "loaded", 0.02, 0, 2, -40, c, true)) {
      expect(r.excluded).toBe("trace seam");
      expect(r.agrees).toBeNull();
    }
  });

  test("the tested anode-bias increment is configuration 3 less configuration 2, carried at the card's downstream transfer, and carries no reading", () => {
    const c = cardAt(2, -40);
    const circuit = circuitCellFor(circuits, 2, -40);
    const t = cardTransfers(c);
    const c3 = nodeOf(configRows("pwl", "two-diodes-bias-path", "loaded", -0.004, 0), "tp67");
    const c2 = nodeOf(configRows("pwl", "two-diodes", "loaded", 0.001, 0), "tp67");
    const zm = zeroMeansOf(2);
    const estimate = anodeBiasEstimateVolts(c, 2) - anodeBiasZeroSignalVolts(zm, 2);
    const a = anodeBiasTested(c3, c2, c, zm, circuit, lawFor(laws, 2));
    // Hand-derived: (−4 mV) − (+1 mV) = −5 mV at tp67, carried by the card's tp66/tp67, tp65/tp66 and line/tp65.
    expect(a.incrementVolts).toBeCloseTo(-0.005, 12);
    expect(a.lineEquivalentVolts).toBeCloseTo(-0.005 * t.tp66OverTp67 * t.tp65OverTp66 * t.lineOverTp65, 12);
    expect(a.gainEffectDb).toBe(riseGainEffectDb(lawFor(laws, 2), circuit, a.lineEquivalentVolts));
    expect(a.estimateIncrementVolts).toBe(estimate);
    expect(estimate).toBeGreaterThan(0);
    // Operator, 2026-12-15: the estimate is printed negated, as the tp67 rise change it predicts, carried the same way.
    expect(a.estimateAsRiseChangeVolts).toBe(-estimate);
    expect(a.estimateLineEquivalentVolts).toBeCloseTo(-estimate * t.tp66OverTp67 * t.tp65OverTp66 * t.lineOverTp65, 15);
    expect(a.estimateGainEffectDb).toBe(riseGainEffectDb(lawFor(laws, 2), circuit, a.estimateLineEquivalentVolts));
    expect(Object.keys(a).sort()).toEqual([
      "band", "estimateAsRiseChangeVolts", "estimateGainEffectDb", "estimateIncrementVolts", "estimateLineEquivalentVolts",
      "form", "gainEffectDb", "incrementVolts", "inputDbv", "law", "lineEquivalentVolts",
    ]);
    const c2iso = nodeOf(configRows("pwl", "two-diodes", "isolated", 0.001, 0), "tp67");
    expect(() => anodeBiasTested(c2, c3, c, zm, circuit, lawFor(laws, 2))).toThrow(/two-diodes-bias-path less two-diodes/);
    expect(() => anodeBiasTested(c3, c2iso, c, zm, circuit, lawFor(laws, 2))).toThrow(/form/);
    // The estimate comes from the same card cell as the rows: another level's cell is refused.
    expect(() => anodeBiasTested(c3, c2, cardAt(2, -30), zm, circuitCellFor(circuits, 2, -30), lawFor(laws, 2))).toThrow(/-40/);
    const c3tp66 = nodeOf(configRows("pwl", "two-diodes-bias-path", "loaded", 0, 0), "tp66");
    expect(() => anodeBiasTested(c3tp66, c2, c, zm, circuit, lawFor(laws, 2))).toThrow(/tp67/);
  });

  test("a tested increment equal to minus the estimate gives the estimate's own line-equivalent and gain effect", () => {
    const c = cardAt(2, -40);
    const circuit = circuitCellFor(circuits, 2, -40);
    const zm = zeroMeansOf(2);
    const estimate = anodeBiasEstimateVolts(c, 2) - anodeBiasZeroSignalVolts(zm, 2);
    const c3 = { ...nodeOf(configRows("pwl", "two-diodes-bias-path", "loaded", 0, 0), "tp67"), modelRiseVolts: -estimate };
    const c2 = { ...nodeOf(configRows("pwl", "two-diodes", "loaded", 0, 0), "tp67"), modelRiseVolts: 0 };
    const a = anodeBiasTested(c3, c2, c, zm, circuit, lawFor(laws, 2));
    expect(a.incrementVolts).toBe(a.estimateAsRiseChangeVolts);
    expect(a.lineEquivalentVolts).toBe(a.estimateLineEquivalentVolts);
    expect(a.gainEffectDb).toBe(a.estimateGainEffectDb);
  });

  test("near the boundary: a configuration row at about 0.14 dB is marked, one at about 0.40 dB is not; a drifting tp66 excludes", () => {
    // Band 2 at -40 dBV the law gives about 0.058 dB per mV on the line: 2.4 mV and 7 mV line-equivalents.
    const c = cardAt(2, -40);
    const t = cardTransfers(c);
    const down = t.tp66OverTp67 * t.tp65OverTp66 * t.lineOverTp65;
    const near = nodeOf(configRows("pwl", "two-diodes-bias-path", "loaded", 0.0024 / down, 0), "tp67");
    expect(near.gainEffectDb).toBeGreaterThan(0.125);
    expect(near.gainEffectDb).toBeLessThan(0.15);
    expect(near.nearBoundary).toBe(true);
    const far = nodeOf(configRows("exponential-rectifier", "two-diodes", "loaded", 0.007 / down, 0), "tp67");
    expect(far.gainEffectDb).toBeGreaterThan(0.375);
    expect(far.gainEffectDb).toBeLessThan(0.45);
    expect(far.nearBoundary).toBe(false);
    for (const r of configRows("pwl", "two-diodes", "loaded", 0.02, 0, 2, -40, c, false, 0, 0.001)) {
      expect(r.excluded).toBe("model not stable");
      expect(r.reading).toBeNull();
    }
    for (const r of configRows("pwl", "two-diodes", "loaded", 0.02, 0, 2, -40, c, false, 0, 0.000999)) expect(r.excluded).toBeNull();
  });

  test("the loading effect is loaded less isolated and carries no reading", () => {
    const c = cardAt(2, -40);
    const circuit = circuitCellFor(circuits, 2, -40);
    const t = cardTransfers(c);
    const loaded = nodeOf(configRows("exponential-rectifier", "two-diodes-bias-path", "loaded", 0, 0.005), "tp66");
    const isolated = nodeOf(configRows("exponential-rectifier", "two-diodes-bias-path", "isolated", 0, 0.002), "tp66");
    const e = loadingEffect(loaded, isolated, c, circuit, lawFor(laws, 2));
    // Hand-derived: 5 mV − 2 mV at tp66, carried by the card's tp65/tp66 and line/tp65.
    expect(e.differenceVolts).toBeCloseTo(0.003, 12);
    expect(e.lineEquivalentVolts).toBeCloseTo(0.003 * t.tp65OverTp66 * t.lineOverTp65, 12);
    expect(e.gainEffectDb).toBe(riseGainEffectDb(lawFor(laws, 2), circuit, e.lineEquivalentVolts));
    expect(e.node).toBe("tp66");
    expect(e.config).toBe("two-diodes-bias-path");
    expect(Object.keys(e).sort()).toEqual(["band", "config", "differenceVolts", "gainEffectDb", "inputDbv", "law", "lineEquivalentVolts", "node"]);
    expect(() => loadingEffect(isolated, loaded, c, circuit, lawFor(laws, 2))).toThrow(/loaded less isolated/);
    const otherConfig = nodeOf(configRows("exponential-rectifier", "two-diodes", "isolated", 0, 0.002), "tp66");
    expect(() => loadingEffect(loaded, otherConfig, c, circuit, lawFor(laws, 2))).toThrow(/config/);
  });
});

describe("decision 17: duplicate rows are printed but counted once", () => {
  /** Every law × configuration × form at band 2 −40 dBV (tp67 +20 mV: discriminating; tp66 equal to the card: not) and band 3 −40 dBV (equal: not). */
  const all = RECTIFIER_LAWS.flatMap((law) => RECTIFIER_CONFIGS.flatMap((config) => REPLAY_FORMS.flatMap((form) => [
    ...configRows(law, config, form, 0.02, 0),
    ...configRows(law, config, form, 0, 0, 3),
  ])));

  test("a configuration-1 isolated row and an exponential configuration-2 row carry their notes and keep their figures and readings", () => {
    expect(all.length).toBe(3 * 3 * 2 * 2 * 2);
    const c1iso = all.find((r) => r.band === 2 && r.law === "pwl" && r.config === "single-source" && r.form === "isolated" && r.node === "tp67");
    const c2exp = all.find((r) => r.band === 2 && r.law === "exponential-rectifier" && r.config === "two-diodes" && r.form === "loaded" && r.node === "tp67");
    if (c1iso === undefined || c2exp === undefined) throw new Error("rows missing");
    expect(countedOnce(c1iso)).toEqual({ counted: false, note: "already counted in the parent R2 table" });
    expect(countedOnce(c2exp)).toEqual({ counted: false, note: "same circuit as configuration 1, not counted again" });
    expect(ALREADY_COUNTED).toBe("already counted in the parent R2 table");
    expect(SAME_CIRCUIT).toBe("same circuit as configuration 1, not counted again");
    for (const r of [c1iso, c2exp]) {
      expect(r.reading).toBe(R2_READINGS.supports);
      expect(r.differenceVolts).toBeCloseTo(0.02, 12);
    }
    const pwlC2 = all.find((r) => r.law === "pwl" && r.config === "two-diodes" && r.form === "isolated");
    if (pwlC2 === undefined) throw new Error("pwl configuration 2 missing");
    expect(countedOnce(pwlC2)).toEqual({ counted: true, note: null });
  });

  test("the counts equal those of the distinct circuits, per band and in total", () => {
    const counted = countedConfigRows(all);
    // Distinct circuits: pwl 5 (every configuration and form but configuration-1 isolated); each
    // exponential law 3 (configuration-1 loaded, configuration-3 isolated and loaded). 11 circuits,
    // 2 nodes, 2 bands: 44 rows; 11 per band are discriminating (band 2's tp67), none agrees.
    expect(counted.length).toBe(44);
    const distinct = all.filter((r) =>
      r.law === "pwl"
        ? !(r.config === "single-source" && r.form === "isolated")
        : (r.config === "single-source" && r.form === "loaded") || r.config === "two-diodes-bias-path");
    expect(eligibleCounts(counted)).toEqual(eligibleCounts(distinct));
    const k = eligibleCounts(counted).byKind.get("rectifier");
    if (k === undefined) throw new Error("no rectifier counts");
    expect(k.total).toEqual({ eligible: 44, discriminating: 11, notSubject: 0, agrees: 0, reportedOnly: false });
    expect(k.perBand.get(2)).toEqual({ eligible: 22, discriminating: 11, notSubject: 0, agrees: 0, reportedOnly: false });
    expect(k.perBand.get(3)).toEqual({ eligible: 22, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: false });
  });
});

describe("R3 under the elements (decision 10)", () => {
  function r3Rows(law: "pwl" | "exponential-rectifier" | "exponential-all", tp65Offset: number, lineOffset: number, band: Band = 2, c: CardStageCell = cardAt(band, -40), seam = false, change = 0, lineChange = 0): ElementsR3Row[] {
    const replay = {
      tp65: { meanVolts: c.rises.follower + tp65Offset, lastWindowChangeVolts: change },
      line: { meanVolts: c.rises.control + lineOffset, lastWindowChangeVolts: lineChange },
      tp66: { meanVolts: c.rises.preIntegrator, lastWindowChangeVolts: 0 },
    };
    return compareElementsR3(band, -40, law, replay, c, circuitCellFor(circuits, band, -40), lawFor(laws, band), seam);
  }

  test("an R3 element row reads by the 0.25 dB stage rule; a pre-integrator trace seam excludes it; a non-discriminating row is marked so", () => {
    const c = cardAt(2, -40);
    const circuit = circuitCellFor(circuits, 2, -40);
    const t = cardTransfers(c);
    const up = r3Rows("pwl", 0.02, 0.02);
    const tp65 = nodeOf(up, "tp65");
    // Hand-derived: +20 mV at tp65, carried by the card's line/tp65; +20 mV on the line carried by nothing.
    expect(tp65.differenceVolts).toBeCloseTo(0.02, 12);
    expect(tp65.lineEquivalentVolts).toBeCloseTo(0.02 * t.lineOverTp65, 12);
    expect(tp65.gainEffectDb).toBe(riseGainEffectDb(lawFor(laws, 2), circuit, tp65.lineEquivalentVolts));
    expect(tp65.gainEffectDb).toBeGreaterThan(0.25);
    expect(tp65.reading).toBe("supports the follower and integrator as modelled with the elements, under this law, as a source of the excess");
    const line = nodeOf(up, "line");
    expect(line.lineEquivalentVolts).toBeCloseTo(0.02, 12);
    expect(line.reading).toBe(R3E_READINGS.supports);
    for (const r of r3Rows("exponential-all", -0.02, -0.02)) {
      expect(r.agrees).toBe(false);
      expect(r.reading).toBe("the follower and integrator as modelled with the elements, under this law, depart below the card");
    }
    for (const r of r3Rows("exponential-rectifier", 0.001, 0.001)) {
      expect(r.discriminating).toBe(true);
      expect(r.agrees).toBe(true);
      expect(r.reading).toBe("weakens the follower and integrator as modelled with the elements, under this law, as a source of the excess");
    }
    for (const r of r3Rows("pwl", 0.02, 0.02, 2, c, true)) {
      expect(r.excluded).toBe("trace seam");
      expect(r.reading).toBeNull();
    }
    for (const r of r3Rows("pwl", 0, 0, 2, c, false, 0.001)) expect(r.excluded).toBe("model not stable");
    for (const r of r3Rows("pwl", 0.001, 0.001, 1)) {
      expect(r.discriminating).toBe(false);
      expect(r.reading).toBe(NOT_DISCRIMINATING);
    }
  });

  test("eligibility reads the card's pre-integrator, follower and control; the descriptive ratios are the model's rises over each other", () => {
    const c = cardAt(2, -40);
    for (const stage of ["preIntegrator", "follower", "control"] as const) {
      const drifting: CardStageCell = { ...c, changes: { ...c.changes, [stage]: { at: 0.0011, zeroSignal: 0 } } };
      for (const r of r3Rows("pwl", 0.02, 0.02, 2, drifting)) expect(r.excluded).toBe("card node not stable");
    }
    const rectifier: CardStageCell = { ...c, changes: { ...c.changes, rectifier: { at: 0.0011, zeroSignal: 0 } } };
    for (const r of r3Rows("pwl", 0.02, 0.02, 2, rectifier)) expect(r.excluded).toBeNull();
    const t = cardTransfers(c);
    const r = nodeOf(r3Rows("pwl", 0.004, 0.002), "tp65");
    expect(r.modelTp65OverTp66).toBeCloseTo((c.rises.follower + 0.004) / c.rises.preIntegrator, 12);
    expect(r.modelLineOverTp65).toBeCloseTo((c.rises.control + 0.002) / (c.rises.follower + 0.004), 12);
    expect(r.cardTp65OverTp66).toBe(t.tp65OverTp66);
    expect(r.cardLineOverTp65).toBe(t.lineOverTp65);
  });

  test("near the boundary on an R3 line row (about 0.40 dB: not marked; about 0.14 dB: marked); a drifting line excludes", () => {
    const far = nodeOf(r3Rows("pwl", 0, 0.007), "line");
    expect(far.gainEffectDb).toBeGreaterThan(0.375);
    expect(far.gainEffectDb).toBeLessThan(0.45);
    expect(far.nearBoundary).toBe(false);
    const near = nodeOf(r3Rows("pwl", 0, 0.0024), "line");
    expect(near.gainEffectDb).toBeGreaterThan(0.125);
    expect(near.gainEffectDb).toBeLessThan(0.15);
    expect(near.nearBoundary).toBe(true);
    for (const r of r3Rows("pwl", 0.02, 0.02, 2, cardAt(2, -40), false, 0, -0.001)) {
      expect(r.excluded).toBe("model not stable");
      expect(r.reading).toBeNull();
    }
  });

  test("eligible counts of the R3 element rows per band and in total", () => {
    const rows = [...r3Rows("pwl", 0.001, 0.02), ...r3Rows("pwl", 0, 0, 3), ...r3Rows("pwl", 0.02, 0.02, 2, cardAt(2, -40), true)];
    const k = eligibleCounts(rows).byKind.get("elements");
    if (k === undefined) throw new Error("no elements counts");
    // Band 2: tp65 agrees (+1 mV), the line does not (+20 mV); the seam pair is excluded. Band 3: equal to the card, nothing to read.
    expect(k.total).toEqual({ eligible: 4, discriminating: 2, notSubject: 0, agrees: 1, reportedOnly: false });
    expect(k.perBand.get(2)).toEqual({ eligible: 2, discriminating: 2, notSubject: 0, agrees: 1, reportedOnly: false });
    expect(k.perBand.get(3)).toEqual({ eligible: 2, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: false });
    expect(eligibleCounts(rows).excluded.map((e) => e.reason)).toEqual(["trace seam", "trace seam"]);
  });
});

describe("the rest diagnostic (decision 11)", () => {
  test("the rest diagnostic carries no reading and enters no score", () => {
    const baseline = lawFor(laws, 2).context.baselineControlV;
    const rest = detectorRestFor(2, "pwl", CARD_ELEMENTS, baseline);
    const zm = zeroMeansOf(2);
    const bias = anodeBiasZeroSignalVolts(zm, 2);
    const d = restDiagnostic(2, "pwl", rest, zm, bias, baseline);
    for (const k of ["reading", "agrees", "excluded", "discriminating", "kind"]) expect(Object.keys(d)).not.toContain(k);
    // Hand-derived from the card values: Rn38 ∥ Rn39 and their Thevenin voltage from 9.1 V.
    const r38 = cardValue("R238");
    const r39 = cardValue("R239");
    const thevenin = (cardValue("rail_9v1") * r38) / (r38 + r39);
    const rb = (r38 * r39) / (r38 + r39);
    expect(d.base.qn09RestCurrentA).toBeCloseTo((baseline - thevenin) / rb, 15);
    expect(d.base.qn09RestCurrentA).toBeCloseTo(22.6e-6, 7);
    expect(d.base.cutOffMarginVolts).toBeCloseTo(baseline - thevenin, 12);
    expect(d.counterpart.cutOffMarginVolts).toBeCloseTo((rest.volts.tp65 ?? NaN) - thevenin, 12);
    expect(d.counterpart.qn09RestCurrentA).toBe(rest.iE0 ?? NaN);
    const restVolts: Record<string, number | null> = { ...rest.volts };
    const diagnosticVolts: Record<string, number | null> = { ...d.volts };
    expect(diagnosticVolts).toEqual(restVolts);
    expect(d.d0).toBe(rest.d0 ?? NaN);
    expect(d.currents).toEqual(rest.currents);
    expect(d.maxResidualA).toBe(rest.maxResidualA);
    expect(d.card.zeroMeans).toEqual(zm);
    expect(d.card.tp65LessLineVolts).toBe(zm.follower - zm.control);
    expect(d.card.anodeBiasZeroSignalVolts).toBe(bias);
    const isolated = detectorRestFor(2, "pwl", { ...CARD_ELEMENTS, downstream: "none" }, baseline);
    expect(() => restDiagnostic(2, "pwl", isolated, zm, bias, baseline)).toThrow(/CARD_ELEMENTS/);
    expect(() => restDiagnostic(3, "pwl", rest, zm, bias, baseline)).toThrow(/band 2/);
    expect(BANDS).toContain(2);
  });

  test("the model columns (the sensitivity report's) are the diagnostic without its card columns", () => {
    const baseline = lawFor(laws, 2).context.baselineControlV;
    const rest = detectorRestFor(2, "exponential-all", CARD_ELEMENTS, baseline);
    const zm = zeroMeansOf(2);
    const { card, ...model } = restDiagnostic(2, "exponential-all", rest, zm, anodeBiasZeroSignalVolts(zm, 2), baseline);
    expect(card.zeroMeans).toEqual(zm);
    expect(restModelColumns(2, "exponential-all", rest, baseline)).toEqual(model);
    expect(Object.keys(restModelColumns(2, "exponential-all", rest, baseline))).not.toContain("card");
    expect(() => restModelColumns(3, "exponential-all", rest, baseline)).toThrow(/band 2/);
  });
});

describe("under decision 4(b): the rest-only control's (C) rows", () => {
  const traces = loadDetectorStagesTraces(join(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));
  const drives: CardDriveCell[] = BANDS.map((b) => cardDriveCell(traceFor(traces, b, -40)));
  /** Model stages equal to the card's at −40 dBV, with tp66, tp65 and the line scaled by k in every band. */
  function stagesAt(k: number): BandStages[] {
    return BANDS.map((band) => {
      const c = cardAt(band, -40);
      const d = drives.find((x) => x.band === band);
      if (d === undefined) throw new Error(`no drive for band ${band}`);
      return {
        band, theveninMixRms: d.theveninMixRms * k, driveRms: d.differentialRms * k,
        rises: { tp67: c.rises.rectifier, tp66: c.rises.preIntegrator * k, tp65: c.rises.follower * k, line: c.rises.control * k },
        lastWindowChanges: { tp67: 0, tp66: 0, tp65: 0, line: 0 },
      };
    });
  }

  test("rest-only rows carry no reading and no count", () => {
    const rows = restOnlyRows("gain-corrected-rest-only", stagesAt(1.03), -40, card.driven, drives, circuits, laws);
    const plain = compareClosedLoop("gain-corrected", stagesAt(1.03), -40, card.driven, drives, circuits, laws);
    expect(rows.length).toBe(plain.length);
    for (const [i, r] of rows.entries()) {
      expect(r.control).toBe("gain-corrected-rest-only");
      expect(r.base).toBe("gain-corrected");
      expect(r.counted).toBe(false);
      expect(r.figures.reading).toBeNull();
      expect(r.figures.agrees).toBeNull();
      expect(r.figures.variant).toBe("gain-corrected-rest-only");
      // Every figure as compareClosedLoop gives it (the control's options give the same gain scale and no elements as its base).
      const p = plain[i];
      if (p === undefined) throw new Error(`no plain row ${i}`);
      expect({ ...r.figures, variant: "", reading: null, agrees: null }).toEqual({ ...p, variant: "", reading: null, agrees: null });
    }
    // Some of the base's rows read and agree on the same stages; the control's never do.
    expect(plain.some((r) => r.reading !== null)).toBe(true);
    expect(() => restOnlyRows("gain-corrected", stagesAt(1), -40, card.driven, drives, circuits, laws)).toThrow(/not a rest-only control/);
  });

  test("the two step differences sum to the base-to-counterpart difference within 1e-15", () => {
    const base = compareClosedLoop("block-model", stagesAt(1), -40, card.driven, drives, circuits, laws);
    const restOnly = restOnlyRows("block-model-rest-only", stagesAt(1.01), -40, card.driven, drives, circuits, laws);
    const counterpart = compareClosedLoop("block-model-with-elements", stagesAt(1.02), -40, card.driven, drives, circuits, laws);
    const steps = restOnlySteps(base, restOnly, counterpart);
    expect(steps.length).toBe(base.length);
    for (const s of steps) {
      expect(Math.abs(s.baseToRestOnly + s.restOnlyToCounterpart - s.baseToCounterpart)).toBeLessThanOrEqual(1e-15);
      expect(s.baseToRestOnly).toBe(s.restOnly - s.base);
      expect(s.restOnlyToCounterpart).toBe(s.counterpart - s.restOnly);
    }
    // Hand-derived: band 2's tp66 rise steps by 1 % of the card's rise each time.
    const tp66 = steps.find((s) => s.band === 2 && s.quantity === "tp66 rise");
    if (tp66 === undefined) throw new Error("no tp66 step");
    const c = cardAt(2, -40);
    expect(tp66.baseToRestOnly).toBeCloseTo(0.01 * c.rises.preIntegrator, 15);
    expect(tp66.restOnlyToCounterpart).toBeCloseTo(0.01 * c.rises.preIntegrator, 15);
    // The mix in dBV: 20·log10(1.01) and 20·log10(1.02/1.01).
    const mix = steps.find((s) => s.band === 2 && s.quantity === "thevenin mix");
    if (mix === undefined) throw new Error("no mix step");
    expect(mix.baseToRestOnly).toBeCloseTo(20 * Math.log10(1.01), 12);
    expect(mix.restOnlyToCounterpart).toBeCloseTo(20 * Math.log10(1.02 / 1.01), 12);
    expect(() => restOnlySteps(base, restOnlyRows("gain-corrected-rest-only", stagesAt(1.01), -40, card.driven, drives, circuits, laws), counterpart)).toThrow(/beside base/);
  });
});

import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import { circuitCells, riseGainEffectDb, type CircuitCell } from "@/control-voltage-comparison";
import type { Band } from "@/detector";
import type { replayIntegrator, replayRectifier } from "@/detector-replay";
import { anodeBiasEstimateVolts, anodeBiasZeroSignalVolts, cardStageCells, cardTransfers, circuitCellFor, replayDrive, seamCheck, seamCheckOf, type CardStageCell, type Stage } from "@/detector-stages-card";
import {
  compareReplayGain,
  compareReplayRectifier,
  CONTROL_LINE_LEAK_PREDICTED,
  discriminating,
  eligibleCounts,
  gainAgrees,
  integratorRow,
  lineEquivalentVolts,
  NOT_DISCRIMINATING,
  omissions,
  R1_READINGS,
  R2_READINGS,
  ratioLineEquivalentVolts,
  rectifierDriveSeam,
  stageAgrees,
  type ReplayStageRow,
} from "@/detector-stages-comparison";
import { loadDetectorStagesTraces, traceFor, type StageTrace } from "@/detector-stages-traces";
import { GAIN_CORRECTION } from "@/detector-variants";
import { CONTROL_VOLTAGE_DIR, DETECTOR_STAGES_DIR, loadFixture } from "@/fixtures";
import { harmonicAmplitude } from "@/harmonic";
import { modelGainDb } from "@/detector-replay";
import { lawFor, loadGainLaws } from "@/gain-law-file";

const laws = loadGainLaws();
const card = cardStageCells(loadFixture(join(DETECTOR_STAGES_DIR, "detector-stages.json")));
const circuits = circuitCells(loadFixture(join(CONTROL_VOLTAGE_DIR, "control-voltage.json")));
const traces = loadDetectorStagesTraces(join(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));

function cardAt(band: Band, level: -45 | -40 | -30): CardStageCell {
  const c = card.driven.find((x) => x.band === band && x.inputDbv === level);
  if (c === undefined) throw new Error(`no card cell for band ${band} at ${level}`);
  return c;
}

type RectifierReplay = ReturnType<typeof replayRectifier>;

function zeroMeansOf(band: Band): Record<Stage, number> {
  const z = card.zeroMeans.get(band);
  if (z === undefined) throw new Error(`no zero-signal means for band ${band}`);
  return z;
}

const anodeBiasOf = (c: CardStageCell): { drivenVolts: number; zeroSignalVolts: number } => ({
  drivenVolts: anodeBiasEstimateVolts(c, c.band),
  zeroSignalVolts: anodeBiasZeroSignalVolts(zeroMeansOf(c.band), c.band),
});

/** A replay whose rises are the card's plus the given offsets, stable unless a change is given. */
function replayOf(c: CardStageCell, tp67Offset: number, tp66Offset: number, change = 0): RectifierReplay {
  return {
    tp67: { meanVolts: c.rises.rectifier + tp67Offset, lastWindowChangeVolts: change },
    tp66: { meanVolts: c.rises.preIntegrator + tp66Offset, lastWindowChangeVolts: 0 },
  };
}

function rectifierRows(band: Band, level: -45 | -40 | -30, replay: RectifierReplay, c: CardStageCell = cardAt(band, level), seam = false): ReplayStageRow[] {
  const circuit = circuitCellFor(circuits, band, level);
  return compareReplayRectifier(band, level, "pwl", replay, c, circuit, lawFor(laws, band), anodeBiasOf(c), seam);
}

function rowFor(rows: readonly ReplayStageRow[], node: "tp67" | "tp66"): ReplayStageRow {
  const r = rows.find((x) => x.node === node);
  if (r === undefined) throw new Error(`no ${node} row`);
  return r;
}

describe("thresholds (decision 4)", () => {
  test("gainAgrees and stageAgrees at 0.25 dB and not above", () => {
    for (const f of [gainAgrees, stageAgrees]) {
      expect(f(0.25)).toBe(true);
      expect(f(-0.25)).toBe(true);
      expect(f(0.2500001)).toBe(false);
      expect(f(-0.2500001)).toBe(false);
      expect(f(0)).toBe(true);
    }
  });
});

describe("carrying a stage difference to the line (Review Focus 7)", () => {
  test("lineEquivalentVolts carries by the card's later transfer ratios", () => {
    expect(lineEquivalentVolts(0.01, [0.99, 0.98, 0.97])).toBeCloseTo(0.01 * 0.99 * 0.98 * 0.97, 15);
    expect(lineEquivalentVolts(-0.002, [])).toBe(-0.002);
    const t = cardTransfers(cardAt(2, -40));
    expect(lineEquivalentVolts(0.01, [t.tp66OverTp67, t.tp65OverTp66, t.lineOverTp65])).toBeCloseTo(
      (0.01 * cardAt(2, -40).rises.control) / cardAt(2, -40).rises.rectifier,
      15,
    );
  });

  test("a model ratio of 1 against a card ratio of 0.977 is carried at the card's rise into that stage", () => {
    expect(ratioLineEquivalentVolts(1, 0.977, 0.45, [0.983])).toBeCloseTo((1 - 0.977) * 0.45 * 0.983, 15);
    expect(ratioLineEquivalentVolts(0.977, 0.977, 0.45, [0.983])).toBe(0);
  });
});

describe("discriminating cells (decision 3)", () => {
  test("a cell where the gain law is flat gives \"not discriminating at this level\"", () => {
    const circuit = circuitCellFor(circuits, 3, -30);
    expect(riseGainEffectDb(lawFor(laws, 3), circuit, 0.001)).toBe(0);
    expect(cardAt(3, -30).rises.rectifier).toBeGreaterThan(0.01);
    expect(riseGainEffectDb(lawFor(laws, 3), circuit, 0.05)).toBe(0);
    expect(discriminating(lawFor(laws, 3), circuit, 0.05, cardAt(3, -30).rises.rectifier)).toBe(false);
    const rows = rectifierRows(3, -30, replayOf(cardAt(3, -30), 0.05, 0.05));
    for (const r of rows) {
      expect(r.excluded).toBeNull();
      expect(r.discriminating).toBe(false);
      expect(r.agrees).toBeNull();
      expect(r.nearBoundary).toBeNull();
      expect(r.reading).toBe(NOT_DISCRIMINATING);
      expect(NOT_DISCRIMINATING).toBe("not discriminating at this level");
    }
  });

  test("a cell with a card rise under 10 mV gives the same", () => {
    const circuit = circuitCellFor(circuits, 2, -40);
    expect(discriminating(lawFor(laws, 2), circuit, 0.004, 0.01)).toBe(true);
    expect(discriminating(lawFor(laws, 2), circuit, 0.004, 0.0099)).toBe(false);
    const small: CardStageCell = { ...cardAt(2, -40), rises: { ...cardAt(2, -40).rises, rectifier: 0.005 } };
    const r = rowFor(rectifierRows(2, -40, replayOf(small, 0.05, 0), small), "tp67");
    expect(r.discriminating).toBe(false);
    expect(r.reading).toBe(NOT_DISCRIMINATING);
    expect(r.agrees).toBeNull();
  });
});

describe("discrimination over the row's own difference (operator, 2026-12-14)", () => {
  test("band 2 at -45 dBV: +14.2 mV on the line is discriminating, +5 mV and a negative difference are not", () => {
    const circuit = circuitCellFor(circuits, 2, -45);
    const law = lawFor(laws, 2);
    const rise = cardAt(2, -45).rises.rectifier;
    expect(riseGainEffectDb(law, circuit, 0.001)).toBe(0);
    expect(riseGainEffectDb(law, circuit, 0.0142)).toBeCloseTo(0.47, 2);
    expect(discriminating(law, circuit, 0.0142, rise)).toBe(true);
    expect(discriminating(law, circuit, 0.005, rise)).toBe(false);
    expect(discriminating(law, circuit, -0.0142, rise)).toBe(false);
    const t = cardTransfers(cardAt(2, -45));
    const offset = 0.0142 / (t.tp66OverTp67 * t.tp65OverTp66 * t.lineOverTp65);
    const above = rowFor(rectifierRows(2, -45, replayOf(cardAt(2, -45), offset, 0)), "tp67");
    expect(above.lineEquivalentVolts).toBeCloseTo(0.0142, 12);
    expect(above.discriminating).toBe(true);
    expect(above.reading).toBe(R2_READINGS.supports);
    const small = rowFor(rectifierRows(2, -45, replayOf(cardAt(2, -45), 0.005, 0)), "tp67");
    expect(small.discriminating).toBe(false);
    expect(small.reading).toBe(NOT_DISCRIMINATING);
    const below = rowFor(rectifierRows(2, -45, replayOf(cardAt(2, -45), -offset, 0)), "tp67");
    expect(below.discriminating).toBe(false);
    expect(below.reading).toBe(NOT_DISCRIMINATING);
  });

  test("a model exactly equal to the card has no difference to read, so it is not discriminating", () => {
    for (const r of rectifierRows(2, -40, replayOf(cardAt(2, -40), 0, 0))) {
      expect(r.discriminating).toBe(false);
      expect(r.reading).toBe(NOT_DISCRIMINATING);
    }
  });
});

describe("R2 readings (decision 4)", () => {
  test("a rectifier replay above the card that does not agree reads \"supports the rectifier stage as modelled ...\"", () => {
    const r = rowFor(rectifierRows(2, -40, replayOf(cardAt(2, -40), 0.02, 0)), "tp67");
    expect(r.discriminating).toBe(true);
    expect(r.gainEffectDb).toBeGreaterThan(0.25);
    expect(r.agrees).toBe(false);
    expect(r.reading).toBe("supports the rectifier stage as modelled, under this law, as a source of the excess");
    expect(r.reading).toBe(R2_READINGS.supports);
  });

  test("below reads \"... departs below the card\"", () => {
    const r = rowFor(rectifierRows(2, -40, replayOf(cardAt(2, -40), -0.02, 0)), "tp67");
    expect(r.agrees).toBe(false);
    expect(r.reading).toBe("the rectifier stage as modelled, under this law, departs below the card");
  });

  test("agreeing reads \"weakens ...\"", () => {
    const r = rowFor(rectifierRows(2, -40, replayOf(cardAt(2, -40), 0.001, 0.001)), "tp66");
    expect(r.agrees).toBe(true);
    expect(r.reading).toBe("weakens the rectifier stage as modelled, under this law, as a source of the excess");
  });

  test("the R2 row's figures: line-equivalent, gain effect, rule (ii) and the anode-bias estimate", () => {
    const c = cardAt(2, -40);
    const circuit = circuitCellFor(circuits, 2, -40);
    const law = lawFor(laws, 2);
    const t = cardTransfers(c);
    const r = rowFor(rectifierRows(2, -40, replayOf(c, 0.004, 0)), "tp67");
    expect(r.differenceVolts).toBeCloseTo(0.004, 12);
    expect(r.differencePercent).toBeCloseTo((100 * 0.004) / c.rises.rectifier, 9);
    expect(r.lineEquivalentVolts).toBeCloseTo(0.004 * t.tp66OverTp67 * t.tp65OverTp66 * t.lineOverTp65, 12);
    expect(r.gainEffectDb).toBe(riseGainEffectDb(law, circuit, r.lineEquivalentVolts));
    expect(r.rule).toBe("relative-10pct");
    expect(r.ruleAgrees).toBe(true);
    const bias = anodeBiasEstimateVolts(c, 2);
    const rest = anodeBiasZeroSignalVolts(zeroMeansOf(2), 2);
    expect(r.anodeBiasVolts).toBe(bias);
    expect(r.anodeBiasZeroSignalVolts).toBe(rest);
    expect(r.anodeBiasIncrementVolts).toBe(bias - rest);
    // Operator, 2026-12-14: the increment is carried, the zero-signal drop cancelling in every rise.
    expect(bias).toBeCloseTo(0.00571, 5);
    expect(rest).toBeCloseTo(0.00272, 5);
    expect(r.anodeBiasIncrementVolts).toBeCloseTo(0.00299, 5);
    const incrementLine = lineEquivalentVolts(bias - rest, [t.tp66OverTp67, t.tp65OverTp66, t.lineOverTp65]);
    expect(r.anodeBiasLineEquivalentVolts).toBe(incrementLine);
    expect(r.anodeBiasGainEffectDb).toBe(riseGainEffectDb(law, circuit, incrementLine));
    const r66 = rowFor(rectifierRows(2, -40, replayOf(c, 0, 0.004)), "tp66");
    expect(r66.lineEquivalentVolts).toBeCloseTo(0.004 * t.tp65OverTp66 * t.lineOverTp65, 12);
  });
});

describe("eligibility (Review Focus 5)", () => {
  test("a stage with |change| ≥ 1 mV is excluded", () => {
    const c = cardAt(2, -40);
    const drifting: CardStageCell = { ...c, changes: { ...c.changes, follower: { at: 0, zeroSignal: -0.001 } } };
    for (const r of rectifierRows(2, -40, replayOf(c, 0.02, 0), drifting)) {
      expect(r.excluded).toBe("card node not stable");
      expect(r.agrees).toBeNull();
      expect(r.reading).toBeNull();
    }
    const splitter: CardStageCell = { ...c, splitterChanges: { ...c.splitterChanges, collector: { at: 0.001, zeroSignal: 0 } } };
    expect(rowFor(rectifierRows(2, -40, replayOf(c, 0, 0), splitter), "tp67").excluded).toBe("card node not stable");
    expect(rowFor(rectifierRows(2, -40, replayOf(c, 0, 0), c), "tp67").excluded).toBeNull();
  });

  test("a drifting model output is excluded", () => {
    const rows = rectifierRows(2, -40, replayOf(cardAt(2, -40), 0, 0, 0.001));
    for (const r of rows) expect(r.excluded).toBe("model not stable");
    const stable = rectifierRows(2, -40, replayOf(cardAt(2, -40), 0, 0, 0.000999));
    for (const r of stable) expect(r.excluded).toBeNull();
  });

  test("a trace seam is excluded", () => {
    for (const r of rectifierRows(2, -40, replayOf(cardAt(2, -40), 0, 0), cardAt(2, -40), true)) {
      expect(r.excluded).toBe("trace seam");
      expect(r.agrees).toBeNull();
    }
  });

  test("eligibleCounts uses the eligible denominator; counts are per band and in total", () => {
    const rows = [
      ...rectifierRows(2, -40, replayOf(cardAt(2, -40), 0.001, 0.001)), // 2 eligible, discriminating, agree
      ...rectifierRows(2, -30, replayOf(cardAt(2, -30), 0.05, 0.05)), // 2 eligible, discriminating, not agree
      ...rectifierRows(2, -45, replayOf(cardAt(2, -45), 0, 0), cardAt(2, -45), true), // 2 excluded
      ...rectifierRows(3, -30, replayOf(cardAt(3, -30), 0, 0)), // 2 eligible, not discriminating
    ];
    const counts = eligibleCounts(rows);
    expect([...counts.byKind.keys()]).toEqual(["rectifier"]);
    const k = counts.byKind.get("rectifier");
    if (k === undefined) throw new Error("no rectifier counts");
    expect(k.total).toEqual({ eligible: 6, discriminating: 4, notSubject: 0, agrees: 2, reportedOnly: false });
    expect(k.perBand.get(2)).toEqual({ eligible: 4, discriminating: 4, notSubject: 0, agrees: 2, reportedOnly: false });
    expect(k.perBand.get(3)).toEqual({ eligible: 2, discriminating: 0, notSubject: 0, agrees: 0, reportedOnly: false });
    expect(k.perBand.has(1)).toBe(false);
    expect(counts.excluded.map((e) => e.reason)).toEqual(["trace seam", "trace seam"]);
    expect(counts.excluded.every((e) => e.row.band === 2 && e.row.inputDbv === -45)).toBe(true);
  });
});

describe("R2's seam rule (Review Focus 4)", () => {
  test("rectifierDriveSeam checks both splitter outputs and the drive a", () => {
    const t = traceFor(traces, 2, -40);
    const s = rectifierDriveSeam(t);
    expect(s.splitterEmitter).toEqual(seamCheck(t, "splitterEmitter"));
    expect(s.splitterCollector).toEqual(seamCheck(t, "splitterCollector"));
    expect(s.drive).toEqual(seamCheckOf(replayDrive(t).a, "a"));
    expect(s.flagged).toBe(false);
    const e = t.volts.splitterEmitter;
    const step = (e[64] ?? NaN) - (e[63] ?? NaN);
    const seamed: StageTrace = { ...t, volts: { ...t.volts, splitterEmitter: e.map((v, i) => (i === 0 ? v + 0.05 * Math.abs(step) : v)) } };
    const f = rectifierDriveSeam(seamed);
    expect(f.splitterEmitter.flagged).toBe(true);
    expect(f.flagged).toBe(true);
  });

  test("seamCheckOf a series equals seamCheck of the same trace node, and flags a 2% departure", () => {
    const t = traceFor(traces, 2, -40);
    expect(seamCheckOf(t.volts.follower, "follower")).toEqual(seamCheck(t, "follower"));
    const v = new Float64Array(1280).map((_, i) => Math.sin((2 * Math.PI * i) / 64));
    expect(seamCheckOf(v, "sine").flagged).toBe(false);
    const step = (v[64] ?? NaN) - (v[63] ?? NaN);
    v[0] = (v[0] ?? NaN) + 0.02 * step;
    expect(seamCheckOf(v, "sine").flagged).toBe(true);
  });
});

describe("R1: the amplifier gain", () => {
  test("the card's gain is read against the ideal and the corrected model gain", () => {
    const c = cardAt(2, -40);
    const ideal = modelGainDb(2, 1);
    const corrected = modelGainDb(2, GAIN_CORRECTION);
    const rows = compareReplayGain(2, -40, c, { emitter: ideal + 0.1, collector: corrected - 0.2 });
    expect(rows.length).toBe(4);
    const at = (output: "emitter" | "collector", model: "ideal" | "corrected") => {
      const r = rows.find((x) => x.output === output && x.model === model);
      if (r === undefined) throw new Error(`no ${output} ${model} row`);
      return r;
    };
    expect(at("emitter", "ideal").differenceDb).toBeCloseTo(-0.1, 12);
    expect(at("emitter", "ideal").agrees).toBe(true);
    expect(at("emitter", "corrected").agrees).toBe(false);
    expect(at("emitter", "ideal").reading).toBe(R1_READINGS.ideal);
    expect(at("emitter", "corrected").reading).toBe(R1_READINGS.ideal);
    expect(at("collector", "corrected").reading).toBe(R1_READINGS.corrected);
    expect(at("collector", "corrected").nearBoundary).toBe(true);
    expect(at("emitter", "ideal").discriminating).toBeNull();
    const gainCounts = eligibleCounts(rows).byKind.get("gain");
    expect(gainCounts?.total).toEqual({ eligible: 4, discriminating: 0, notSubject: 4, agrees: 2, reportedOnly: false });
    const neither = compareReplayGain(2, -40, c, { emitter: ideal + 1, collector: ideal + 1 });
    for (const r of neither) expect(r.reading).toBe(R1_READINGS.neither);
    expect(R1_READINGS).toEqual({
      ideal: "the card's gain agrees with the ideal",
      corrected: "the card's gain agrees with the corrected",
      both: "the card's gain agrees with both",
      neither: "the card's gain agrees with neither",
    });
  });

  test("an unstable splitter output excludes R1; the stage nodes do not", () => {
    const c = cardAt(2, -40);
    const g = { emitter: modelGainDb(2, 1), collector: modelGainDb(2, 1) };
    const splitter: CardStageCell = { ...c, splitterChanges: { ...c.splitterChanges, emitter: { at: 0, zeroSignal: 0.0012 } } };
    for (const r of compareReplayGain(2, -40, splitter, g)) {
      expect(r.excluded).toBe("card node not stable");
      expect(r.agrees).toBeNull();
      expect(r.reading).toBeNull();
    }
    const stage: CardStageCell = { ...c, changes: { ...c.changes, rectifier: { at: 0.002, zeroSignal: 0 } } };
    for (const r of compareReplayGain(2, -40, stage, g)) expect(r.excluded).toBeNull();
  });
});

describe("R2: the tp66 row's note (operator, 2026-12-14, Task 6 review I1)", () => {
  test("the tp66 row carries the Qn09 base-current omission with its gain effect for the cell; tp67 carries none", () => {
    const c = cardAt(2, -40);
    const rows = rectifierRows(2, -40, replayOf(c, 0.01, 0.01));
    const [base] = omissions(2, -40, c, circuitCellFor(circuits, 2, -40), lawFor(laws, 2));
    if (base === undefined) throw new Error("no Qn09 base current omission");
    expect(rowFor(rows, "tp66").omissionNote).toEqual({ omission: "Qn09 base current", lineEquivalentVolts: base.lineEquivalentVolts, gainEffectDb: base.gainEffectDb });
    expect(rowFor(rows, "tp67").omissionNote).toBeNull();
  });
});

describe("R3: the model's omissions and the integrator", () => {
  test("omissions report the card's transfers with their gain effects and carry no reading", () => {
    const c = cardAt(2, -40);
    const circuit = circuitCellFor(circuits, 2, -40);
    const law = lawFor(laws, 2);
    const t = cardTransfers(c);
    const rows = omissions(2, -40, c, circuit, law);
    expect(rows.map((r) => r.omission)).toEqual(["Qn09 base current", "follower Vbe", "control-line leak"]);
    const [base, vbe, leak] = rows;
    if (base === undefined || vbe === undefined || leak === undefined) throw new Error("three omissions expected");
    expect(base.cardTransfer).toBe(t.tp66OverTp67);
    expect(base.lineEquivalentVolts).toBeCloseTo((1 - t.tp66OverTp67) * c.rises.rectifier * t.tp65OverTp66 * t.lineOverTp65, 15);
    expect(vbe.cardTransfer).toBe(t.tp65OverTp66);
    expect(vbe.lineEquivalentVolts).toBeCloseTo((1 - t.tp65OverTp66) * c.rises.preIntegrator * t.lineOverTp65, 15);
    expect(leak.cardTransfer).toBe(t.lineOverTp65);
    expect(leak.lineEquivalentVolts).toBeCloseTo((1 - t.lineOverTp65) * c.rises.follower, 15);
    for (const r of rows) {
      expect(r.gainEffectDb).toBe(riseGainEffectDb(law, circuit, r.lineEquivalentVolts));
      expect(Object.keys(r).sort()).toEqual(["band", "cardTransfer", "gainEffectDb", "inputDbv", "lineEquivalentVolts", "omission"]);
    }
    expect(CONTROL_LINE_LEAK_PREDICTED).toBe(0.983);
  });

  test("an integrator row gives the ripple, the harmonics, the stability, the cut-off count and the seam flag", () => {
    const trace = traceFor(traces, 2, -40);
    const circuit: CircuitCell = circuitCellFor(circuits, 2, -40);
    const window = new Float64Array(6400).map((_, i) => 0.44 + 0.00003 * Math.sin((2 * Math.PI * 2 * i) / 64));
    const replay: ReturnType<typeof replayIntegrator> = {
      line: { meanVolts: 0.44, lastWindowChangeVolts: 0.0002 },
      lineMinVolts: 0.44 - 0.00003,
      lineMaxVolts: 0.44 + 0.00003,
      qn09CutOffSamples: 0,
      lineWindowVolts: window,
    };
    const r = integratorRow(2, -40, "pwl", replay, trace, circuit);
    expect(r.band).toBe(2);
    expect(r.law).toBe("pwl");
    expect(r.lineRippleVolts).toBeCloseTo(0.00006, 15);
    expect(r.line2kHzVolts).toBeCloseTo(0.00003, 12);
    expect(r.lineLastWindowChangeVolts).toBe(0.0002);
    expect(r.lineStable).toBe(true);
    expect(r.qn09CutOffSamples).toBe(0);
    const zero = circuit.controlMeanVolts - circuit.controlRiseVolts;
    expect(r.cardControlMinRiseVolts).toBeCloseTo(circuit.controlMinVolts - zero, 15);
    expect(r.cardControlMaxRiseVolts).toBeCloseTo(circuit.controlMaxVolts - zero, 15);
    expect(r.cardControl1kHzVolts).toBe(harmonicAmplitude(trace.volts.control, 1, 64));
    expect(r.cardControl2kHzVolts).toBe(harmonicAmplitude(trace.volts.control, 2, 64));
    expect(r.seamFlag).toBeNull();
    expect(r.seam.flagged).toBe(false);
  });

  test("a flagged integrator replay is reported with the flag, not excluded", () => {
    const trace = traceFor(traces, 2, -40);
    const f = trace.volts.follower;
    const step = (f[64] ?? NaN) - (f[63] ?? NaN);
    const follower = f.map((v, i) => (i === 0 ? v + 0.05 * Math.abs(step) + 1e-6 : v));
    const seamed: StageTrace = { ...trace, volts: { ...trace.volts, follower } };
    const replay: ReturnType<typeof replayIntegrator> = {
      line: { meanVolts: 0.44, lastWindowChangeVolts: 0 },
      lineMinVolts: 0.44,
      lineMaxVolts: 0.44,
      qn09CutOffSamples: 0,
      lineWindowVolts: new Float64Array(6400).fill(0.44),
    };
    const r = integratorRow(2, -40, "exponential", replay, seamed, circuitCellFor(circuits, 2, -40));
    expect(r.seam.flagged).toBe(true);
    expect(r.seamFlag).toBe("trace seam");
    expect(Object.keys(r)).not.toContain("excluded");
    expect(Object.keys(r)).not.toContain("reading");
  });
});

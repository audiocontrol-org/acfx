import { describe, expect, test } from "bun:test";
import { join } from "node:path";
import { acRms } from "@/ac-rms";
import { cardValue } from "@/card-values";
import { circuitCells } from "@/control-voltage-circuit";
import { BANDS, detectorWeights, type Band } from "@/detector";
import {
  anodeBiasEstimateVolts,
  anodeBiasZeroSignalVolts,
  cardOperatingPoint,
  cardStageCells,
  cardTheveninGainDb,
  cardTransfers,
  circuitCellFor,
  replayDrive,
  replayFollower,
  seamCheck,
  theveninMix,
  type CardStageCell,
} from "@/detector-stages-card";
import { loadDetectorStagesTraces, traceFor, type StageTrace, type TraceNode } from "@/detector-stages-traces";
import { CONTROL_VOLTAGE_DIR, DETECTOR_STAGES_DIR, column, loadFixture, type Cell, type Fixture } from "@/fixtures";

const stagesFixture = (): Fixture => loadFixture(join(DETECTOR_STAGES_DIR, "detector-stages.json"));
const controlFixture = (): Fixture => loadFixture(join(CONTROL_VOLTAGE_DIR, "control-voltage.json"));
const traces = loadDetectorStagesTraces(join(DETECTOR_STAGES_DIR, "detector-stages-traces.json"));

/** The control-voltage columns both fixtures share (detector-stages.json's notes: "run through c3StopSeconds"). */
const CONTROL_COLUMNS = [
  "run", "inputDbv", "controlMeanVolts", "controlMinVolts", "controlMaxVolts", "controlRiseVolts", "riseValid",
  "controlChangeVolts", "compressorInputRms", "compressorOutputRms", "compressorGainDb", "pin4GainDb", "c3RuleGainDb",
  "c3PublishedGainDb", "settled", "relativeChange", "stopSeconds", "c3StopSeconds",
];

function cellAt(cells: readonly CardStageCell[], band: Band, level: number): CardStageCell {
  const c = cells.find((x) => x.band === band && x.inputDbv === level);
  if (c === undefined) throw new Error(`no card stage cell for band ${band} at ${level}`);
  return c;
}

/** The fixture with one row's cell replaced (null: the zero-signal row). */
function withCell(f: Fixture, band: number, level: number | null, name: string, value: Cell): Fixture {
  return {
    ...f,
    series: f.series.map((s) => {
      if (s.coordinates["band"] !== band) return s;
      const idx = s.columns.indexOf(name);
      const lvl = s.columns.indexOf("inputDbv");
      return { ...s, rows: s.rows.map((r) => (r[lvl] === level ? r.map((c, i) => (i === idx ? value : c)) : r)) };
    }),
  };
}

/** A trace with every node at zero but those given, 1280 samples on the traces' timebase. */
function handTrace(band: Band, nodes: Partial<Record<TraceNode, Float64Array>>): StageTrace {
  const n = 1280;
  const timebaseSeconds = new Float64Array(n).map((_, i) => i / 64000);
  const nodeMap: Record<TraceNode, string> = {
    compressorInput: "in", compressorOutput: "out", mix: "mix", splitterCollector: "c", splitterEmitter: "e",
    rectifier: "tp67", preIntegrator: "tp66", follower: "tp65", control: "line",
  };
  const zero = (): Float64Array => new Float64Array(n);
  const volts: Record<TraceNode, Float64Array> = {
    compressorInput: nodes.compressorInput ?? zero(),
    compressorOutput: nodes.compressorOutput ?? zero(),
    mix: nodes.mix ?? zero(),
    splitterCollector: nodes.splitterCollector ?? zero(),
    splitterEmitter: nodes.splitterEmitter ?? zero(),
    rectifier: nodes.rectifier ?? zero(),
    preIntegrator: nodes.preIntegrator ?? zero(),
    follower: nodes.follower ?? zero(),
    control: nodes.control ?? zero(),
  };
  return { band, run: "driven", inputDbv: -40, stopSeconds: 0.5, settled: true, launchCommit: "hand", timebaseSeconds, nodeMap, volts };
}

const sine = (n: number, amplitude: number, offset: number): Float64Array =>
  new Float64Array(n).map((_, i) => offset + amplitude * Math.sin((2 * Math.PI * i) / 64));

describe("cardStageCells", () => {
  test("cardStageCells reads the pinned band 2 -40 dBV rises", () => {
    const c = cellAt(cardStageCells(stagesFixture()).driven, 2, -40);
    expect(c.rises.rectifier).toBeCloseTo(0.461899, 6);
    expect(c.rises.preIntegrator).toBeCloseTo(0.460822, 6);
    expect(c.rises.follower).toBeCloseTo(0.450127, 6);
    expect(c.rises.control).toBeCloseTo(0.442679, 6);
  });

  test("the zero-signal rectifier means", () => {
    const { zeroMeans } = cardStageCells(stagesFixture());
    for (const band of BANDS) {
      const z = zeroMeans.get(band);
      if (z === undefined) throw new Error(`no zero means for band ${band}`);
      expect(z.rectifier).toBeCloseTo(band <= 2 ? 3.573804 : 3.544273, 6);
    }
  });

  test("every band has its three driven levels, and changes come from the row and the zero-signal row", () => {
    const f = stagesFixture();
    const { driven } = cardStageCells(f);
    expect(driven.length).toBe(12);
    const c = cellAt(driven, 2, -40);
    const s = f.series.find((x) => x.coordinates["band"] === 2);
    if (s === undefined) throw new Error("no band 2 series");
    const zeroRow = column(s, "run").indexOf("zero-signal");
    const row = column(s, "inputDbv").indexOf(-40);
    const at = (name: string, r: number): Cell | undefined => column(s, name)[r];
    expect(at("rectifierChangeVolts", row)).toBe(c.changes.rectifier.at);
    expect(at("rectifierZeroSignalChangeVolts", row)).toBe(c.changes.rectifier.zeroSignal);
    expect(at("followerChangeVolts", row)).toBe(c.changes.follower.at);
    expect(at("controlChangeVolts", row)).toBe(c.changes.control.at);
    expect(at("controlChangeVolts", zeroRow)).toBe(c.changes.control.zeroSignal);
    expect(at("rectifierMeanVolts", row)).toBe(c.means.rectifier);
    expect(at("splitterEmitterChangeVolts", row)).toBe(c.splitterChanges.emitter.at);
    expect(at("splitterEmitterZeroSignalChangeVolts", row)).toBe(c.splitterChanges.emitter.zeroSignal);
    expect(at("splitterCollectorChangeVolts", row)).toBe(c.splitterChanges.collector.at);
    expect(at("splitterCollectorZeroSignalChangeVolts", row)).toBe(c.splitterChanges.collector.zeroSignal);
  });

  test("cardStageCells picks rows and series by value: a reversed fixture gives the same cells", () => {
    const f = stagesFixture();
    const reversed: Fixture = { ...f, series: [...f.series].reverse().map((x) => ({ ...x, rows: [...x.rows].reverse() })) };
    expect(reversed.series[0]?.coordinates["band"]).toBe(4);
    const a = cardStageCells(f);
    const b = cardStageCells(reversed);
    expect(b.driven).toEqual(a.driven);
    expect(b.zeroMeans).toEqual(a.zeroMeans);
  });

  test("cardStageCells refuses a null where a number is needed, naming the column", () => {
    expect(() => cardStageCells(withCell(stagesFixture(), 2, -40, "rectifierRiseVolts", null))).toThrow(/rectifierRiseVolts/);
    expect(() => cardStageCells(withCell(stagesFixture(), 3, null, "followerMeanVolts", null))).toThrow(/followerMeanVolts/);
    expect(() => cardStageCells(withCell(stagesFixture(), 1, -30, "splitterEmitterRms", null))).toThrow(/splitterEmitterRms/);
  });

  test("cardStageCells refuses another curve", () => {
    expect(() => cardStageCells(controlFixture())).toThrow(/detector-stages/);
  });
});

describe("the Thevenin mix and gain", () => {
  test("the Thevenin mix uses compressorInput and compressorOutput with detectorWeights, never mixRms", () => {
    const n = 1280;
    const x = sine(n, 0.1, 0.02);
    const y = sine(n, 0.03, -0.01);
    const t = handTrace(3, { compressorInput: x, compressorOutput: y, mix: sine(n, 50, 7) });
    const w = detectorWeights(3);
    const m = theveninMix(t);
    expect(m.length).toBe(n);
    for (let i = 0; i < n; i++) expect(m[i]).toBe(w.input * (x[i] ?? 0) + w.output * (y[i] ?? 0));
  });

  test("cardTheveninGainDb of the vendored band 2 -40 dBV trace", () => {
    const t = traceFor(traces, 2, -40);
    const w = detectorWeights(2);
    const mix = t.volts.compressorInput.map((x, i) => w.input * x + w.output * (t.volts.compressorOutput[i] ?? Number.NaN));
    const rms = (v: Float64Array): number => {
      const mean = v.reduce((s, x) => s + x, 0) / v.length;
      return Math.sqrt(v.reduce((s, x) => s + (x - mean) ** 2, 0) / v.length);
    };
    const g = cardTheveninGainDb(t);
    expect(g.emitter).toBeCloseTo(20 * Math.log10(rms(t.volts.splitterEmitter) / rms(mix)), 10);
    expect(g.collector).toBeCloseTo(20 * Math.log10(rms(t.volts.splitterCollector) / rms(mix)), 10);
  });

  test("acRms is the RMS about the mean", () => {
    expect(acRms(new Float64Array([1, 3, 1, 3]))).toBe(1);
    expect(acRms(sine(1280, 2, 5))).toBeCloseTo(Math.SQRT2, 12);
  });
});

describe("the replay inputs", () => {
  test("replayDrive of a trace with collector = −emitter has zero common mode and a = emitter AC", () => {
    const e = sine(1280, 0.4, 0.3);
    const c = e.map((v) => -v);
    const d = replayDrive(handTrace(2, { splitterEmitter: e, splitterCollector: c }));
    expect(d.commonModeRms).toBe(0);
    const mean = e.reduce((s, v) => s + v, 0) / e.length;
    for (let i = 0; i < e.length; i++) expect(d.a[i]).toBeCloseTo((e[i] ?? 0) - mean, 14);
    expect(d.differentialRms).toBeCloseTo(acRms(e), 14);
  });

  test("seamCheck does not flag a sine cut at its steepest phase, nor the vendored band 2 -40 dBV splitter traces, and flags a 2% seam departure", () => {
    const steep = handTrace(2, { splitterEmitter: sine(1280, 1, 0) });
    expect(seamCheck(steep, "splitterEmitter").flagged).toBe(false);
    const t = traceFor(traces, 2, -40);
    expect(seamCheck(t, "splitterEmitter").flagged).toBe(false);
    expect(seamCheck(t, "splitterCollector").flagged).toBe(false);
    const v = sine(1280, 1, 0);
    const step = (v[64] ?? 0) - (v[63] ?? 0);
    v[0] = (v[0] ?? 0) + 0.02 * step;
    const s = seamCheck(handTrace(2, { splitterEmitter: v }), "splitterEmitter");
    expect(s.seamStep).toBeCloseTo(1.02 * step, 12);
    expect(s.periodicStep).toBeCloseTo(step, 12);
    expect(s.flagged).toBe(true);
  });

  test("replayFollower of the zero-signal trace is the model rest to 1 µV", () => {
    const { zeroMeans } = cardStageCells(stagesFixture());
    for (const band of BANDS) {
      const z = zeroMeans.get(band);
      if (z === undefined) throw new Error(`no zero means for band ${band}`);
      const rest = band * 0.1 - 0.05;
      const f = replayFollower(traceFor(traces, band, null), z.follower, rest);
      for (const v of f) expect(Math.abs(v - rest)).toBeLessThan(1e-6);
    }
  });

  test("replayFollower of the driven band 2 -40 dBV trace is the card's follower rebased onto the model rest", () => {
    const { driven, zeroMeans } = cardStageCells(stagesFixture());
    const z = zeroMeans.get(2);
    if (z === undefined) throw new Error("no zero means for band 2");
    const t = traceFor(traces, 2, -40);
    const rest = 0.25;
    const f = replayFollower(t, z.follower, rest);
    expect(f.length).toBe(t.volts.follower.length);
    t.volts.follower.forEach((v, i) => expect(f[i]).toBe(v - z.follower + rest));
    // The trace's last 20 cycles against the fixture's 100-cycle window: the rise agrees to 0.1 mV.
    const mean = f.reduce((s, x) => s + x, 0) / f.length;
    expect(Math.abs(mean - rest - cellAt(driven, 2, -40).rises.follower)).toBeLessThan(1e-4);
  });

  test("theveninMix and replayDrive refuse nodes of unequal length, naming them", () => {
    const short = new Float64Array(1279);
    expect(() => theveninMix(handTrace(2, { compressorOutput: short }))).toThrow(/compressorOutput.*1279.*1280|compressorInput.*1280.*1279/);
    expect(() => replayDrive(handTrace(2, { splitterCollector: short }))).toThrow(/splitterCollector.*1279.*1280|splitterEmitter.*1280.*1279/);
  });
});

describe("the card's means, transfers and operating point", () => {
  test("anodeBiasEstimateVolts is (Rn33 ∥ Rn34) times the card's DC current", () => {
    const c = cellAt(cardStageCells(stagesFixture()).driven, 2, -40);
    // Band 2, -40 dBV: rectifierMeanVolts and preIntegratorMeanVolts in detector-stages.json.
    const tp67 = 4.035703110460767;
    const tp66 = 4.031956736149911;
    // Each anode resistor carries its own diode's DC current: Rn33 ∥ Rn34 = 3400 ohm times the total.
    const hand = 3400 * ((tp67 - 3.2) / 560000 + (tp67 - tp66) / 20000);
    expect(cardValue("R233")).toBe(6800);
    expect(cardValue("R234")).toBe(6800);
    expect(hand).toBeCloseTo(0.00571, 5);
    expect(anodeBiasEstimateVolts(c, 2)).toBeCloseTo(hand, 12);
    expect(() => anodeBiasEstimateVolts(c, 3)).toThrow(/band/);
  });

  test("anodeBiasZeroSignalVolts is the same estimate from the zero-signal means", () => {
    const { driven, zeroMeans } = cardStageCells(stagesFixture());
    const z = zeroMeans.get(2);
    if (z === undefined) throw new Error("no band 2 zero means");
    const c = cellAt(driven, 2, -40);
    const asCell: CardStageCell = { ...c, means: z };
    expect(anodeBiasZeroSignalVolts(z, 2)).toBe(anodeBiasEstimateVolts(asCell, 2));
  });

  test("cardTransfers are the ratios of the card's rises", () => {
    const c = cellAt(cardStageCells(stagesFixture()).driven, 2, -40);
    const t = cardTransfers(c);
    expect(t.tp66OverTp67).toBe(c.rises.preIntegrator / c.rises.rectifier);
    expect(t.tp65OverTp66).toBe(c.rises.follower / c.rises.preIntegrator);
    expect(t.lineOverTp65).toBe(c.rises.control / c.rises.follower);
  });

  test("cardOperatingPoint reads Qn07's zero-signal collector", () => {
    const op = cardOperatingPoint(stagesFixture(), 1);
    expect(op.collectorVolts).toBe(4.436978661520942);
    expect(op.collectorCurrentAmps).toBe(0.0010008567319959554);
  });

  test("circuitCellFor selects by band and level", () => {
    const cells = circuitCells(controlFixture());
    const c = circuitCellFor(cells, 2, -40);
    expect(c.band).toBe(2);
    expect(c.inputDbv).toBe(-40);
    expect(() => circuitCellFor({ driven: [], zero: [] }, 2, -40)).toThrow(/band 2/);
  });

  test("the detector-stages and control-voltage fixtures' control columns are equal", () => {
    const stages = stagesFixture();
    const control = controlFixture();
    let compared = 0;
    for (const band of BANDS) {
      const s = stages.series.find((x) => x.coordinates["band"] === band);
      const c = control.series.find((x) => x.coordinates["band"] === band);
      if (s === undefined || c === undefined) throw new Error(`band ${band} missing`);
      const sLevels = column(s, "inputDbv");
      const cLevels = column(c, "inputDbv");
      expect([...sLevels].sort()).toEqual([...cLevels].sort());
      for (const name of CONTROL_COLUMNS) {
        const sc = column(s, name);
        const cc = column(c, name);
        cLevels.forEach((lvl, i) => {
          const j = sLevels.indexOf(lvl);
          expect(j).toBeGreaterThanOrEqual(0);
          expect(sc[j]).toBe(cc[i]);
          compared++;
        });
      }
    }
    expect(compared).toBe(4 * 4 * 18);
  });
});

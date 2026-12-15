// The card side of the detector-stages comparison: what the model's own definitions need, derived
// from the vendored CAT22 detector-stages fixture and its replay traces
// (tests/fixtures/a-type-encoder/detector-stages, diagnostic; plan
// docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md, decisions 2-3).
//
// Rows are selected by the series' band coordinate and the run/inputDbv columns, never by position,
// and a null where a number is needed throws, naming the column. Nothing here is scored.
//
// Two mixes (Review Focus 3): the fixture's mixRms is read at Cn07's + plate, near Qn07's virtual
// ground. The model's amplifier gain is defined against the Thevenin mix w_in·x + w_out·y
// (detectorWeights), so the card's gain is computed here from the traces' compressor input and
// output. mixRms is never read for a gain; the fixture's ampGainEmitterDb is carried, unscored.
import { acRms } from "@/ac-rms";
import { cardValue } from "@/card-values";
import { DRIVEN_LEVELS, type CircuitCell, type CircuitCells, type DrivenLevel } from "@/control-voltage-circuit";
import { BANDS, detectorWeights, isBand, type Band } from "@/detector";
import type { StageTrace, TraceNode } from "@/detector-stages-traces";
import { column, type Cell, type Fixture, type FixtureSeries } from "@/fixtures";

export type Stage = "rectifier" | "preIntegrator" | "follower" | "control";
export const STAGES: readonly Stage[] = ["rectifier", "preIntegrator", "follower", "control"];

export interface CardStageCell {
  band: Band;
  inputDbv: DrivenLevel;
  /** Each stage's mean less the same band's zero-signal mean (the fixture's rise columns). */
  rises: Record<Stage, number>;
  /** Each stage's mean over the window at this run's stop (absolute, volts). */
  means: Record<Stage, number>;
  /** Each stage's change at this run's stop and at the zero-signal stop (control: controlChangeVolts). */
  changes: Record<Stage, { at: number; zeroSignal: number }>;
  splitterEmitterRms: number;
  splitterCollectorRms: number;
  /** Each splitter output's change at this run's stop and at the zero-signal stop (eligibility, decision 3). */
  splitterChanges: Record<"emitter" | "collector", { at: number; zeroSignal: number }>;
  /** Against Cn07's + plate, not the Thevenin mix: a different quantity, unscored. */
  fixtureAmpGainEmitterDb: number;
}

/** The fixture's columns for each stage. */
const COLUMNS: Record<Stage, { rise: string; mean: string; change: string; zeroChange: string }> = {
  rectifier: { rise: "rectifierRiseVolts", mean: "rectifierMeanVolts", change: "rectifierChangeVolts", zeroChange: "rectifierZeroSignalChangeVolts" },
  preIntegrator: { rise: "preIntegratorRiseVolts", mean: "preIntegratorMeanVolts", change: "preIntegratorChangeVolts", zeroChange: "preIntegratorZeroSignalChangeVolts" },
  follower: { rise: "followerRiseVolts", mean: "followerMeanVolts", change: "followerChangeVolts", zeroChange: "followerZeroSignalChangeVolts" },
  control: { rise: "controlRiseVolts", mean: "controlMeanVolts", change: "controlChangeVolts", zeroChange: "controlChangeVolts" },
};

function perStage(read: (s: Stage) => number): Record<Stage, number> {
  return { rectifier: read("rectifier"), preIntegrator: read("preIntegrator"), follower: read("follower"), control: read("control") };
}

function seriesFor(fixture: Fixture, band: Band): FixtureSeries {
  const found = fixture.series.filter((s) => s.coordinates["band"] === band);
  const [only] = found;
  if (found.length > 1) throw new Error(`detector-stages fixture: ${found.length} series for band ${band}`);
  if (only === undefined) throw new Error(`detector-stages fixture: no series for band ${band}`);
  return only;
}

function numberAt(series: FixtureSeries, row: number, name: string): number {
  const c = column(series, name)[row];
  const where = `detector-stages fixture band ${series.coordinates["band"]}, row ${row}`;
  if (c === undefined) throw new Error(`${where}: no cell in column "${name}"`);
  if (typeof c !== "number") throw new Error(`${where}: column "${name}" must be a number, got ${c === null ? "null" : typeof c}`);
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
  const [only] = hits;
  if (hits.length > 1) throw new Error(`detector-stages fixture band ${band}: ${hits.length} ${what} runs`);
  if (only === undefined) throw new Error(`detector-stages fixture band ${band}: no ${what} run`);
  return only;
}

const zeroRow = (series: FixtureSeries): number => onlyRow(series, "zero-signal", (run) => run === "zero-signal");

function checkFixture(fixture: Fixture): void {
  if (fixture.curve !== "detector-stages") throw new Error(`needs the detector-stages fixture, got ${fixture.curve}`);
  for (const s of fixture.series) {
    const b = s.coordinates["band"];
    if (b === undefined || !isBand(b)) throw new Error(`detector-stages fixture: series "${s.label}" has no band coordinate 1-4`);
  }
}

/** Each band's driven cells at -45, -40 and -30 dBV, and each band's zero-signal stage means. */
export function cardStageCells(fixture: Fixture): { driven: readonly CardStageCell[]; zeroMeans: ReadonlyMap<Band, Record<Stage, number>> } {
  checkFixture(fixture);
  const driven: CardStageCell[] = [];
  const zeroMeans = new Map<Band, Record<Stage, number>>();
  for (const band of BANDS) {
    const series = seriesFor(fixture, band);
    const z = zeroRow(series);
    zeroMeans.set(band, perStage((s) => numberAt(series, z, COLUMNS[s].mean)));
    for (const level of DRIVEN_LEVELS) {
      const r = onlyRow(series, `driven ${level} dBV`, (run, lvl) => run === "driven" && lvl === level);
      const changeAt = perStage((s) => numberAt(series, r, COLUMNS[s].change));
      const changeZero = perStage((s) => numberAt(series, s === "control" ? z : r, COLUMNS[s].zeroChange));
      const change = (s: Stage): { at: number; zeroSignal: number } => ({ at: changeAt[s], zeroSignal: changeZero[s] });
      driven.push({
        band,
        inputDbv: level,
        rises: perStage((s) => numberAt(series, r, COLUMNS[s].rise)),
        means: perStage((s) => numberAt(series, r, COLUMNS[s].mean)),
        changes: { rectifier: change("rectifier"), preIntegrator: change("preIntegrator"), follower: change("follower"), control: change("control") },
        splitterEmitterRms: numberAt(series, r, "splitterEmitterRms"),
        splitterCollectorRms: numberAt(series, r, "splitterCollectorRms"),
        splitterChanges: {
          emitter: { at: numberAt(series, r, "splitterEmitterChangeVolts"), zeroSignal: numberAt(series, r, "splitterEmitterZeroSignalChangeVolts") },
          collector: { at: numberAt(series, r, "splitterCollectorChangeVolts"), zeroSignal: numberAt(series, r, "splitterCollectorZeroSignalChangeVolts") },
        },
        fixtureAmpGainEmitterDb: numberAt(series, r, "ampGainEmitterDb"),
      });
    }
  }
  return { driven, zeroMeans };
}

/** The two nodes' samples, refusing unequal lengths by name. */
function pairOf(trace: StageTrace, first: TraceNode, second: TraceNode, what: string): [Float64Array, Float64Array] {
  const x = trace.volts[first];
  const y = trace.volts[second];
  if (x.length !== y.length) {
    throw new Error(`${what}: band ${trace.band} ${first} has ${x.length} samples, ${second} has ${y.length}`);
  }
  return [x, y];
}

/** Sample i of a node already checked for length; throws, naming the node, if it is missing. */
function sampleAt(v: Float64Array, i: number, node: TraceNode): number {
  const x = v[i];
  if (x === undefined) throw new Error(`${node} has no sample ${i} (${v.length} samples)`);
  return x;
}

/** The Thevenin mix w_in·compressorInput + w_out·compressorOutput, sample by sample (detectorWeights). */
export function theveninMix(trace: StageTrace): Float64Array {
  const w = detectorWeights(trace.band);
  const [x, y] = pairOf(trace, "compressorInput", "compressorOutput", "theveninMix");
  const out = new Float64Array(x.length);
  for (let i = 0; i < x.length; i++) {
    out[i] = w.input * sampleAt(x, i, "compressorInput") + w.output * sampleAt(y, i, "compressorOutput");
  }
  return out;
}

/** The card's gain from the Thevenin mix to each splitter output: AC RMS over AC RMS, in dB (decision 2). */
export function cardTheveninGainDb(trace: StageTrace): { emitter: number; collector: number } {
  const mix = acRms(theveninMix(trace));
  return {
    emitter: 20 * Math.log10(acRms(trace.volts.splitterEmitter) / mix),
    collector: 20 * Math.log10(acRms(trace.volts.splitterCollector) / mix),
  };
}

function mean(x: Float64Array): number {
  let sum = 0;
  for (const v of x) sum += v;
  return sum / x.length;
}

/**
 * The rectifier replay drive (decision 3, R2): a = (emitter − collector)/2, each about its window
 * mean, so s = |a| as the model takes it. The common-mode part (emitter + collector)/2 is given as
 * its AC RMS beside a's, as a diagnostic of the symmetric-drive assumption.
 */
export function replayDrive(trace: StageTrace): { a: Float64Array; commonModeRms: number; differentialRms: number } {
  const [e, c] = pairOf(trace, "splitterEmitter", "splitterCollector", "replayDrive");
  const em = mean(e);
  const cm = mean(c);
  const a = new Float64Array(e.length);
  const common = new Float64Array(e.length);
  for (let i = 0; i < e.length; i++) {
    const ei = sampleAt(e, i, "splitterEmitter");
    const ci = sampleAt(c, i, "splitterCollector");
    a[i] = (ei - em - (ci - cm)) / 2;
    common[i] = (ei + ci) / 2;
  }
  return { a, commonModeRms: acRms(common), differentialRms: acRms(a) };
}

/** The card's follower trace rebased from its zero-signal mean onto the model's rest (decision 3, R3). */
export function replayFollower(trace: StageTrace, zeroMean: number, modelRest: number): Float64Array {
  return trace.volts.follower.map((v) => v - zeroMean + modelRest);
}

/**
 * Any node's trace rebased from its zero-signal mean onto a model rest, the same arithmetic as
 * replayFollower (the elements plan, Task 8: R3 under the elements takes the card's pre-integrator
 * trace onto the solved absolute tp66 rest).
 */
export function rebasedTrace(trace: StageTrace, node: TraceNode, zeroMean: number, modelRest: number): Float64Array {
  return trace.volts[node].map((v) => v - zeroMean + modelRest);
}

/** A seam check's figures: departure is |seamStep − periodicStep|, volts. */
export interface SeamCheck {
  seamStep: number;
  periodicStep: number;
  departure: number;
  flagged: boolean;
}

/**
 * The periodic seam of a replayed node (decision 3, eligibility): the step from the last sample
 * back to the first, against the step at the same phase one cycle on (v[64] − v[63]). Flagged when
 * they differ by more than 1% of the periodic step.
 */
export function seamCheck(trace: StageTrace, node: TraceNode): SeamCheck {
  return seamCheckOf(trace.volts[node], node);
}

/** seamCheck of any replayed series (such as the drive a, replayDrive); what names it in errors. */
export function seamCheckOf(v: Float64Array, what: string): SeamCheck {
  const at = (i: number): number => {
    const x = v[i];
    if (x === undefined) throw new Error(`seamCheck: ${what} has no sample ${i} (${v.length} samples)`);
    return x;
  };
  const seamStep = at(0) - at(v.length - 1);
  const periodicStep = at(64) - at(63);
  const departure = Math.abs(seamStep - periodicStep);
  return { seamStep, periodicStep, departure, flagged: departure > 0.01 * Math.abs(periodicStep) };
}

/**
 * Decision 3, R2: how far the omitted anode bias resistors lower the anodes' DC. The rectifier's DC
 * current I is Rn35's current plus Qn09's base current, (tp67 − 3.2 V)/Rn35 + (tp67 − tp66)/Rn36,
 * from the card's means. Cn08 and Cn09 block DC, so each anode resistor carries only its own
 * diode's DC current: for the symmetric drive, Rn33·I/2 at each anode. It is written (Rn33 ∥ Rn34)·I,
 * from both card values, so an asymmetric pair would show.
 */
export function anodeBiasEstimateVolts(cell: CardStageCell, band: Band): number {
  if (cell.band !== band) throw new Error(`anodeBiasEstimateVolts: cell is band ${cell.band}, asked for band ${band}`);
  return anodeBiasFromMeans(cell.means.rectifier, cell.means.preIntegrator, band);
}

/** The same estimate at zero signal, from the band's zero-signal tp67 and tp66 means (operator, 2026-12-14: the increment is carried). */
export function anodeBiasZeroSignalVolts(zeroMeans: Record<Stage, number>, band: Band): number {
  return anodeBiasFromMeans(zeroMeans.rectifier, zeroMeans.preIntegrator, band);
}

function anodeBiasFromMeans(tp67: number, tp66: number, band: Band): number {
  const current = (tp67 - cardValue("rail_3v2")) / cardValue(`R${band}35`) + (tp67 - tp66) / cardValue(`R${band}36`);
  const r33 = cardValue(`R${band}33`);
  const r34 = cardValue(`R${band}34`);
  return ((r33 * r34) / (r33 + r34)) * current;
}

/** The card's stage transfer ratios, each a rise over the rise into it (decision 3, R3 and C). */
export function cardTransfers(cell: CardStageCell): { tp66OverTp67: number; tp65OverTp66: number; lineOverTp65: number } {
  return {
    tp66OverTp67: cell.rises.preIntegrator / cell.rises.rectifier,
    tp65OverTp66: cell.rises.follower / cell.rises.preIntegrator,
    lineOverTp65: cell.rises.control / cell.rises.follower,
  };
}

/** The control-voltage cell for the band and level (Review Focus 8); throws on none or several. */
export function circuitCellFor(controlVoltage: CircuitCells, band: Band, level: DrivenLevel): CircuitCell {
  const found = controlVoltage.driven.filter((c) => c.band === band && c.inputDbv === level);
  const [only] = found;
  if (found.length > 1) throw new Error(`control-voltage cells: ${found.length} cells for band ${band} at ${level} dBV`);
  if (only === undefined) throw new Error(`control-voltage cells: no cell for band ${band} at ${level} dBV`);
  return only;
}

/** Qn07's zero-signal operating point on the card (decision 8(a), unscored). */
export function cardOperatingPoint(fixture: Fixture, band: Band): { collectorVolts: number; collectorCurrentAmps: number } {
  checkFixture(fixture);
  const series = seriesFor(fixture, band);
  const z = zeroRow(series);
  return {
    collectorVolts: numberAt(series, z, "ampCollectorMeanVolts"),
    collectorCurrentAmps: numberAt(series, z, "ampCollectorCurrentAmps"),
  };
}

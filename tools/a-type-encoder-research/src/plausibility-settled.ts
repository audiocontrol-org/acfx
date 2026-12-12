// C3 and C4 on the block model's time domain: settled runs at the fixture's levels and
// frequencies (settled-run.ts), every boost from a matched all-off run (c3-measure.ts). Runs
// are stored in a resumable cache (run-cache.ts). A run still unsettled at 4 s is a mismatch.
import { BANDS_ON, c3Boost, runKey, type Configuration, type SettledRun } from "@/c3-measure";
import type { CompressorOptions } from "@/compressor-sim";
import { column, type FixtureSeries } from "@/fixtures";
import { fixture } from "@/plausibility-ac";
import { numbers, plusMinus, type CellCheck, type CurveCheck } from "@/plausibility-check";
import { openRunCache, type RunCache } from "@/run-cache";
import { settledRun } from "@/settled-run";

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function parseRun(raw: unknown): SettledRun {
  if (!isRecord(raw)) throw new Error("cached run is not an object");
  const n = (k: string): number => {
    const v = raw[k];
    if (typeof v !== "number") throw new Error(`cached run: ${k} is not a number`);
    return v;
  };
  const settled = raw.settled;
  if (typeof settled !== "boolean") throw new Error("cached run: settled is not a boolean");
  return { gainDb: n("gainDb"), outputRms: n("outputRms"), settled, relativeChange: n("relativeChange"), stopSeconds: n("stopSeconds") };
}

export interface SettledRunner {
  run(config: Configuration, frequencyHz: number, levelDbv: number): SettledRun;
  runs: Map<string, SettledRun>;
  cache: RunCache<SettledRun>;
}

export function settledRunner(sampleRateHz: number, options: CompressorOptions = {}, label = "settled"): SettledRunner {
  const cache = openRunCache(`${label}-${sampleRateHz}`, parseRun);
  const runs = new Map<string, SettledRun>();
  return {
    runs,
    cache,
    run(config: Configuration, frequencyHz: number, levelDbv: number): SettledRun {
      const key = runKey(config, frequencyHz, levelDbv);
      const r = cache.getOrRun(key, () => settledRun({ bandsOn: BANDS_ON[config] }, frequencyHz, levelDbv, sampleRateHz, options));
      runs.set(key, r);
      return r;
    },
  };
}

function configOf(variant: string): Configuration {
  if (variant === "stock" || variant === "studio-trick") return variant;
  if (variant === "direct-path") return "all-off";
  throw new Error(`no configuration for variant ${variant}`);
}

function settledCell(id: string, run: SettledRun, acfx: number, fixtureValue: number, tolerance: number | null, above: boolean, note = ""): CellCheck {
  if (!run.settled) {
    return { id, acfx, fixture: fixtureValue, error: null, tolerance, aboveBandLimit: above,
      note: `acfx run unsettled at ${run.stopSeconds} s (relative change ${run.relativeChange.toExponential(2)}): a mismatch` };
  }
  return { id, acfx, fixture: fixtureValue, error: acfx - fixtureValue, tolerance, aboveBandLimit: above, note };
}

function booleans(s: FixtureSeries, name: string): boolean[] {
  return column(s, name).map((c, i) => {
    if (typeof c !== "boolean") throw new Error(`${s.label}: ${name}[${i}] must be a boolean`);
    return c;
  });
}

/** C3 gain (stock, studio trick, direct path) and boost (stock, studio trick, where boostValid). */
export function checkC3(runner: SettledRunner, bandLimitHz: number, onProgress: (done: number) => void = () => undefined): CurveCheck[] {
  const f = fixture("C3");
  const tol = plusMinus(f.tolerances[0], "C3");
  const gain: CellCheck[] = [];
  const boost: CellCheck[] = [];
  let done = 0;
  for (const s of f.series) {
    const hz = s.coordinates.frequencyHz;
    if (hz === undefined) throw new Error(`C3 series ${s.label} has no frequency`);
    const levels = numbers(s, "inputDbv");
    const gains = numbers(s, "gainDb");
    const config = configOf(s.variant);
    // The direct-path series carries no boost (its boost columns are null in the fixture).
    const boostValid = config === "all-off" ? [] : booleans(s, "boostValid");
    const boostCol = column(s, "boostDb");
    const above = hz > bandLimitHz;
    levels.forEach((level, i) => {
      const run = runner.run(config, hz, level);
      const allOff = runner.run("all-off", hz, level);
      const id = `${s.variant} ${hz} Hz ${level} dBV`;
      gain.push(settledCell(id, run, run.gainDb, gains[i] ?? NaN, tol, above, s.internalCorrectnessOnly ? "direct path: internal correctness" : ""));
      if (config !== "all-off") {
        const fb = boostCol[i];
        if (!boostValid[i] || typeof fb !== "number") {
          boost.push({ id, acfx: null, fixture: NaN, error: null, tolerance: null, aboveBandLimit: above, note: "fixture boost not valid: excluded" });
        } else {
          const b = c3Boost(runner.runs, config, hz, level);
          const cellRun = allOff.settled ? run : allOff;
          boost.push(settledCell(id, cellRun, b.boostDb, fb, tol, above));
        }
      }
      onProgress(++done);
    });
  }
  return [
    { curve: "C3", quantity: "static gain, pin 4 / pin 10", unit: "dB", cells: gain },
    { curve: "C3", quantity: "boost against the matched all-off run", unit: "dB", cells: boost },
  ];
}

/** C4 gain at level over the C1 grid: stock and studio trick judged, direct path reported. */
export function checkC4(runner: SettledRunner, bandLimitHz: number, onProgress: (done: number) => void = () => undefined): CurveCheck[] {
  const f = fixture("C4");
  const tol = plusMinus(f.tolerances[0], "C4");
  const cells: CellCheck[] = [];
  let done = 0;
  for (const s of f.series) {
    const level = s.coordinates.inputDbv;
    if (level === undefined) throw new Error(`C4 series ${s.label} has no level`);
    const config = configOf(s.variant);
    const judged = config !== "all-off";
    const hz = numbers(s, "hz");
    const gains = numbers(s, "gainDb");
    hz.forEach((h, i) => {
      const run = runner.run(config, h, level);
      cells.push(settledCell(`${s.variant} ${level} dBV ${h.toFixed(1)} Hz`, run, run.gainDb, gains[i] ?? NaN, judged ? tol : null,
        h > bandLimitHz, judged ? "" : "direct path: no C4 tolerance, reported"));
      onProgress(++done);
    });
  }
  return [{ curve: "C4", quantity: "gain at level, pin 4 / pin 10", unit: "dB", cells }];
}

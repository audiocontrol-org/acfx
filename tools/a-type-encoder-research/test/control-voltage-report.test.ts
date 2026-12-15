import { describe, expect, test } from "bun:test";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { detectorElementsOf } from "@/compressor-sim";
import { riseSectionLines, type RiseFields } from "@/control-voltage-report";
import type { Band } from "@/detector";
import { controlVoltageModelMeans, lineMeanMismatches } from "@/detector-stages-report";
import { baseVariantOf, DETECTOR_VARIANTS, ELEMENTS_PAIRS, REST_ONLY_CONTROLS, VARIANTS_BESIDE_BASES } from "@/detector-variants";

/** The six existing variants, in the committed reports' order. */
const EXISTING_IDS = [
  "block-model",
  "gain-corrected",
  "exponential-rectifier",
  "gain-corrected-exponential-rectifier",
  "exponential-all",
  "gain-corrected-exponential-all",
];
/** The twelve, each base followed by its counterpart (the elements plan, Task 11: "each after its base"). */
const TWELVE_IN_ORDER = EXISTING_IDS.flatMap((id) => [id, `${id}-with-elements`]);
/** The control-voltage comparison's levels and the four bands, written out. */
const LEVELS = [-45, -40, -30] as const;
const BAND_LIST: readonly Band[] = [1, 2, 3, 4];

const BASELINE: Record<Band, number> = { 1: 2.5, 2: 2.6, 3: 2.7, 4: 2.8 };

function fakeRow(band: Band, inputDbv: (typeof LEVELS)[number], modelRiseVolts: number): RiseFields {
  return {
    band, inputDbv, modelRiseVolts, circuitRiseVolts: 0.01, riseDifferenceVolts: modelRiseVolts - 0.01, riseRatio: null,
    riseRule: "absolute-1mV", riseGainEffectDb: 0, riseAgrees: true, excluded: null, nearBoundary: { rise: false },
  };
}

/** Rows for every variant in ids, every level and band, each with its own rise (so every model mean is distinct). */
function rowsFor(ids: readonly string[]): Map<string, RiseFields[]> {
  let k = 0;
  return new Map(ids.map((id) => [id, LEVELS.flatMap((level) => BAND_LIST.map((band) => fakeRow(band, level, (k += 1) * 1e-4)))]));
}

function rowsOfMap(m: ReadonlyMap<string, readonly RiseFields[]>): (id: string) => readonly RiseFields[] {
  return (id) => {
    const r = m.get(id);
    if (r === undefined) throw new Error(`no rows for ${id}`);
    return r;
  };
}

describe("control-voltage report under twelve variants", () => {
  test("the report order is each existing variant followed by its counterpart with the elements; no rest-only control", () => {
    expect(VARIANTS_BESIDE_BASES.map((v) => v.id)).toEqual(TWELVE_IN_ORDER);
    expect(ELEMENTS_PAIRS.map((p) => [p.base.id, p.withElements.id])).toEqual(EXISTING_IDS.map((id) => [id, `${id}-with-elements`]));
    expect(new Set(VARIANTS_BESIDE_BASES)).toEqual(new Set(DETECTOR_VARIANTS));
    for (const c of REST_ONLY_CONTROLS) expect(VARIANTS_BESIDE_BASES.some((v) => v.id === c.id)).toBe(false);
  });

  test("the variants the detector-stages script's (C) keys its line means by are the same twelve", () => {
    // As scripts/detector-stages-comparison.ts selects them: each base (no elements), then its counterpart
    // (elements "card", baseVariantOf = the base); the rest-only controls are printed but never keyed.
    const keyed = DETECTOR_VARIANTS.filter((v) => detectorElementsOf(v.options) === "none").flatMap((base) => [
      base.id,
      ...DETECTOR_VARIANTS.filter((v) => detectorElementsOf(v.options) === "card" && baseVariantOf(v.id).id === base.id).map((v) => v.id),
    ]);
    expect(new Set(keyed)).toEqual(new Set(TWELVE_IN_ORDER));
  });

  test("the (ii) section keys every variant, level and band as the stages script's line-mean check expects", () => {
    const rows = rowsFor(VARIANTS_BESIDE_BASES.map((v) => v.id));
    const lines = riseSectionLines(VARIANTS_BESIDE_BASES.map((v) => v.id), rowsOfMap(rows), (b) => BASELINE[b]);
    const printed = controlVoltageModelMeans(["header", "", ...lines, "(ii) Excluded cells"], "cv.txt");
    const expectedKeys = TWELVE_IN_ORDER.flatMap((id) => LEVELS.flatMap((level) => BAND_LIST.map((band) => `${id} ${level} ${band}`)));
    expect(expectedKeys.length).toBe(144);
    expect([...printed.keys()].sort()).toEqual([...expectedKeys].sort());
    // The stages script's run map: the same keys, its line mean (baselineControlV + rise) to 6 decimals.
    const run = new Map(TWELVE_IN_ORDER.flatMap((id) => (rows.get(id) ?? []).map((r) => [`${id} ${r.inputDbv} ${r.band}`, (BASELINE[r.band] + r.modelRiseVolts).toFixed(6)] as const)));
    expect(lineMeanMismatches(run, printed, "cv.txt")).toEqual([]);
    // A rest-only control keyed in (C) (decision 4(c), not approved) would fail the check.
    const withControl = new Map([...run, ["block-model-rest-only -45 1", "2.500000"]]);
    expect(() => lineMeanMismatches(withControl, printed, "cv.txt")).toThrow(/144 model means, this run has 145/);
  });

  test("a (ii) line's text: model mean is baselineControlV plus the rise, to 6 decimals", () => {
    const row: RiseFields = {
      band: 2, inputDbv: -40, modelRiseVolts: 0.0123456, circuitRiseVolts: 0.01, riseDifferenceVolts: 0.0023456, riseRatio: 1.23456,
      riseRule: "relative-10pct", riseGainEffectDb: -0.05, riseAgrees: false, excluded: null, nearBoundary: { rise: true },
    };
    const lines = riseSectionLines(["x"], () => [row], () => 2.5);
    expect(lines.slice(5)).toEqual([
      "  x:",
      "    -40 dBV band 2: model mean 2.512346 V; model rise 12.3456 mV; circuit rise 10.0000 mV; difference +2.3456 mV; ratio 1.2346; " +
        "rule relative-10pct; gain effect -0.0500 dB; (ii) does not agree [near the boundary]",
      "",
    ]);
    const excluded = riseSectionLines(["x"], () => [{ ...row, riseAgrees: null, excluded: "model not stable", nearBoundary: { rise: null } }], () => 2.5);
    expect(excluded[6]).toMatch(/; \(ii\) not scored \(excluded: model not stable\)$/);
  });

  test("the (ii) section's description is the committed report's, unchanged", () => {
    const committed = readFileSync(resolve(import.meta.dir, "../../../docs/a-type-encoder/research/data/control-voltage-comparison.txt"), "utf8").split("\n");
    const at = committed.findIndex((l) => l.startsWith("(ii) Rise, per variant"));
    expect(at).toBeGreaterThan(0);
    expect(riseSectionLines([], () => [], () => 0).slice(0, 5)).toEqual(committed.slice(at, at + 5));
  });

  test("rowsOf's error for a missing variant propagates", () => {
    expect(() => riseSectionLines(["missing"], rowsOfMap(new Map()), () => 0)).toThrow(/no rows for missing/);
  });
});

import { afterAll, describe, expect, test } from "bun:test";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { FIXTURE_DIR, GAIN_STAGE_DIR, column, loadFixture, type CurveId } from "@/fixtures";

const made: string[] = [];
/** A temporary directory, removed after the file's tests. */
function tempDir(): string {
  const dir = mkdtempSync(join(tmpdir(), "fx-"));
  made.push(dir);
  return dir;
}
afterAll(() => {
  for (const dir of made) rmSync(dir, { recursive: true, force: true });
});

const CURVES: readonly CurveId[] = ["C1", "C2", "C3", "C4", "C5", "C6"];

describe("fixtures", () => {
  test("loads all six vendored fixtures", () => {
    for (const curve of CURVES) {
      const f = loadFixture(join(FIXTURE_DIR, `${curve}.json`));
      expect(f.curve).toBe(curve);
      expect(f.series.length).toBeGreaterThan(0);
    }
  });

  test("keeps null cells", () => {
    const f = loadFixture(join(FIXTURE_DIR, "C6.json"));
    const s = f.series[0];
    if (s === undefined) throw new Error("C6 has no series");
    expect(column(s, "rawT10Seconds")[0]).toBeNull();
  });

  test("rejects a malformed fixture", () => {
    const raw: unknown = JSON.parse(readFileSync(join(FIXTURE_DIR, "C1.json"), "utf8"));
    if (typeof raw !== "object" || raw === null) throw new Error("bad C1");
    const copy = Object.fromEntries(Object.entries(raw).filter(([k]) => k !== "tolerances"));
    const p = join(tempDir(), "bad.json");
    writeFileSync(p, JSON.stringify(copy));
    expect(() => loadFixture(p)).toThrow(/tolerances/);
  });

  test("rejects an unknown column", () => {
    const f = loadFixture(join(FIXTURE_DIR, "C6.json"));
    const s = f.series[0];
    if (s === undefined) throw new Error("C6 has no series");
    expect(() => column(s, "nope")).toThrow(/nope/);
  });

  test("loads the vendored sweep", () => {
    const sweep = loadFixture(join(GAIN_STAGE_DIR, "gain-stage.json"));
    expect(sweep.curve).toBe("gain-stage");
    expect(sweep.tolerances).toEqual([]);
    expect(sweep.series.length).toBe(7);
    expect(sweep.provenance["validationClass"]).toBe("fitting data (not an acceptance curve)");
    const first = sweep.series[0];
    if (first === undefined) throw new Error("sweep has no series");
    expect(first.coordinates).toEqual({ band: 1, frequencyHz: 100 });
    expect(column(first, "settled")[0]).toBe(true);

    const range = loadFixture(join(GAIN_STAGE_DIR, "gain-stage-range.json"));
    expect(range.curve).toBe("gain-stage");
    expect(range.series.length).toBe(4);
    const stop = column(range.series[0] ?? first, "stopReason");
    expect(stop[0]).toBeNull();
    expect(stop[stop.length - 1]).toBe("target-attenuation");
  });

  test("refuses a gain-stage fixture with a missing required field", () => {
    const raw: unknown = JSON.parse(readFileSync(join(GAIN_STAGE_DIR, "gain-stage-range.json"), "utf8"));
    if (typeof raw !== "object" || raw === null) throw new Error("bad range fixture");
    const copy = Object.fromEntries(Object.entries(raw).filter(([k]) => k !== "series"));
    const p = join(tempDir(), "bad.json");
    writeFileSync(p, JSON.stringify(copy));
    expect(() => loadFixture(p)).toThrow(/series/);
  });

  test("refuses a gain-stage fixture without its validation class", () => {
    const raw: unknown = JSON.parse(readFileSync(join(GAIN_STAGE_DIR, "gain-stage.json"), "utf8"));
    if (typeof raw !== "object" || raw === null) throw new Error("bad sweep fixture");
    const prov: unknown = Object.fromEntries(Object.entries(raw)).provenance;
    if (typeof prov !== "object" || prov === null) throw new Error("no provenance");
    const stripped = Object.fromEntries(Object.entries(prov).filter(([k]) => k !== "validationClass"));
    const copy = { ...Object.fromEntries(Object.entries(raw)), provenance: stripped };
    const p = join(tempDir(), "bad.json");
    writeFileSync(p, JSON.stringify(copy));
    expect(() => loadFixture(p)).toThrow(/validationClass/);
  });
});

import { afterAll, describe, expect, test } from "bun:test";
import { createHash } from "node:crypto";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import {
  CONTROL_VOLTAGE_DIR,
  CONTROL_VOLTAGE_VALIDATION_CLASS,
  DETECTOR_STAGES_DIR,
  DETECTOR_STAGES_VALIDATION_CLASS,
  FIXTURE_DIR,
  GAIN_STAGE_DIR,
  column,
  loadFixture,
  type CurveId,
} from "@/fixtures";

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
  const CV_PATH = join(CONTROL_VOLTAGE_DIR, "control-voltage.json");

  function cvRecord(): Record<string, unknown> {
    const raw: unknown = JSON.parse(readFileSync(CV_PATH, "utf8"));
    if (typeof raw !== "object" || raw === null) throw new Error("bad control-voltage fixture");
    return Object.fromEntries(Object.entries(raw));
  }

  test("control-voltage fixture loads with the diagnostic class and four band series", () => {
    const f = loadFixture(CV_PATH);
    expect(f.curve).toBe("control-voltage");
    expect(f.tolerances).toEqual([]);
    expect(f.provenance["validationClass"]).toBe(CONTROL_VOLTAGE_VALIDATION_CLASS);
    expect(f.series.map((s) => s.coordinates)).toEqual([
      { band: 1, frequencyHz: 1000 },
      { band: 2, frequencyHz: 1000 },
      { band: 3, frequencyHz: 1000 },
      { band: 4, frequencyHz: 1000 },
    ]);
    const first = f.series[0];
    if (first === undefined) throw new Error("no series");
    expect(column(first, "run")).toEqual(["zero-signal", "driven", "driven", "driven"]);
    expect(column(first, "inputDbv")[0]).toBeNull();
    expect(column(first, "riseValid")[0]).toBeNull();
    expect(column(first, "riseValid")[1]).toBe(true);
    expect(column(first, "settled")[0]).toBe(true);
  });

  test("control-voltage with another class is refused", () => {
    const rec = cvRecord();
    const prov = rec["provenance"];
    if (typeof prov !== "object" || prov === null) throw new Error("no provenance");
    const copy = { ...rec, provenance: { ...Object.fromEntries(Object.entries(prov)), validationClass: "fitting data (not an acceptance curve)" } };
    const p = join(tempDir(), "bad.json");
    writeFileSync(p, JSON.stringify(copy));
    expect(() => loadFixture(p)).toThrow(/validationClass/);
  });

  test("control-voltage with tolerances is refused", () => {
    const tol = { quantity: "q", plusMinus: 1, unit: "dB", appliesTo: "x", status: "provisional", note: "n" };
    const p = join(tempDir(), "bad.json");
    writeFileSync(p, JSON.stringify({ ...cvRecord(), tolerances: [tol] }));
    expect(() => loadFixture(p)).toThrow(/tolerances/);
  });

  test("vendored control-voltage files match the sha256 in VENDORED.md", () => {
    const doc = readFileSync(join(CONTROL_VOLTAGE_DIR, "VENDORED.md"), "utf8");
    for (const name of ["control-voltage.json", "control-voltage.md"]) {
      const sha = createHash("sha256").update(readFileSync(join(CONTROL_VOLTAGE_DIR, name))).digest("hex");
      const row = doc.split("\n").find((l) => l.startsWith(`| ${name} |`));
      if (row === undefined) throw new Error(`VENDORED.md has no row for ${name}`);
      expect(row).toContain(sha);
    }
  });

  const DS_PATH = join(DETECTOR_STAGES_DIR, "detector-stages.json");

  function dsRecord(): Record<string, unknown> {
    const raw: unknown = JSON.parse(readFileSync(DS_PATH, "utf8"));
    if (typeof raw !== "object" || raw === null) throw new Error("bad detector-stages fixture");
    return Object.fromEntries(Object.entries(raw));
  }

  test("detector-stages fixture loads with the diagnostic class and four band series", () => {
    const f = loadFixture(DS_PATH);
    expect(f.curve).toBe("detector-stages");
    expect(f.tolerances).toEqual([]);
    expect(f.provenance["validationClass"]).toBe(DETECTOR_STAGES_VALIDATION_CLASS);
    expect(DETECTOR_STAGES_VALIDATION_CLASS).toBe("diagnostic (not fitting data, not an acceptance curve)");
    expect(f.series.map((s) => s.coordinates)).toEqual([
      { band: 1, frequencyHz: 1000 },
      { band: 2, frequencyHz: 1000 },
      { band: 3, frequencyHz: 1000 },
      { band: 4, frequencyHz: 1000 },
    ]);
    const second = f.series[1];
    if (second === undefined) throw new Error("no band 2 series");
    expect(column(second, "run")).toEqual(["zero-signal", "driven", "driven", "driven"]);
    expect(column(second, "inputDbv")).toEqual([null, -45, -40, -30]);
    expect(column(second, "rectifierRiseVolts")[0]).toBeNull();
    expect(column(second, "mixRms")[0]).toBeNull();
    const rise = column(second, "rectifierRiseVolts")[2];
    if (typeof rise !== "number") throw new Error("band 2 -40 dBV rectifier rise is not a number");
    expect(rise).toBeCloseTo(0.461899, 6);
  });

  test("detector-stages with another class is refused", () => {
    const rec = dsRecord();
    const prov = rec["provenance"];
    if (typeof prov !== "object" || prov === null) throw new Error("no provenance");
    const copy = { ...rec, provenance: { ...Object.fromEntries(Object.entries(prov)), validationClass: "fitting data (not an acceptance curve)" } };
    const p = join(tempDir(), "bad.json");
    writeFileSync(p, JSON.stringify(copy));
    expect(() => loadFixture(p)).toThrow(/validationClass/);
  });

  test("detector-stages with tolerances is refused", () => {
    const tol = { quantity: "q", plusMinus: 1, unit: "dB", appliesTo: "x", status: "provisional", note: "n" };
    const p = join(tempDir(), "bad.json");
    writeFileSync(p, JSON.stringify({ ...dsRecord(), tolerances: [tol] }));
    expect(() => loadFixture(p)).toThrow(/"tolerances" must be empty for a detector-stages fixture \(diagnostic\)/);
  });

  test("vendored detector-stages files match the sha256 in VENDORED.md", () => {
    const doc = readFileSync(join(DETECTOR_STAGES_DIR, "VENDORED.md"), "utf8");
    for (const name of ["detector-stages.json", "detector-stages-traces.json", "detector-stages.md"]) {
      const sha = createHash("sha256").update(readFileSync(join(DETECTOR_STAGES_DIR, name))).digest("hex");
      const row = doc.split("\n").find((l) => l.startsWith(`| ${name} |`));
      if (row === undefined) throw new Error(`VENDORED.md has no row for ${name}`);
      expect(row).toContain(sha);
    }
  });
});

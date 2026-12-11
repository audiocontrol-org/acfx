import { describe, expect, test } from "bun:test";
import { mkdtempSync, writeFileSync, readFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { FIXTURE_DIR, column, loadFixture, type CurveId } from "@/fixtures";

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
    const p = join(mkdtempSync(join(tmpdir(), "fx-")), "bad.json");
    writeFileSync(p, JSON.stringify(copy));
    expect(() => loadFixture(p)).toThrow(/tolerances/);
  });

  test("rejects an unknown column", () => {
    const f = loadFixture(join(FIXTURE_DIR, "C6.json"));
    const s = f.series[0];
    if (s === undefined) throw new Error("C6 has no series");
    expect(() => column(s, "nope")).toThrow(/nope/);
  });
});

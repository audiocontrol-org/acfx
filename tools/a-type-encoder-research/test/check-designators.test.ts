import { describe, expect, test } from "bun:test";
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import type { CardValuesFile } from "@/card-values";
import { findDesignators, missingDesignators } from "@/designators";

const FILE: CardValuesFile = {
  auditCommit: "a53fdee55c0750528b93aba15ee6fc7ce9d9c344",
  toleranceDefaults: { resistor: 0.05, capacitor: 0.2 },
  entries: [
    {
      designator: "R109",
      value: 11000,
      unit: "ohm",
      tolerance: 0.01,
      evidenceClass: "Documented",
      method: "printed",
      source: "test",
    },
  ],
  semiconductors: [{ designator: "Q530", type: "BC168", evidenceClass: "Documented", source: "test" }],
};

const SCRIPT = resolve(import.meta.dir, "../scripts/check-designators.ts");

describe("findDesignators", () => {
  test("finds concrete designators once each, sorted", () => {
    expect(findDesignators("R109 into Q530's base; R109 again, C540 and D531.")).toEqual([
      "C540",
      "D531",
      "Q530",
      "R109",
    ]);
  });

  test("does not flag generic notation or other tokens", () => {
    expect(findDesignators("Rn09, Dn00, Cn04, tp33, C2, C1-C6, R1000, SPF321, BC169C")).toEqual([]);
  });
});

describe("missingDesignators", () => {
  test("a text naming R999 reports R999", () => {
    expect(missingDesignators("The mix goes through R109 and R999.", FILE)).toEqual(["R999"]);
  });

  test("a designator found only among the semiconductors is accepted", () => {
    expect(missingDesignators("Q530 follows the line through R109.", FILE)).toEqual([]);
  });
});

describe("check-designators script", () => {
  test("exits 1 and names R999 for a file citing it", () => {
    const dir = mkdtempSync(join(tmpdir(), "check-designators-"));
    const doc = join(dir, "doc.md");
    writeFileSync(doc, "R109 and R999 and Rn09.\n");
    const run = spawnSync("bun", [SCRIPT, doc], { encoding: "utf8" });
    rmSync(dir, { recursive: true, force: true });
    expect(run.status).toBe(1);
    expect(run.stdout).toContain("R999");
    expect(run.stdout).not.toContain("R109");
  });

  test("exits 0 for a file whose designators all exist", () => {
    const dir = mkdtempSync(join(tmpdir(), "check-designators-"));
    const doc = join(dir, "doc.md");
    writeFileSync(doc, "R109, Q530, D531 and Rn09.\n");
    const run = spawnSync("bun", [SCRIPT, doc], { encoding: "utf8" });
    rmSync(dir, { recursive: true, force: true });
    expect(run.status).toBe(0);
  });
});

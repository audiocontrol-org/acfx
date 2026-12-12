import { afterAll, describe, expect, test } from "bun:test";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { checkoutDirty, checkoutHead } from "@/audit-git";
import { checkRevision, compareSemiconductors, compareValues } from "@/card-compare";
import { cardValue, loadCardValues, loadCardValuesFile, type CardValue } from "@/card-values";
import { parseSheetValue, parseTolerance } from "@/audit-source";

const values = loadCardValues();

function get(designator: string): CardValue {
  const v = values.get(designator);
  if (v === undefined) throw new Error(`missing ${designator}`);
  return v;
}

describe("card values", () => {
  test("R482 is 4750 ohm and Estimated", () => {
    const r = get("R482");
    expect(r.value).toBe(4750);
    expect(r.unit).toBe("ohm");
    expect(r.evidenceClass).toBe("Estimated");
  });

  test("C180 is 1e-8 F with tolerance 0.02", () => {
    const c = get("C180");
    expect(c.value).toBe(1e-8);
    expect(c.unit).toBe("F");
    expect(c.tolerance).toBe(0.02);
  });

  test("every band has Rn09 and Cn06", () => {
    expect(cardValue("R109")).toBe(11000);
    expect(cardValue("R209")).toBe(11300);
    expect(cardValue("R309")).toBe(8870);
    expect(cardValue("R409")).toBe(9530);
    expect(cardValue("C106")).toBe(2.2e-6);
    expect(cardValue("C206")).toBe(2.2e-6);
    expect(cardValue("C306")).toBe(1e-6);
    expect(cardValue("C406")).toBe(1e-6);
  });

  test("unknown designator throws", () => {
    expect(() => cardValue("R99999")).toThrow(/R99999/);
  });

  test("a fitted AOT value is Estimated with method fitted", () => {
    const r = get("R101");
    expect(r.evidenceClass).toBe("Estimated");
    expect(r.method).toBe("fitted");
    expect(r.value).toBe(83300);
    expect(get("SPF321_SHUNT.VTO").method).toBe("fitted");
    expect(get("SPF321_SHUNT.BETA").evidenceClass).toBe("Estimated");
  });

  test("covers the output stage, summation and Output 2 amplifier parts", () => {
    for (const d of ["R535", "R541", "R540", "R549", "C540", "C541", "R583", "R502", "SPF321.VTO"]) {
      expect(values.has(d)).toBe(true);
    }
    const semis = loadCardValuesFile().semiconductors.map((s) => s.designator);
    expect(semis).toContain("Q530");
    expect(semis).toContain("Q531");
    expect(semis).toContain("Q280");
  });

  test("sheet default tolerances are recorded explicitly, not null", () => {
    expect(get("R500").tolerance).toBe(0.05);
    expect(get("C500").tolerance).toBe(0.2);
  });
});

describe("value parsing", () => {
  test("parses printed strings into SI exactly", () => {
    expect(parseSheetValue("4.75K", "resistor")).toEqual({ value: 4750, unit: "ohm" });
    expect(parseSheetValue("2200pF", "capacitor")).toEqual({ value: 2.2e-9, unit: "F" });
    expect(parseSheetValue("0.047µF", "capacitor")).toEqual({ value: 4.7e-8, unit: "F" });
    expect(parseSheetValue("2.2M", "resistor")).toEqual({ value: 2.2e6, unit: "ohm" });
    expect(parseSheetValue("909", "resistor")).toEqual({ value: 909, unit: "ohm" });
    expect(parseSheetValue("8.16M", "resistor")).toEqual({ value: 8.16e6, unit: "ohm" });
  });

  test("rejects an unparseable print", () => {
    expect(() => parseSheetValue("4 75K", "resistor")).toThrow();
  });

  test("tolerance marks become fractions", () => {
    expect(parseTolerance("1%")).toBe(0.01);
    expect(parseTolerance("10%")).toBe(0.1);
  });
});

describe("verifier comparison", () => {
  const base: CardValue = {
    designator: "R1",
    value: 1000,
    unit: "ohm",
    tolerance: 0.05,
    evidenceClass: "Documented",
    method: "printed",
    source: "x",
  };
  const ours = new Map([["R1", base]]);

  test("an identical value produces no mismatch", () => {
    expect(compareValues(ours, new Map([["R1", { ...base }]]))).toEqual([]);
  });

  test("a changed value produces one mismatch line", () => {
    const lines = compareValues(ours, new Map([["R1", { ...base, value: 1001 }]]));
    expect(lines).toHaveLength(1);
    expect(lines[0]).toContain("R1");
    expect(lines[0]).toContain("value");
  });

  test("a changed tolerance or evidence class produces one mismatch line", () => {
    expect(compareValues(ours, new Map([["R1", { ...base, tolerance: 0.01 }]]))).toHaveLength(1);
    expect(compareValues(ours, new Map([["R1", { ...base, evidenceClass: "Estimated" }]]))).toHaveLength(1);
  });

  test("a designator audio-circuits lacks is a mismatch", () => {
    expect(compareValues(ours, new Map())).toHaveLength(1);
  });

  test("a changed semiconductor type is a mismatch", () => {
    const s = { designator: "Q1", type: "BC168", evidenceClass: "Documented" as const, source: "x" };
    expect(compareSemiconductors([s], [{ ...s, type: "BC169" }])).toHaveLength(1);
    expect(compareSemiconductors([s], [s])).toEqual([]);
  });
});

describe("revision check", () => {
  const commit = "a53fdee55c0750528b93aba15ee6fc7ce9d9c344";

  test("the audited HEAD with a clean tree is accepted", () => {
    expect(checkRevision(`${commit}\n`, "", commit)).toBeNull();
  });

  test("a HEAD other than auditCommit is refused", () => {
    expect(checkRevision("b".repeat(40), "", commit)).toContain("not the audited commit");
  });

  test("local changes under circuits/cat22 are refused", () => {
    expect(checkRevision(commit, " M circuits/cat22/sheet/compressors.ts\n", commit)).toContain("local changes");
  });
});

describe("revision check on a real checkout", () => {
  function run(dir: string, args: string[]): string {
    const r = spawnSync("git", ["-C", dir, ...args], { encoding: "utf8" });
    if (r.status !== 0) throw new Error(r.stderr);
    return r.stdout;
  }

  const made: string[] = [];
  afterAll(() => {
    for (const dir of made) rmSync(dir, { recursive: true, force: true });
  });

  function makeCheckout(): string {
    const dir = mkdtempSync(join(tmpdir(), "ac-"));
    made.push(dir);
    mkdirSync(join(dir, "circuits/cat22"), { recursive: true });
    mkdirSync(join(dir, "lib/sim/models"), { recursive: true });
    writeFileSync(join(dir, "circuits/cat22/a.ts"), "x\n");
    writeFileSync(join(dir, "lib/sim/models/SPF321.spice"), ".model SPF321 NJF(VTO=-3)\n");
    run(dir, ["init", "-q"]);
    run(dir, ["add", "."]);
    run(dir, ["-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "x"]);
    return dir;
  }

  test("a clean checkout is accepted", () => {
    const dir = makeCheckout();
    const head = checkoutHead(dir);
    expect(checkRevision(head, checkoutDirty(dir), head)).toBeNull();
  });

  test("local changes to the SPF321 model file are refused", () => {
    const dir = makeCheckout();
    const head = checkoutHead(dir);
    writeFileSync(join(dir, "lib/sim/models/SPF321.spice"), ".model SPF321 NJF(VTO=-4)\n");
    expect(checkRevision(head, checkoutDirty(dir), head)).toContain("local changes");
  });
});

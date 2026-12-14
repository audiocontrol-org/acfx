import { describe, expect, test } from "bun:test";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { NOT_DISCRIMINATING } from "@/detector-stages-comparison";
import { controlVoltageModelMeans, dbPercent, lineMeanMismatches, notDiscriminatingReason, operatorNotes, planSection } from "@/detector-stages-report";

const PLAN = resolve(import.meta.dir, "../../../docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md");

describe("detector-stages report formatting", () => {
  test("planSection quotes decision 4 from its heading up to decision 5, verbatim", () => {
    const planLines = readFileSync(PLAN, "utf8").split("\n");
    const d4 = planSection(planLines, "4. **Comparison rules.**", "5. **Documents.**", PLAN);
    const start = planLines.findIndex((l) => l.startsWith("4. **Comparison rules.**"));
    expect(d4[0]).toBe(planLines[start]);
    expect(d4.at(-1)).toBe("   - No variant is adopted, and no parameter is tuned, from any outcome. What follows is the operator's call.");
    expect(d4).toEqual(planLines.slice(start, start + d4.length));
  });

  test("planSection refuses a missing section, naming it", () => {
    expect(() => planSection(["a", "b"], "9. **Nothing.**", "10.", "plan.md")).toThrow(/9\. \*\*Nothing\.\*\*/);
    expect(() => planSection(["4. x", "b"], "4. x", "5.", "plan.md")).toThrow(/not found in plan\.md/);
  });

  test("operatorNotes takes each note from its marker to the end of its line", () => {
    expect(operatorNotes(["   - text **Operator, 2026-12-14:** the note.", "other"])).toEqual(["**Operator, 2026-12-14:** the note."]);
  });

  test("notDiscriminatingReason names the flat law, the small rise, or both, and refuses a discriminating row", () => {
    expect(notDiscriminatingReason(0, 0.002, 0.05)).toBe(`${NOT_DISCRIMINATING}: the gain law is flat over the row's own line-equivalent difference (+2.0000 mV gives +0.0000 dB)`);
    expect(notDiscriminatingReason(0.1, 0.002, 0.005)).toBe(`${NOT_DISCRIMINATING}: the card's rise 5.0000 mV is under 10 mV`);
    expect(notDiscriminatingReason(0, 0.002, 0.005)).toContain("; the card's rise");
    expect(() => notDiscriminatingReason(0.1, 0.002, 0.05)).toThrow(/meet the rule/);
  });

  test("dbPercent gives the gain ratio's change", () => {
    expect(dbPercent(20 * Math.log10(1.1))).toBe("+10.00 %");
    expect(dbPercent(0)).toBe("+0.00 %");
  });

  const CV = [
    "(i) Baseline",
    "",
    "(ii) Rise, per variant, band and level: description.",
    "     more description.",
    "  block-model:",
    "    -45 dBV band 1: model mean 2.983725 V; model rise 2.7426 mV; rest",
    "    -40 dBV band 2: model mean 3.477723 V; model rise 1 mV",
    "",
    "(ii) Excluded cells",
  ];

  test("controlVoltageModelMeans reads the (ii) section's model means by variant, level and band", () => {
    expect([...controlVoltageModelMeans(CV, "cv.txt")]).toEqual([["block-model -45 1", "2.983725"], ["block-model -40 2", "3.477723"]]);
  });

  test("the Step 2 check fails on a mismatched digit", () => {
    const cv = controlVoltageModelMeans(CV, "cv.txt");
    const ok = new Map([["block-model -45 1", "2.983725"], ["block-model -40 2", "3.477723"]]);
    expect(lineMeanMismatches(ok, cv, "cv.txt")).toEqual([]);
    const off = new Map([["block-model -45 1", "2.983725"], ["block-model -40 2", "3.477724"]]);
    expect(lineMeanMismatches(off, cv, "cv.txt")).toEqual([{ key: "block-model -40 2", run: "3.477724", printed: "3.477723" }]);
    expect(() => lineMeanMismatches(new Map([["block-model -45 1", "2.983725"]]), cv, "cv.txt")).toThrow(/2 model means, this run has 1/);
  });

  test("the Step 2 parser fails on an unexpected (ii) line and on a missing section", () => {
    const bad = [...CV.slice(0, 6), "    -40 dBV band 2: model mean 3.4777 V;", ...CV.slice(7)];
    expect(() => controlVoltageModelMeans(bad, "cv.txt")).toThrow(/unexpected line in \(ii\)/);
    expect(() => controlVoltageModelMeans(["nothing"], "cv.txt")).toThrow(/no "\(ii\) Rise, per variant" section/);
  });
});

import { describe, expect, test } from "bun:test";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { NOT_DISCRIMINATING } from "@/detector-stages-comparison";
import { dbPercent, notDiscriminatingReason, operatorNotes, planSection } from "@/detector-stages-report";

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
});

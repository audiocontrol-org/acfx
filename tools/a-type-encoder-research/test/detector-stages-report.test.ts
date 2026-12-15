import { describe, expect, test } from "bun:test";
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { DISCRETISATION_RATE_HZ, discretisationAt48k, synchronousAt48k, type DiscretisationError } from "@/detector-discretisation";
import { NOT_DISCRIMINATING, type IntegratorRow } from "@/detector-stages-comparison";
import type { ClosedLoopRiseRow, ClosedLoopTransferRow } from "@/detector-stages-closed-loop";
import type { AnodeBiasTested, ConfigRow, ElementsR3Row, LoadingEffect, RestDiagnosticRow, RestOnlyRow, RestOnlyStep } from "@/detector-stages-elements";
import {
  anodeBiasTestedLines,
  approvedSection,
  checkRulings,
  configCountLines,
  configRowLine,
  discretisationLines,
  elementsR3RatiosLine,
  elementsR3RowLine,
  loadingEffectLine,
  readingLine,
  remainingOmissionLines,
  restDiagnosticLines,
  restModelLines,
  restOnlyIntegratorLine,
  restOnlyRowLine,
  runScope,
} from "@/detector-stages-elements-report";
import { R2_CONFIG_HEADING, R2_READINGS, R3E_READINGS, type ScoredRow } from "@/detector-stages-rules";
import {
  controlVoltageModelMeans, countLines, dbPercent, lineMeanMismatches, notDiscriminatingReason, operatorNotes, planSection, transferKindLabel,
} from "@/detector-stages-report";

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

const ELEMENTS_PLAN = resolve(import.meta.dir, "../../../docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md");

function configRow(over: Partial<ConfigRow>): ConfigRow {
  const law = over.law ?? "pwl";
  const config = over.config ?? "two-diodes-bias-path";
  const form = over.form ?? "loaded";
  return {
    kind: "rectifier", band: 2, inputDbv: -40, law, config, form, heading: R2_CONFIG_HEADING(law, config, form), node: "tp67",
    modelRiseVolts: 0.1, cardRiseVolts: 0.08, differenceVolts: 0.02, differencePercent: 25, modelLastWindowChangeVolts: 0.0001,
    lineEquivalentVolts: 0.015, gainEffectDb: 0.3, rule: "relative-10pct", ruleRatio: 1.25, ruleAgrees: false,
    excluded: null, discriminating: true, agrees: false, nearBoundary: true, omissionNote: null, reading: R2_READINGS.supports, ...over,
  };
}

const FIGURES = "model rise 100.0000 mV; card rise 80.0000 mV; difference +20.0000 mV (+25.00 %); model last-window change +0.1000 mV; " +
  "line-equivalent +15.0000 mV; gain effect +0.3000 dB; rule (ii) relative-10pct, ratio 1.2500, outside (descriptive); ";

describe("the run scope", () => {
  test("no argument runs all twelve; the flag alone runs the six existing; anything else is refused by name", () => {
    expect(runScope([])).toBe("all");
    expect(runScope(["--existing-variants-only"])).toBe("existing-only");
    expect(() => runScope(["x", "--existing-variants-only"])).toThrow(/--existing-variants-only must be the only argument; found it at position 2/);
    expect(() => runScope(["--existing-variants-only", "x"])).toThrow(/unknown arguments: --existing-variants-only x/);
    expect(() => runScope(["--all"])).toThrow(/unknown arguments: --all/);
  });
});

describe("the quoted decisions", () => {
  test("a section still carrying the proposal marker is refused", () => {
    expect(() => approvedSection(["8. **R2 (proposal; awaiting the operator).**", "x"], "decision 8")).toThrow(/decision 8 still carries "\(proposal;" \(line 1/);
    expect(approvedSection(["a", "b"], "d")).toEqual(["a", "b"]);
  });

  test("decisions 4, 8-11 and 17 are found in the elements plan, approved, each opening with its approval", () => {
    const lines = readFileSync(ELEMENTS_PLAN, "utf8").split("\n");
    const d4 = approvedSection(planSection(lines, "4. **What the absolute rest solve", "5. **Qn09's cut-off", ELEMENTS_PLAN), "decision 4");
    const d8 = approvedSection(planSection(lines, "8. **R2 under the configurations", "12. **The C3 sensitivity", ELEMENTS_PLAN), "decisions 8-11");
    const d17 = approvedSection(planSection(lines, "17. **Counting duplicate R2 rows", "18. **Design §8", ELEMENTS_PLAN), "decision 17");
    expect(d4[0]).toContain("approved by the operator, 2026-12-14, at 8747245: option (b)");
    expect(d8.filter((l) => /^\d+\. \*\*/.test(l)).map((l) => l.slice(0, 3))).toEqual(["8. ", "9. ", "10.", "11."]);
    expect(d8.join("\n")).toContain("**Operator, 2026-12-15:** the base-current note goes on every isolated tp66 row");
    expect(d17[0]).toContain("option (a)");
    expect(() => checkRulings([...d4, ...d8, ...d17], "the elements plan")).not.toThrow();
  });

  test("checkRulings refuses a missing, an extra or a misplaced 2026-12-15 ruling, naming the decision", () => {
    const r = "**Operator, 2026-12-15:** x";
    const ok = ["4. **A.**", `   - ${r}`, "8. **B.**", `   - ${r}`, `     - ${r}`, "9. **C.**", `   - ${r}`, "10. **D.**", "11. **E.**", `    - ${r}`, "17. **F.**"];
    expect(() => checkRulings(ok, "plan")).not.toThrow();
    expect(() => checkRulings(ok.filter((_, i) => i !== 4), "plan")).toThrow(/decision 8 has 1, expected 2/);
    expect(() => checkRulings([...ok.slice(0, 8), `   - ${r}`, ...ok.slice(8)], "plan")).toThrow(/decision 10 has 1, expected 0/);
    expect(() => checkRulings([`   - ${r}`, ...ok], "plan")).toThrow(/a ruling before any decision heading/);
  });
});

describe("R2 under the configurations", () => {
  test("a configuration row: decision 4's figures, its agreement, near mark and reading", () => {
    expect(configRowLine(configRow({}))).toBe(`          tp67: ${FIGURES}does not agree [near the boundary]; reading: ${R2_READINGS.supports}`);
  });

  test("an isolated tp66 row carries the base-current note; a configuration-1 isolated row is marked already counted", () => {
    const r = configRow({ node: "tp66", config: "single-source", form: "isolated", omissionNote: { omission: "Qn09 base current", lineEquivalentVolts: -0.0015, gainEffectDb: -0.02 } });
    expect(configRowLine(r)).toBe(`          tp66: ${FIGURES}does not agree [near the boundary]; reading: ${R2_READINGS.supports}` +
      "; note: includes the Qn09 base-current omission (R3; Qn09 is absent in the isolated form): line-equivalent -1.5000 mV, gain effect -0.0200 dB" +
      "; [already counted in the parent R2 table (decision 17)]");
  });

  test("isolated tp66 rows in two-diodes and two-diodes-bias-path carry the base-current note too (operator, 2026-12-15)", () => {
    const note = { omission: "Qn09 base current" as const, lineEquivalentVolts: -0.0015, gainEffectDb: -0.02 };
    const text = "; note: includes the Qn09 base-current omission (R3; Qn09 is absent in the isolated form): line-equivalent -1.5000 mV, gain effect -0.0200 dB";
    expect(configRowLine(configRow({ node: "tp66", config: "two-diodes", form: "isolated", omissionNote: note })))
      .toBe(`          tp66: ${FIGURES}does not agree [near the boundary]; reading: ${R2_READINGS.supports}${text}`);
    expect(configRowLine(configRow({ node: "tp66", config: "two-diodes-bias-path", form: "isolated", omissionNote: note })))
      .toBe(`          tp66: ${FIGURES}does not agree [near the boundary]; reading: ${R2_READINGS.supports}${text}`);
  });

  test("an exponential configuration-2 row is marked as configuration 1's circuit; an excluded row shows only its exclusion", () => {
    const r = configRow({ law: "exponential-rectifier", config: "two-diodes", excluded: "trace seam", agrees: null, nearBoundary: null, reading: null });
    expect(configRowLine(r)).toBe(`          tp67: ${FIGURES}excluded: trace seam; [same circuit as configuration 1, not counted again (decision 17)]`);
    expect(readingLine(configRow({ law: "exponential-rectifier", config: "two-diodes", nearBoundary: false })))
      .toBe(`      -40 dBV band 2 tp67: ${R2_READINGS.supports} (gain effect +0.3000 dB); [same circuit as configuration 1, not counted again (decision 17)]`);
  });

  test("the tested anode-bias increment and the card-side estimate as the tp67 rise change it predicts, unscored", () => {
    const a: AnodeBiasTested = {
      band: 2, inputDbv: -40, law: "pwl", form: "loaded", incrementVolts: -0.002, lineEquivalentVolts: -0.0015, gainEffectDb: -0.05,
      estimateIncrementVolts: 0.0025, estimateAsRiseChangeVolts: -0.0025, estimateLineEquivalentVolts: -0.0019, estimateGainEffectDb: -0.2,
    };
    expect(anodeBiasTestedLines(a)).toEqual([
      "          anode-bias increment, tested (unscored, no reading; tp67: configuration 3's tp67 rise less configuration 2's, pwl, loaded): -2.0000 mV; " +
        "line-equivalent -1.5000 mV; gain effect -0.0500 dB beside the 0.25 dB screen",
      "          card-side estimate as the tp67 rise change it predicts (unscored): -2.5000 mV (the estimated drop increment +2.5000 mV, negated); " +
        "line-equivalent -1.9000 mV; gain effect -0.2000 dB beside the 0.25 dB screen [near the boundary]",
    ]);
  });

  test("the loading effect, unscored", () => {
    const e: LoadingEffect = { band: 2, inputDbv: -40, law: "pwl", config: "two-diodes", node: "tp66", differenceVolts: -0.0031, lineEquivalentVolts: -0.003, gainEffectDb: -0.4 };
    expect(loadingEffectLine(e)).toBe("          loading effect at tp66 (unscored, no reading; loaded less isolated, pwl, two-diodes): -3.1000 mV; " +
      "line-equivalent -3.0000 mV; gain effect -0.4000 dB beside the 0.25 dB screen");
  });

  test("the counts: per law, configuration and form, a duplicate group named instead of counted", () => {
    const rows = [
      configRow({ config: "single-source", form: "isolated" }),
      configRow({ config: "single-source", form: "isolated", node: "tp66" }),
      configRow({ config: "two-diodes", agrees: true }),
      configRow({ config: "two-diodes", node: "tp66", excluded: "model not stable", agrees: null }),
    ];
    expect(configCountLines(rows, "    ")).toEqual([
      "    the rectifier stage as modelled: pwl, single-source, isolated (2 rows): not counted: already counted in the parent R2 table (decision 17)",
      "    the rectifier stage as modelled: pwl, two-diodes, loaded:",
      "      rectifier-stage nodes (2 rows):",
      "        band 2: eligible 1, discriminating 1, not subject to the discriminating rule 0, agrees 1",
      "        total: eligible 1, discriminating 1, not subject to the discriminating rule 0, agrees 1",
      "      excluded: -40 dBV band 2 tp66: model not stable",
    ]);
  });
});

describe("R3 under the elements", () => {
  const r: ElementsR3Row = {
    kind: "elements", band: 2, inputDbv: -40, law: "exponential-all", node: "line",
    modelRiseVolts: 0.1, cardRiseVolts: 0.08, differenceVolts: 0.02, differencePercent: 25, modelLastWindowChangeVolts: 0.0001,
    lineEquivalentVolts: 0.015, gainEffectDb: 0.3, rule: "relative-10pct", ruleRatio: 1.25, ruleAgrees: false,
    excluded: null, discriminating: true, agrees: false, nearBoundary: true, reading: R3E_READINGS.supports,
    modelTp65OverTp66: 0.95, modelLineOverTp65: 0.98, cardTp65OverTp66: 0.9, cardLineOverTp65: 0.97,
  };

  test("a row, its descriptive ratios with the cut-off count, and its reading", () => {
    expect(elementsR3RowLine(r)).toBe(`      line: ${FIGURES}does not agree [near the boundary]; reading: ${R3E_READINGS.supports}`);
    expect(elementsR3RatiosLine(r, 12)).toBe("      descriptive only (not read): model tp65/tp66 0.950000, card 0.900000; model line/tp65 0.980000, card 0.970000; " +
      "Qn09 cut off in 12 of 128000 samples");
    expect(readingLine(r)).toBe(`      -40 dBV band 2 line: ${R3E_READINGS.supports} (gain effect +0.3000 dB [near the boundary])`);
  });
});

describe("the rest diagnostic", () => {
  test("the solved rest, the base's implied Qn09 rest beside the counterpart's, and the card's zero-signal means", () => {
    const d: RestDiagnosticRow = {
      band: 2, law: "pwl",
      volts: { anode1: 3.77, anode2: 3.771, tp67: 3.35, tp66: 3.3, tp65: 2.75, line: 2.7 },
      d0: 0.05, iE0: 19.3e-6, iB0: 120e-9, vbe0: 0.55, anodeDrops: { anode1: 0.03, anode2: 0.029 },
      currents: { rectifier1: 1e-6, rectifier2: 2e-6, pre: 0, attack: 0, release: 0, leak: 3e-6 },
      maxResidualA: 1.5e-15,
      base: { qn09RestCurrentA: 22.6e-6, cutOffMarginVolts: 0.81 },
      counterpart: { qn09RestCurrentA: 19.3e-6, cutOffMarginVolts: 0.58 },
      card: { zeroMeans: { rectifier: 3.4, preIntegrator: 3.39, follower: 2.8, control: 2.75 }, tp65LessLineVolts: 0.05, anodeBiasZeroSignalVolts: 0.0027234 },
    };
    expect(restDiagnosticLines(d)).toEqual([
      "  band 2, pwl: anode 1 3.770000 V, anode 2 3.771000 V, tp67 3.350000 V, tp66 3.300000 V, tp65 2.750000 V, line 2.700000 V",
      "    d0 50.0000 mV; I_E0 19.3000 uA; I_B0 120.000 nA; Vbe(I_E0) 550.0000 mV; anode drops 30.0000 mV, 29.0000 mV; largest KCL residual 1.50e-15 A",
      "    quiescent currents: rectifier 1 1.0000 uA, rectifier 2 2.0000 uA, pre-integrator pair 0.0000 uA, attack 0.0000 uA, release 0.0000 uA, leak 3.0000 uA",
      "    Qn09 rest current: base (implied, (baselineControlV − theveninEb)/rb, no leak) 22.6000 uA, counterpart (solved) 19.3000 uA; " +
        "cut-off margin (tp65's rest less theveninEb): base 810.0000 mV, counterpart 580.0000 mV",
      "    card zero-signal means: rectifier 3.400000 V, pre-integrator 3.390000 V, follower 2.800000 V, control 2.750000 V; card tp65 − line 50.0000 mV; " +
        "card-side anode-drop estimate at zero signal 2.7234 mV",
    ]);
    // The model columns alone (the sensitivity report's): the first four lines, without the card's.
    const { card, ...model } = d;
    expect(card.anodeBiasZeroSignalVolts).toBe(0.0027234);
    expect(restModelLines(model)).toEqual(restDiagnosticLines(d).slice(0, 4));
    expect(restModelLines(model).join("\n")).not.toContain("card");
  });
});

describe("the rest-only control (decision 4(b))", () => {
  const integrator = (law: IntegratorRow["law"], lineRiseVolts: number): IntegratorRow => ({
    band: 2, inputDbv: -40, law, lineRiseVolts, lineMinVolts: 0.09, lineMaxVolts: 0.11, lineRippleVolts: 0.02, line2kHzVolts: 0.001,
    lineLastWindowChangeVolts: 0.00002, lineStable: true, qn09CutOffSamples: 0, cardControlMinRiseVolts: 0, cardControlMaxRiseVolts: 0,
    cardControlRippleVolts: 0, cardControl1kHzVolts: 0, cardControl2kHzVolts: 0, seam: { seamStep: 0, periodicStep: 0, departure: 0, flagged: false }, seamFlag: null,
  });

  test("R3's integrator replay under the control, with the step from the base", () => {
    expect(restOnlyIntegratorLine(integrator("pwl", 0.1002), "exponential-rectifier", integrator("pwl", 0.1))).toBe(
      "      pwl, rest-only control (eb placed by the exponential-rectifier elements rest; unscored, no reading): line rise 100.2000 mV; " +
        "ripple min +90.0000 mV, max +110.0000 mV; last-window change +0.0200 mV; Qn09 cut off in 0 of 128000 samples; base to rest-only (the rest placement): line rise +0.2000 mV");
    expect(() => restOnlyIntegratorLine(integrator("exponential", 0.1), "pwl", integrator("pwl", 0.1))).toThrow(/control exponential band 2 -40 dBV beside base pwl/);
  });

  const step = (quantity: RestOnlyStep["quantity"], base: number, restOnly: number, counterpart: number): RestOnlyStep => ({
    band: 2, inputDbv: -40, quantity, base, restOnly, counterpart,
    baseToRestOnly: restOnly - base, restOnlyToCounterpart: counterpart - restOnly, baseToCounterpart: counterpart - base,
  });

  test("a rise row: figures and the step differences, with no near-the-boundary mark and no reading though its figures hold both", () => {
    const figures: ClosedLoopRiseRow = {
      variant: "block-model-rest-only", band: 2, inputDbv: -40, kind: "rise", quantity: "line rise", model: 0.1, card: 0.08, difference: 0.02,
      differencePercent: 25, lineEquivalentVolts: 0.02, gainEffectDb: 0.3, rule: "relative-10pct", ruleRatio: 1.25, ruleAgrees: false,
      excluded: null, discriminating: false, agrees: null, nearBoundary: true, reading: null,
    };
    const r: RestOnlyRow = { control: "block-model-rest-only", base: "block-model", figures, counted: false };
    const line = restOnlyRowLine(r, step("line rise", 0.099, 0.1, 0.104));
    expect(line).toBe("      line rise: model 100.0000 mV; card 80.0000 mV; difference +20.0000 mV; line-equivalent +20.0000 mV; gain effect +0.3000 dB; " +
      "unscored (rest-only control: no reading, not counted); base to rest-only (the rest placement) +1.0000 mV, rest-only to counterpart (the elements) +4.0000 mV, " +
      "base to counterpart +5.0000 mV");
    expect(line).not.toContain("near the boundary");
    expect(line).not.toContain(NOT_DISCRIMINATING);
  });

  test("a mix row is named \"Thevenin mix\", as the base rows are", () => {
    const figures: RestOnlyRow["figures"] = {
      variant: "block-model-rest-only", band: 2, inputDbv: -40, kind: "mix", quantity: "thevenin mix", modelDbv: -20, cardDbv: -20.5, differenceDb: 0.5,
      excluded: null, discriminating: null, agrees: null, nearBoundary: true, reading: null,
    };
    const r: RestOnlyRow = { control: "block-model-rest-only", base: "block-model", figures, counted: false };
    expect(restOnlyRowLine(r, step("thevenin mix", -20.1, -20, -19.9))).toBe("      Thevenin mix: model -20.0000 dBV; card -20.5000 dBV; difference +0.5000 dB; " +
      "unscored (rest-only control: no reading, not counted); base to rest-only (the rest placement) +0.1000 dB, rest-only to counterpart (the elements) +0.1000 dB, " +
      "base to counterpart +0.2000 dB");
  });

  test("a ratio row shows its exclusion; a step for another quantity is refused", () => {
    const figures: ClosedLoopTransferRow = {
      variant: "block-model-rest-only", band: 2, inputDbv: -40, kind: "transfer", quantity: "rectifier efficiency", model: 0.5, card: 0.4, difference: 0.1,
      differencePercent: 25, lineEquivalentVolts: 0.01, gainEffectDb: 0.1, cardRiseVolts: 0.08,
      excluded: "model not stable", discriminating: true, agrees: null, nearBoundary: null, reading: null,
    };
    const r: RestOnlyRow = { control: "block-model-rest-only", base: "block-model", figures, counted: false };
    expect(restOnlyRowLine(r, step("rectifier efficiency", 0.5, 0.5, 0.52))).toBe("      rectifier efficiency: model 0.500000; card 0.400000; difference +0.100000; " +
      "line-equivalent +10.0000 mV; gain effect +0.1000 dB; model not stable; unscored (rest-only control: no reading, not counted); " +
      "base to rest-only (the rest placement) +0.000000, rest-only to counterpart (the elements) +0.020000, base to counterpart +0.020000");
    expect(() => restOnlyRowLine(r, step("tp66/tp67", 1, 1, 1))).toThrow(/step band 2 -40 dBV tp66\/tp67 beside row band 2 -40 dBV rectifier efficiency/);
  });
});

describe("the (C) transfer kind's label", () => {
  test("the six existing variants keep \"the rectifier efficiency\"; under the elements the ratios are named", () => {
    expect(transferKindLabel(["rectifier efficiency", "rectifier efficiency"])).toBe("the rectifier efficiency");
    const elements = "the transfer quantities read in (C): rectifier efficiency, tp66/tp67, tp65/tp66, line/tp65 (the ratios read under the detector elements, decision 9 of the elements plan)";
    expect(transferKindLabel(["line/tp65", "rectifier efficiency", "tp66/tp67", "tp65/tp66"])).toBe(elements);
    expect(() => transferKindLabel(["tp67 rise"])).toThrow(/unknown transfer quantities tp67 rise/);
    const row = (quantity: string): ScoredRow & { quantity: string } => ({ kind: "transfer", band: 1, inputDbv: -30, excluded: null, discriminating: true, agrees: true, quantity });
    expect(countLines([row("rectifier efficiency")], () => "", "")[0]).toBe("the rectifier efficiency (1 rows):");
    expect(countLines(["rectifier efficiency", "tp66/tp67", "tp65/tp66", "line/tp65"].map(row), () => "", "")[0]).toBe(`${elements} (4 rows):`);
  });
});

describe("the remaining omissions and the numerical uncertainty", () => {
  test("every omission the plan lists is named, with VAF's order of size and why V_CE is not computed", () => {
    const text = remainingOmissionLines().join("\n");
    for (const name of ["source resistance", "Cn07", "RS", "RB, RE and RC", "VAF and VAR", "IKF and IKR", "ISC and NC", "BR and NR", "XTI, XTB and EG", "charge and", "+5.7%", "no Qn09 collector connection"]) {
      expect(text).toContain(name);
    }
  });

  test("the 48 kHz errors of both detectors, both quantities, and the 5 kHz statement", () => {
    const e: DiscretisationError = { law: "pwl", band: 2, peakVolts: 0.3, hz: 1000, elements: { line: 1.98e-5, windowMean: 2.0e-5 }, classic: { line: 5.07e-5, windowMean: 4.95e-5 } };
    const lines = discretisationLines([e]);
    expect(lines[3]).toBe("each |Q(h) − Q(h/32)| at h = 1/48000 s (reference 1536000 Hz); baselineControlV the band's gain law's; at 1000 Hz.");
    expect(lines[4]).toBe("  pwl band 2, 0.3 V peak, 1000 Hz: elements: line 1.98e-5 V, window mean 2.00e-5 V; classic: line 5.07e-5 V, window mean 4.95e-5 V");
    expect(lines[5]).toBe("  5000 Hz: 48000 Hz has no sample-synchronous window at 5000 Hz (48000 is not a multiple of 5000), so no 48000 Hz figure is given there; " +
      "the convergence test prints its 5 kHz errors on a 40, 80 and 160 kHz family (reference 1280 kHz).");
    expect(lines).toHaveLength(6);
  });
});

describe("the discretisation error's window", () => {
  test("only a frequency dividing 48 kHz has a synchronous window; 5 kHz is refused by name", () => {
    expect(DISCRETISATION_RATE_HZ).toBe(48000);
    expect(synchronousAt48k(1000)).toBe(true);
    expect(synchronousAt48k(5000)).toBe(false);
    expect(() => discretisationAt48k("pwl", 2, 0.3, 5000, 2.981)).toThrow(/5000 Hz has no sample-synchronous window at 48000 Hz/);
  });
});

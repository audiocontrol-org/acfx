import { describe, expect, test } from "bun:test";
import { existsSync, readFileSync } from "node:fs";
import { loadCardValuesFile } from "@/card-values";
import { loadGainLaws, lawFor } from "@/gain-law-file";
import {
  buildRow,
  classFor,
  PROVENANCE_DOC_PATH,
  renderProvenanceDoc,
  renderProvenanceTable,
  type ProvenanceRow,
} from "@/provenance";
import { provenanceRows } from "@/provenance-rows";

const card = loadCardValuesFile();
const rows = provenanceRows(card);

describe("provenance rows", () => {
  test("every row has a non-empty evidence class and source", () => {
    expect(rows.length).toBeGreaterThan(50);
    for (const row of rows) {
      expect(row.evidenceClass.length).toBeGreaterThan(0);
      expect(["Documented", "Derived", "Measured", "Simulated", "Estimated"]).toContain(row.evidenceClass);
      expect(row.source.trim().length).toBeGreaterThan(0);
      expect(row.obtained.trim().length).toBeGreaterThan(0);
      expect(row.value.trim().length).toBeGreaterThan(0);
      expect(row.unit.trim().length).toBeGreaterThan(0);
    }
  });

  test("row names are unique", () => {
    const names = rows.map((r) => `${r.group} | ${r.name}`);
    expect(new Set(names).size).toBe(names.length);
  });

  test("a fitted value is never classed Derived: every fit is Estimated and names the data it was fitted to", () => {
    const fits = rows.filter((r) => r.method === "fit");
    expect(fits.length).toBeGreaterThanOrEqual(13);
    for (const r of fits) {
      expect(r.evidenceClass).toBe("Estimated");
      expect(r.obtained).toContain("Fitted to");
    }
    const gainFits = fits.filter((r) => r.group === "Gain law");
    expect(gainFits.length).toBe(12);
    for (const r of gainFits) expect(r.obtained).toContain("gain-stage sweep");
    const rs = gainFits.filter((r) => r.name.includes("Rs"));
    expect(rs.length).toBe(4);
  });

  test("the gain-law rows carry the values of gain-law-fit.json", () => {
    const law = lawFor(loadGainLaws(), 1);
    const r0 = rows.find((r) => r.group === "Gain law" && r.name === "band 1: r0");
    expect(r0?.value).toBe(law.r0Ohm.toPrecision(6));
    const rs = rows.find((r) => r.group === "Gain law" && r.name === "band 1: Rs (series term)");
    expect(rs?.value).toBe(law.seriesOhm.toPrecision(6));
  });

  test("no row with an Estimated input is classed above Estimated", () => {
    const estimated = new Set(
      [...card.entries, ...card.semiconductors].filter((e) => e.evidenceClass === "Estimated").map((e) => e.designator),
    );
    for (const r of rows) {
      if (r.inputs.some((k) => estimated.has(k))) expect(r.evidenceClass).toBe("Estimated");
    }
  });

  test("Qn09's BC169 stand-in parameters each have one Estimated card-value row in the detector group", () => {
    for (const key of ["BC169.IS", "BC169.NF", "BC169.ISE", "BC169.NE"]) {
      const found = rows.filter((r) => r.inputs.length === 1 && r.inputs[0] === key);
      expect(found.length).toBe(1);
      const r = found[0];
      expect(r?.group).toBe("Detector, rectifier and integrator");
      expect(r?.method).toBe("card value");
      expect(r?.evidenceClass).toBe("Estimated");
      expect(r?.name).toContain("detector-elements variants only");
    }
  });
});

describe("classFor", () => {
  test("a formula over Documented values is Derived", () => {
    expect(classFor("formula", ["Documented", "Documented"])).toBe("Derived");
  });
  test("a formula with one Estimated input is Estimated", () => {
    expect(classFor("formula", ["Documented", "Estimated", "Simulated"])).toBe("Estimated");
  });
  test("a formula with a Simulated input and no Estimated one is Simulated", () => {
    expect(classFor("formula", ["Documented", "Simulated"])).toBe("Simulated");
  });
  test("a fit is Estimated whatever its inputs", () => {
    expect(classFor("fit", ["Documented"])).toBe("Estimated");
  });
  test("a card value keeps its own class and needs exactly one input", () => {
    expect(classFor("card value", ["Documented"])).toBe("Documented");
    expect(() => classFor("card value", ["Documented", "Documented"])).toThrow();
  });
});

describe("buildRow and rendering", () => {
  test("a row citing a key missing from card-values.json throws", () => {
    expect(() =>
      buildRow(
        {
          group: "Test",
          name: "x",
          value: "1",
          unit: "ohm",
          card: ["R999"],
          method: "card value",
          obtained: "printed",
          source: "test",
        },
        card,
      ),
    ).toThrow("R999");
  });

  test("rendering throws on a row with an empty source", () => {
    const bad: ProvenanceRow = {
      group: "Test",
      name: "x",
      value: "1",
      unit: "ohm",
      inputs: [],
      evidenceClass: "Derived",
      method: "formula",
      obtained: "a formula",
      source: " ",
    };
    expect(() => renderProvenanceTable([bad])).toThrow("source");
  });

  test("the committed provenance.md is the generator's output", () => {
    expect(existsSync(PROVENANCE_DOC_PATH)).toBe(true);
    expect(readFileSync(PROVENANCE_DOC_PATH, "utf8")).toBe(renderProvenanceDoc(rows, card.auditCommit));
  });
});

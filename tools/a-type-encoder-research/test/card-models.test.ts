import { describe, expect, test } from "bun:test";
import { modelLineParameter, parseSpiceNumber } from "@/audit-models";
import { AUDITED_PATHS } from "@/audit-source";
import { loadCardValues, type CardUnit, type CardValue } from "@/card-values";

const values = loadCardValues();

function get(designator: string): CardValue {
  const v = values.get(designator);
  if (v === undefined) throw new Error(`missing ${designator}`);
  return v;
}

describe("SPICE number parsing", () => {
  test("plain, exponent and scale-suffix forms parse exactly", () => {
    expect(parseSpiceNumber("4.352e-9")).toBe(4.352e-9);
    expect(parseSpiceNumber(".6458")).toBe(0.6458);
    expect(parseSpiceNumber("1.67E-4")).toBe(1.67e-4);
    expect(parseSpiceNumber("19.43u")).toBe(1.943e-5);
    expect(parseSpiceNumber("3p")).toBe(3e-12);
    expect(parseSpiceNumber("100")).toBe(100);
    expect(parseSpiceNumber("2.787u")).toBe(2.787e-6);
  });

  test("an unknown suffix throws instead of guessing", () => {
    expect(() => parseSpiceNumber("3x")).toThrow(/3x/);
    expect(() => parseSpiceNumber("1meg")).toThrow(/meg/);
  });

  test("a parameter is found case-insensitively and a missing one throws", () => {
    const line = ".model SFD108 D(Is=19.43u N=2.986 Rs=65.98 Isr=2.787u Nr=1.954)";
    expect(modelLineParameter(line, "IS", "f")).toBe(1.943e-5);
    expect(modelLineParameter(line, "ISR", "f")).toBe(2.787e-6);
    expect(modelLineParameter(line, "NR", "f")).toBe(1.954);
    expect(() => modelLineParameter(line, "BF", "f")).toThrow(/BF/);
  });

  test("a parameter matches its whole name, not a longer name it prefixes", () => {
    const line = ".model X NPN(ISE=5.0E-14 IS=1.8E-14 NE=1.46 NF=0.9955)";
    expect(modelLineParameter(line, "IS", "f")).toBe(1.8e-14);
    expect(modelLineParameter(line, "ISE", "f")).toBe(5.0e-14);
    expect(modelLineParameter(line, "NF", "f")).toBe(0.9955);
    expect(modelLineParameter(line, "NE", "f")).toBe(1.46);
    expect(() => modelLineParameter(line, "N", "f")).toThrow(/N/);
  });
});

describe("detector model parameters and rails in card values", () => {
  test("the 1N914 diode parameters are carried, Estimated, from its model file", () => {
    expect(get("1N914.IS").value).toBe(4.352e-9);
    expect(get("1N914.IS").unit).toBe("A");
    expect(get("1N914.N").value).toBe(1.906);
    expect(get("1N914.RS").value).toBe(0.6458);
    expect(get("1N914.RS").evidenceClass).toBe("Estimated");
    expect(get("1N914.IS").source).toBe("lib/sim/models/1N914.spice");
  });

  test("the SFD108 parameters include its recombination term", () => {
    expect(get("SFD108.IS").value).toBe(1.943e-5);
    expect(get("SFD108.N").value).toBe(2.986);
    expect(get("SFD108.RS").value).toBe(65.98);
    expect(get("SFD108.ISR").value).toBe(2.787e-6);
    expect(get("SFD108.NR").value).toBe(1.954);
  });

  test("BC169 forward beta is carried as an Estimated stand-in", () => {
    expect(get("BC169.BF").value).toBe(400);
    expect(get("BC169.BF").evidenceClass).toBe("Estimated");
  });

  const stand = (designator: string, value: number, unit: CardUnit): void => {
    const v = get(designator);
    expect(v.value).toBe(value);
    expect(v.unit).toBe(unit);
    expect(v.evidenceClass).toBe("Estimated");
    expect(v.method).toBe("derived");
    expect(v.source).toBe("lib/sim/models/BC169.spice");
  };

  test("BC169 saturation current is carried as an Estimated stand-in", () => {
    stand("BC169.IS", 1.8e-14, "A");
  });

  test("BC169 emission coefficient is carried as an Estimated stand-in", () => {
    stand("BC169.NF", 0.9955, "none");
  });

  test("BC169 base-emitter recombination saturation current is carried as an Estimated stand-in", () => {
    stand("BC169.ISE", 5e-14, "A");
  });

  test("BC169 base-emitter recombination emission coefficient is carried as an Estimated stand-in", () => {
    stand("BC169.NE", 1.46, "none");
  });

  test("BC168 forward beta (Q530, Q531) is carried as an Estimated stand-in", () => {
    expect(get("BC168.BF").value).toBe(400);
    expect(get("BC168.BF").evidenceClass).toBe("Estimated");
    expect(get("BC168.BF").source).toBe("lib/sim/models/BC168.spice");
  });

  test("the rails are Documented nominal labels", () => {
    expect(get("rail_18v").value).toBe(18);
    expect(get("rail_9v1").value).toBe(9.1);
    expect(get("rail_3v8").value).toBe(3.8);
    expect(get("rail_3v2").value).toBe(3.2);
    expect(get("rail_3v8").unit).toBe("V");
    expect(get("rail_3v8").evidenceClass).toBe("Documented");
  });

  test("the revision check covers every model file the reader reads", () => {
    for (const f of ["1N914", "SFD108", "BC168", "BC169", "SPF321"]) {
      expect(AUDITED_PATHS).toContain(`lib/sim/models/${f}.spice`);
    }
  });
});

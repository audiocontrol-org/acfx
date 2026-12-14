// Qn09's BC169 law (decision 2(b): the stand-in's recombination term included). Every expected
// value is written out here from the law's own equations, never taken from the module or the card.
import { describe, expect, test } from "bun:test";
import { cardValue } from "@/card-values";
import { THERMAL_VOLTAGE } from "@/diode";
import { qn09AtVbe, qn09Limit, qn09Model, qn09Vbe } from "@/qn09";

const VT = THERMAL_VOLTAGE;
const m = qn09Model();

/** The law written out: I_C, then I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T)), I_E = I_C + I_B. */
function lawAtVbe(vbe: number): { iC: number; iB: number; iE: number } {
  const iC = m.is * Math.expm1(vbe / (m.nf * VT));
  const iB = iC / m.bf + m.ise * Math.expm1(vbe / (m.ne * VT));
  return { iC, iB, iE: iC + iB };
}

/** The emitter current at collector current iC, from the law written out (Vbe from I_C in closed form). */
function iEAtIc(iC: number): number {
  const vbe = m.nf * VT * Math.log1p(iC / m.is);
  return iC + iC / m.bf + m.ise * Math.expm1(vbe / (m.ne * VT));
}

/** Log-spaced currents from lo to hi, n per decade. */
function decades(lo: number, hi: number, n: number): number[] {
  const out: number[] = [];
  const steps = Math.round(Math.log10(hi / lo) * n);
  for (let k = 0; k <= steps; k++) out.push(lo * 10 ** (k / n));
  return out;
}

describe("Qn09 on the BC169 stand-in's law", () => {
  test("qn09Model reads IS, NF, BF, ISE and NE from the card values", () => {
    expect(m.is).toBe(cardValue("BC169.IS"));
    expect(m.nf).toBe(cardValue("BC169.NF"));
    expect(m.bf).toBe(cardValue("BC169.BF"));
    expect(m.ise).toBe(cardValue("BC169.ISE"));
    expect(m.ne).toBe(cardValue("BC169.NE"));
  });

  test("Vbe increment in IC is exact: NF·V_T·ln((IS + I_C)/(IS + I_C0)), I_C0 = 20 µA, 1 nA to 1 mA", () => {
    const iC0 = 20e-6;
    const vbe0 = qn09Vbe(m, iEAtIc(iC0));
    const currents = decades(1e-9, 1e-3, 4);
    expect(currents.length).toBe(25);
    for (const iC of currents) {
      const expected = m.nf * VT * Math.log((m.is + iC) / (m.is + iC0));
      expect(Math.abs(qn09Vbe(m, iEAtIc(iC)) - vbe0 - expected)).toBeLessThan(1e-12);
    }
  });

  test("base current is IC/BF + ISE·expm1(Vbe/(NE·V_T)), and iE = iC + iB", () => {
    for (const vbe of [0.05, 0.2, 0.4, 0.55, 0.6, 0.65, 0.7]) {
      const p = qn09AtVbe(m, vbe);
      const want = lawAtVbe(vbe);
      expect(p.vbe).toBe(vbe);
      expect(p.active).toBe(true);
      expect(Math.abs(p.iC - want.iC)).toBeLessThanOrEqual(1e-14 * want.iC);
      expect(Math.abs(p.iB - want.iB)).toBeLessThanOrEqual(1e-14 * want.iB);
      expect(Math.abs(p.iE - (p.iC + p.iB))).toBeLessThanOrEqual(1e-15 * p.iE);
      expect(Math.abs(p.iE - want.iE)).toBeLessThanOrEqual(1e-14 * want.iE);
    }
  });

  test("qn09Vbe's bracket holds: the law's iE at the IS/NF/BF-only inverse is at least iE", () => {
    for (const iE of decades(1e-12, 1e-2, 2)) {
      const upper = m.nf * VT * Math.log1p(((m.bf / (m.bf + 1)) * iE) / m.is);
      expect(lawAtVbe(upper).iE).toBeGreaterThanOrEqual(iE);
    }
  });

  test("qn09Limit uses IS + ISE and min(NF, NE)", () => {
    const lim = qn09Limit(m);
    const nvt = Math.min(m.nf, m.ne) * VT;
    expect(lim.nvt).toBe(nvt);
    expect(lim.vcrit).toBe(nvt * Math.log(nvt / (Math.SQRT2 * (m.is + m.ise))));
  });

  test("at and below Vbe = 0 every current is 0 and active is false; the currents are continuous at 0", () => {
    for (const vbe of [0, -1e-12, -1e-3, -0.5, -5]) {
      const p = qn09AtVbe(m, vbe);
      expect([p.iC, p.iE, p.iB, p.gE, p.gB]).toEqual([0, 0, 0, 0, 0]);
      expect(p.active).toBe(false);
    }
    // Just above 0 the currents are their slope at 0⁺ times Vbe, written out from the law.
    const gE0 = m.is / (m.nf * VT) + m.is / (m.bf * m.nf * VT) + m.ise / (m.ne * VT);
    for (const vbe of [1e-15, 1e-12, 1e-9]) {
      const p = qn09AtVbe(m, vbe);
      expect(p.active).toBe(true);
      expect(p.iE).toBeGreaterThan(0);
      expect(Math.abs(p.iE - gE0 * vbe)).toBeLessThanOrEqual(1e-6 * gE0 * vbe);
    }
    expect(qn09Vbe(m, 0)).toBe(0);
  });

  test("qn09Vbe inverts qn09AtVbe within 1e-12 V, and refuses a negative current", () => {
    for (const vbe of [1e-6, 0.01, 0.1, 0.3, 0.5, 0.55, 0.6, 0.65, 0.7, 0.75]) {
      expect(Math.abs(qn09Vbe(m, qn09AtVbe(m, vbe).iE) - vbe)).toBeLessThan(1e-12);
    }
    expect(() => qn09Vbe(m, -1e-9)).toThrow(/-1e-9/);
  });

  test("gE and gB match central differences within 1e-6 relative", () => {
    for (const vbe of [0.1, 0.3, 0.5, 0.6, 0.7]) {
      const p = qn09AtVbe(m, vbe);
      const dv = 1e-6;
      const up = lawAtVbe(vbe + dv);
      const dn = lawAtVbe(vbe - dv);
      const gE = (up.iE - dn.iE) / (2 * dv);
      const gB = (up.iB - dn.iB) / (2 * dv);
      expect(Math.abs(p.gE - gE)).toBeLessThanOrEqual(1e-6 * gE);
      expect(Math.abs(p.gB - gB)).toBeLessThanOrEqual(1e-6 * gB);
    }
  });
});

import { describe, expect, test } from "bun:test";
import { add, complex, div, evaluate, mul, response, secondOrderParameters, sub, type Complex } from "@/analog";
import {
  band1,
  band2,
  band2Weights,
  band3,
  band4,
  inputLowPass,
  rcLadderLowPass,
  sallenKeyHighPass,
  sallenKeyLowPass,
} from "@/band-filters";
import { cardValue, loadCardValues } from "@/card-values";

function relClose(actual: number, expected: number, tol: number): void {
  expect(Math.abs(actual - expected) / Math.abs(expected)).toBeLessThan(tol);
}

function complexClose(a: Complex, b: Complex, tol: number): void {
  const d = sub(a, b);
  expect(Math.hypot(d.re, d.im) / Math.hypot(b.re, b.im)).toBeLessThan(tol);
}

const jw = (f: number): Complex => complex(0, 2 * Math.PI * f);
const admittanceC = (c: number, f: number): Complex => mul(jw(f), complex(c));

/** Solves the 2x2 complex system [[a, b], [c, d]]·x = r by Cramer's rule. */
function solve2(a: Complex, b: Complex, c: Complex, d: Complex, r0: Complex, r1: Complex): [Complex, Complex] {
  const det = sub(mul(a, d), mul(b, c));
  return [div(sub(mul(r0, d), mul(b, r1)), det), div(sub(mul(a, r1), mul(c, r0)), det)];
}

/**
 * Nodal solution of a unity-gain Sallen-Key with input 1: element za from the input to the
 * junction x, zb from x to the follower input y, zf from x to the output (= y), zg from y to
 * ground; each given as an admittance.
 */
function sallenKeyNodal(ya: Complex, yb: Complex, yf: Complex, yg: Complex): Complex {
  // Node x: ya(1 - x) = yb(x - y) + yf(x - y)  ->  (ya + yb + yf)x - (yb + yf)y = ya
  // Node y: yb(x - y) = yg·y                   ->  yb·x - (yb + yg)y = 0
  const one = complex(1);
  const [, y] = solve2(
    add(add(ya, yb), yf),
    mul(complex(-1), add(yb, yf)),
    yb,
    mul(complex(-1), add(yb, yg)),
    mul(ya, one),
    complex(0),
  );
  return y;
}

describe("Sallen-Key and ladder transfer functions", () => {
  test("Sallen-Key low-pass with R1=R2=10k, C1=20n, C2=10n has f0 = 1/(2π·10k·√(2e-16)) and Q = 0.7071", () => {
    const p = secondOrderParameters(sallenKeyLowPass(10e3, 10e3, 20e-9, 10e-9).den);
    relClose(p.f0Hz, 1 / (2 * Math.PI * 10e3 * Math.sqrt(2e-16)), 1e-9);
    relClose(p.q, Math.SQRT1_2, 1e-9);
  });

  test("low-pass formula agrees with a nodal solution of the circuit", () => {
    const [r1, r2, cf, cg] = [cardValue("R180"), cardValue("R181"), cardValue("C180"), cardValue("C181")];
    const tf = sallenKeyLowPass(r1, r2, cf, cg);
    for (const f of [20, 80, 300, 5000]) {
      const nodal = sallenKeyNodal(complex(1 / r1), complex(1 / r2), admittanceC(cf, f), admittanceC(cg, f));
      complexClose(response(tf, f), nodal, 1e-10);
    }
  });

  test("high-pass formula agrees with a nodal solution of the circuit", () => {
    const [ci, co, rf, rg] = [cardValue("C480"), cardValue("C481"), cardValue("R482"), cardValue("R480")];
    const tf = sallenKeyHighPass(ci, co, rf, rg);
    for (const f of [100, 3000, 9600, 20000]) {
      const nodal = sallenKeyNodal(admittanceC(ci, f), admittanceC(co, f), complex(1 / rf), complex(1 / rg));
      complexClose(response(tf, f), nodal, 1e-10);
    }
  });

  test("RC ladder formula agrees with a nodal solution", () => {
    const [r1, c1, r2, c2] = [cardValue("R506"), cardValue("C503"), cardValue("R507"), cardValue("C504")];
    const tf = rcLadderLowPass(r1, c1, r2, c2);
    for (const f of [1000, 50000, 200000]) {
      // Node 2 unloaded: v2 = v1 / (1 + jω r2 c2); node 1: (1 - v1)/r1 = jω c1 v1 + (v1 - v2)/r2.
      const k = div(complex(1), add(complex(1), mul(admittanceC(c2, f), complex(r2))));
      const g1 = add(add(complex(1 / r1), admittanceC(c1, f)), mul(complex(1 / r2), sub(complex(1), k)));
      const v1 = div(complex(1 / r1), g1);
      complexClose(response(tf, f), mul(v1, k), 1e-10);
    }
  });
});

describe("CAT22 blocks", () => {
  // The brief's expectation. With the card values band 1's Q is 0.7285 (above 1/√2), so the
  // response peaks slightly below f0 and reads +0.0145 dB at 20 Hz. The formula is confirmed
  // by the nodal solution above; the brief's 0.01 dB tolerance is reported to the operator.
  test.failing("band1 magnitude at 20 Hz is within 0.01 dB of 0", () => {
    expect(Math.abs(evaluate(band1(), 20).magnitudeDb)).toBeLessThan(0.01);
  });

  test("band1 magnitude at 20 Hz is +0.0145 dB (Q 0.7285 from R180, R181, C180, C181)", () => {
    const p = secondOrderParameters(band1().den);
    relClose(p.q, 0.72852, 1e-4);
    const x2 = (20 / p.f0Hz) ** 2;
    const expectedDb = -10 * Math.log10((1 - x2) ** 2 + x2 / (p.q * p.q));
    expect(Math.abs(evaluate(band1(), 20).magnitudeDb - expectedDb)).toBeLessThan(1e-9);
    expect(evaluate(band1(), 20).magnitudeDb).toBeCloseTo(0.01455, 4);
  });

  test("band3 and band4 are high-passes near 3.0 kHz and 9.6 kHz", () => {
    relClose(secondOrderParameters(band3().den).f0Hz, 2976.78, 1e-5);
    relClose(secondOrderParameters(band4().den).f0Hz, 9582.09, 1e-5);
    expect(evaluate(band4(), 20).magnitudeDb).toBeLessThan(-100);
  });

  test("band4's feedback resistor R482 is Estimated, and the model carries it", () => {
    const r482 = loadCardValues().get("R482");
    expect(r482?.evidenceClass).toBe("Estimated");
    const withOther = sallenKeyHighPass(cardValue("C480"), cardValue("C481"), 4000, cardValue("R480"));
    expect(band4().den).not.toEqual(withOther.den);
  });

  test("input low-pass is the ladder cascaded with the R510/R511/C505/C506 Sallen-Key", () => {
    const f = 10000;
    const ladder = rcLadderLowPass(cardValue("R506"), cardValue("C503"), cardValue("R507"), cardValue("C504"));
    const sk = sallenKeyLowPass(cardValue("R510"), cardValue("R511"), cardValue("C505"), cardValue("C506"));
    complexClose(response(inputLowPass(), f), mul(response(ladder, f), response(sk, f)), 1e-12);
    expect(Math.abs(evaluate(inputLowPass(), 20).magnitudeDb)).toBeLessThan(1e-4);
  });

  test("band2 weights are (R280/R282)·R287/(R287+R288) and (R280/R282)·R288/(R287+R288)", () => {
    const w = band2Weights();
    const g = cardValue("R280") / cardValue("R282");
    const sum = cardValue("R287") + cardValue("R288");
    relClose(w.band1, (g * cardValue("R287")) / sum, 1e-12);
    relClose(w.band3, (g * cardValue("R288")) / sum, 1e-12);
  });

  test("band2 equals 1 - w1·H1 - w3·H3 at every frequency", () => {
    const w = band2Weights();
    for (const f of [20, 200, 1000, 3000, 20000]) {
      const expected = sub(
        sub(complex(1), mul(complex(w.band1), response(band1(), f))),
        mul(complex(w.band3), response(band3(), f)),
      );
      complexClose(response(band2(), f), expected, 1e-9);
    }
  });

  test("band2 leaves a floor of 1 - w1 below band 1 and 1 - w3 above band 3", () => {
    const w = band2Weights();
    expect(Math.abs(response(band2(), 0.01).re - (1 - w.band1))).toBeLessThan(1e-6);
    expect(Math.abs(response(band2(), 1e7).re - (1 - w.band3))).toBeLessThan(1e-6);
  });
});

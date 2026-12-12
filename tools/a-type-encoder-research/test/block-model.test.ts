import { describe, expect, test } from "bun:test";
import { limiterKnee, limiterNetwork, limiterOutput, pairConductance } from "@/limiter";
import {
  BANDS,
  correctionWeight,
  idealRecordWeight,
  impliedLineLoad,
  output2Gain,
  recordPath,
  riseDb,
  type Band,
} from "@/summation";

const OFF12: readonly Band[] = [3, 4];

describe("correction sum", () => {
  test("resistive weights reproduce the audio-circuits lift check (0.28392, 0.51793, 5.22 dB)", () => {
    const stock = correctionWeight(3, BANDS, 0);
    const off = correctionWeight(3, OFF12, 0);
    expect(stock).toBeCloseTo(0.28392, 5);
    expect(off).toBeCloseTo(0.51793, 5);
    expect(riseDb(stock, off)).toBeCloseTo(5.221, 3);
  });

  test("an off band has no weight", () => {
    expect(() => correctionWeight(1, OFF12, 0)).toThrow();
  });

  test("the implied line load returns the ratio it was derived from", () => {
    const gl = impliedLineLoad(4, BANDS, 0.23393);
    expect(correctionWeight(4, BANDS, gl)).toBeCloseTo(0.23393, 10);
  });

  test("an impossible ratio throws", () => {
    expect(() => impliedLineLoad(3, BANDS, 1.2)).toThrow();
  });
});

describe("output sum", () => {
  test("the idealised record weight is R541/R542", () => {
    expect(idealRecordWeight()).toBeCloseTo(10000 / 6810, 10);
  });

  test("the record weight with re and alpha lies below the idealised one", () => {
    const rp = recordPath(1.174);
    expect(rp.weightAtSum).toBeLessThan(idealRecordWeight());
    expect(rp.weightAtSum).toBeGreaterThan(1.3);
  });

  test("Output 2 gain is 1 + R548/R547", () => {
    expect(output2Gain()).toBeCloseTo(1 + 2210 / 3240, 10);
  });

  test("a non-conducting Q540 throws", () => {
    expect(() => recordPath(0)).toThrow();
  });
});

describe("limiter", () => {
  test("small signals pass with gain close to 1 against the Thevenin voltage", () => {
    const net = limiterNetwork(2);
    const v = 0.05;
    expect(limiterOutput(2, v) / (v * net.divider)).toBeGreaterThan(0.995);
  });

  test("the clipper is odd-symmetric", () => {
    expect(limiterOutput(3, -1.2)).toBeCloseTo(-limiterOutput(3, 1.2), 9);
  });

  test("at the knee the pair conductance equals 1/Rth", () => {
    const net = limiterNetwork(1);
    const knee = limiterKnee(1);
    expect(pairConductance(knee.nodeVolts) * net.rthOhm).toBeCloseTo(1, 4);
    expect(limiterOutput(1, knee.ampVolts)).toBeCloseTo(knee.nodeVolts, 6);
  });

  test("the output stays below one diode drop for large drive", () => {
    expect(limiterOutput(4, 10)).toBeLessThan(0.7);
  });
});

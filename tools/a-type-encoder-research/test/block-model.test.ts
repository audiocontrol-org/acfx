import { describe, expect, test } from "bun:test";
import { abs, arg, complex } from "@/analog";
import { additionBias, additionTransfer } from "@/addition-stage";
import { limiterKnee, limiterNetwork, limiterOutput, pairConductance } from "@/limiter";
import { GND, NodalNetwork } from "@/nodal";
import { idealRecordWeight, output2Gain, recordPath } from "@/output-sum";
import { BANDS, correctionWeight, correctionWeightAt, impliedLineLoad, riseDb, type Band } from "@/summation";

const OFF12: readonly Band[] = [3, 4];
// audio-circuits transcription-simulated.md, "Lift at the full summing node", operating point.
const OP = { tp59Volts: 6.173, tp60Volts: 3.807, tp58Volts: 3.82 };
const C530 = 1.5e-9;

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
    expect(() => correctionWeightAt(2, OFF12, 0, C530, 1000)).toThrow();
  });

  test("the implied resistive line load returns the ratio it was derived from", () => {
    const gl = impliedLineLoad(4, BANDS, 0.23393);
    expect(correctionWeight(4, BANDS, gl)).toBeCloseTo(0.23393, 10);
  });

  test("the implied load with C530 returns the ratio it was derived from, at that frequency", () => {
    const gl = impliedLineLoad(3, BANDS, 0.25133, C530, 1000);
    expect(abs(correctionWeightAt(3, BANDS, gl, C530, 1000))).toBeCloseTo(0.25133, 10);
  });

  test("an impossible ratio throws", () => {
    expect(() => impliedLineLoad(3, BANDS, 1.2)).toThrow();
  });
});

describe("output sum", () => {
  test("the idealised record weight is R541/R542", () => {
    expect(idealRecordWeight()).toBeCloseTo(10000 / 6810, 10);
  });

  test("Q540's unbypassed base adds (R540 || R545)/(BF + 1) to re", () => {
    const rp = recordPath(1.174);
    expect(rp.baseResistanceOhm).toBeCloseTo((47000 * 10000) / 57000, 6);
    expect(rp.emitterInputOhm - rp.reOhm).toBeCloseTo(rp.baseResistanceOhm / 401, 9);
  });

  test("the record weight at the sum is pinned at 1.37461", () => {
    expect(recordPath(1.174).weightAtSum).toBeCloseTo(1.37461, 5);
  });

  test("Output 2 gain is 1 + R548/R547", () => {
    expect(output2Gain()).toBeCloseTo(1 + 2210 / 3240, 10);
  });

  test("a non-conducting Q540 throws", () => {
    expect(() => recordPath(0)).toThrow();
  });
});

describe("nodal solver", () => {
  test("a resistive divider and a VCCS give the hand result", () => {
    const v = new NodalNetwork("in").conductance("in", "mid", 1 / 1000).conductance("mid", GND, 1 / 3000).solve();
    expect(abs(v.get("mid") ?? complex(Number.NaN))).toBeCloseTo(0.75, 12);
    // gm·v(in) out of node "out" through 1 kohm to ground: v(out) = -gm·R.
    const w = new NodalNetwork("in").vccs("out", GND, "in", 0.01).conductance("out", GND, 1 / 1000).solve();
    expect(w.get("out")?.re).toBeCloseTo(-10, 12);
  });

  test("an RC low-pass has -45 deg at its corner", () => {
    const r = 1000;
    const c = 1e-6;
    const f = 1 / (2 * Math.PI * r * c);
    const v = new NodalNetwork("in")
      .conductance("in", "out", 1 / r)
      .admittance("out", GND, complex(0, 2 * Math.PI * f * c))
      .solve();
    const out = v.get("out");
    if (out === undefined) throw new Error("no out node");
    expect((arg(out) * 180) / Math.PI).toBeCloseTo(-45, 9);
  });
});

describe("addition stage", () => {
  test("the bias solve satisfies KCL at Q531's base", () => {
    const b = additionBias(OP);
    const inflow = (6.173 - b.q531BaseVolts) / 10000 + (3.807 - b.q531BaseVolts) / 15000;
    const outflow = b.q531BaseVolts / 909 + b.q531CollectorCurrentA / 400;
    expect(inflow).toBeCloseTo(outflow, 12);
    expect(b.q531BaseVolts).toBeCloseTo(0.67957, 5);
  });

  test("common line to pin 8 in record mode is pinned at 0.97119, +0.047 deg, at 1 kHz", () => {
    const t = additionTransfer(OP, 1.174, 1000);
    expect(abs(t.pin8)).toBeCloseTo(0.97119, 5);
    expect((arg(t.pin8) * 180) / Math.PI).toBeCloseTo(0.047, 3);
  });

  test("at the original fit's operating point pin 8 / line is within 0.1% of the Simulated 1.4450/1.4867", () => {
    const t = additionTransfer({ tp59Volts: 6.756, tp60Volts: 2.993, tp58Volts: 3.012 }, 1.174, 1000);
    expect(abs(t.pin8)).toBeCloseTo(0.9724, 4);
    expect(Math.abs(abs(t.pin8) / (1.445 / 1.4867) - 1)).toBeLessThan(0.001);
  });

  test("the correction branch at the sum is pin 8 times the in-band record weight, mid-band", () => {
    const t = additionTransfer(OP, 1.174, 10000);
    expect(abs(t.atSum)).toBeCloseTo(abs(t.pin8) * recordPath(1.174).weightAtSum, 4);
  });

  test("the coupling capacitors lead the phase at 20 Hz", () => {
    const t = additionTransfer(OP, 1.174, 20);
    expect(arg(t.atSum)).toBeGreaterThan(arg(t.pin8));
    expect(arg(t.pin8)).toBeGreaterThan(0);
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

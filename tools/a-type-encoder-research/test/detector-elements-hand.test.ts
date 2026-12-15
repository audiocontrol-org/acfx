// The detector elements' step against small networks solved by hand in the test (the elements
// plan, Task 6; design §8 risk 7): the leak divider and its τ, the follower with its base current
// at a fixed drive, Rn36's drop from Qn09's base current, the cut-off network's decay, the
// two-anode rectifier with its bias path in the periodic steady state, and the drive's coupling to
// each anode through its own capacitor. Each expectation comes from the circuit equations written
// out here (resistors and rails from cardValue, PWL thresholds from the base model's
// detectorCircuit, junction laws from the base model's DiodePair, Qn09's law written out), never
// from the module and never from the card.
import { describe, expect, test } from "bun:test";
import { cardValue } from "@/card-values";
import type { DiodeLaw } from "@/compressor-sim";
import { CARD_ELEMENTS, type ElementsTopology } from "@/detector-elements-circuit";
import type { ElementsResult } from "@/detector-elements-step";
import { diodePair, singleDiode } from "@/detector-exp-network";
import { THERMAL_VOLTAGE } from "@/diode";
import { H, LAWS, baseline } from "./detector-elements-helpers";
import { TP66_DRIVEN, absolute, bench, num, ramp, run, splitter, tp66 } from "./detector-elements-step-helpers";
import { bisect, handRest, handValues, qn09Hand, type HandValues } from "./detector-rest-hand";

const BAND = 2;
const V = handValues(BAND, baseline(BAND));
const C06 = cardValue(`C${BAND}06`);
const C09 = cardValue(`C${BAND}09`);
const PRE = diodePair("1N914", "1N914");
const ATTACK = diodePair("1N914", "SFD108");
const RELEASE = singleDiode("1N914");
const QN = { is: cardValue("BC169.IS"), nf: cardValue("BC169.NF"), bf: cardValue("BC169.BF"), ise: cardValue("BC169.ISE"), ne: cardValue("BC169.NE") };
const PWL_INTEGRATOR_LAWS: readonly DiodeLaw[] = ["pwl", "exponential-rectifier"];
/**
 * The steady-state tests settle at h = 1 ms. The trapezoidal step's fixed point is the DC point at
 * any h, but its approach stalls where a step's change, (h/τ)·error, drops below half an ulp of
 * the line (about 4.4e-16 V): at h = 1/48000 that floor is an error of about ulp·τ/h ≈ 2e-12 V,
 * above the 1e-12 V tolerance; at 1 ms (τ/h ≈ 100) it is about 5e-14 V.
 */
const SETTLE_H = 1e-3;

/** dI_E/dVbe of the BC169 law with its recombination term (decision 2(b)), written out. */
function gE(vbe: number): number {
  const nfvt = QN.nf * THERMAL_VOLTAGE;
  const nevt = QN.ne * THERMAL_VOLTAGE;
  return (QN.is / nfvt) * Math.exp(vbe / nfvt) * (1 + 1 / QN.bf) + (QN.ise / nevt) * Math.exp(vbe / nevt);
}

const parallel = (a: number, b: number): number => (a * b) / (a + b);

interface FollowerDc {
  t: number;
  l: number;
  vbe: number;
  iE: number;
  iB: number;
}

/**
 * The follower's DC point at an imposed absolute tp66 q, every capacitor open: KCL at tp65,
 * I_E(q − T) = (T − Eb)/rb + L(T)/leak, bisected in T, with the line L(T) the divider
 * T·leak/(leak + Rn40) under the PWL integrator (its diodes off, which the callers assert) or,
 * under exponential-all, L/leak = (T − L)/Rn40 + I_attack(T − L) − I_release(L − T), bisected in L.
 */
function followerDc(v: HandValues, law: DiodeLaw, q: number): FollowerDc {
  const lineOf = (t: number): number =>
    law !== "exponential-all" ? (t * v.leak) / (v.leak + v.r40) : bisect((l) => l / v.leak - (t - l) / v.r40 - ATTACK.current(t - l) + RELEASE.current(l - t), 0, t, "the line");
  const t = bisect((x) => (x - v.eb) / v.rb + lineOf(x) / v.leak - qn09Hand(q - x).iE, q - 0.8, q, "tp65");
  const qn = qn09Hand(q - t);
  return { t, l: lineOf(t), vbe: q - t, iE: qn.iE, iB: qn.iB };
}

/** τ of the line with the follower active at Vbe: Cn06 against (Rn40 + rb ∥ 1/g_E) ∥ leak. */
function activeTau(vbe: number): number {
  return C06 * parallel(V.r40 + parallel(V.rb, 1 / gE(vbe)), V.leak);
}

/** The last result of a run. */
function last(b: ReturnType<typeof bench>, samples: number, drive: (n: number) => ReturnType<typeof tp66>, h: number = H): ElementsResult {
  const out: { r: ElementsResult | null } = { r: null };
  run(b, samples, drive, (n, r) => {
    if (n === samples) out.r = r;
  }, h);
  if (out.r === null) throw new Error("test: no last result");
  return out.r;
}

describe("the detector elements' step against hand-solved networks", () => {
  test("the leak divider: tp66 held 1 mV above rest, after 30 τ (settled at 1 ms steps)", () => {
    const b = bench("pwl", TP66_DRIVEN);
    const q0 = b.rest.volts.tp66;
    const dc0 = followerDc(V, "pwl", q0);
    const dc1 = followerDc(V, "pwl", q0 + 1e-3);
    // The module's rest is the hand DC point at the same tp66.
    expect(Math.abs(num(b.rest.volts.tp65, "tp65") - dc0.t)).toBeLessThan(1e-12);
    const samples = Math.ceil((30 * activeTau(dc0.vbe)) / SETTLE_H);
    const r = last(b, samples, () => tp66(1e-3), SETTLE_H);
    const dT = num(r.tp65, "tp65");
    const dL = num(r.line, "line");
    // Premise: no integrator diode conducts.
    expect(num(b.rest.d0, "d0") + dT - dL).toBeLessThan(V.attackThreshold);
    expect(Math.abs(dL - (dT * V.leak) / (V.leak + V.r40))).toBeLessThan(1e-12);
    expect(Math.abs(dT - (1e-3 - (dc1.vbe - dc0.vbe)))).toBeLessThan(1e-12);
    expect(Math.abs(num(r.iE, "iE") - dc1.iE)).toBeLessThan(1e-15);
  }, 60_000);

  test("the leak's τ: tp66 held 10 µV above rest, the first 200 samples of the line against the linearised network", () => {
    const b = bench("pwl", TP66_DRIVEN);
    const dc0 = followerDc(V, "pwl", b.rest.volts.tp66);
    // Linearised at rest: tp65 is the follower's g_E from tp66, 1/rb to ground and 1/Rn40 to the
    // line; the line is 1/Rn40 to tp65, 1/leak to ground and Cn06. tp65 carries no capacitor, so
    // Cn06's current is a·ΔQ − β·ΔL. The 1e-4 relative tolerance covers the linearisation: the
    // junction moves by about 0.6 µV, and the law's curvature over that is about
    // 0.6 µV/(2·NF·V_T) ≈ 1.2e-5 relative.
    const g = gE(dc0.vbe);
    const G = g + 1 / V.rb + 1 / V.r40;
    const a = g / (G * V.r40);
    const beta = 1 / V.r40 + 1 / V.leak - 1 / (V.r40 * V.r40 * G);
    const k = H / (2 * C06);
    const dq = 1e-5;
    let l = 0;
    let i = 0;
    let checked = 0;
    run(b, 200, () => tp66(dq), (_n, r) => {
      l = (l + k * (i + a * dq)) / (1 + k * beta);
      i = a * dq - beta * l;
      const got = num(r.line, "line");
      expect(Math.abs(got - l)).toBeLessThanOrEqual(1e-4 * Math.abs(l));
      checked++;
    });
    expect(checked).toBe(200);
    expect(l).toBeGreaterThan(0);
  });

  test("the follower with base current at fixed drive: tp66 held at three absolute values, in the steady state (settled at 1 ms steps)", () => {
    for (const law of LAWS) {
      const b = bench(law, TP66_DRIVEN);
      const q0 = b.rest.volts.tp66;
      for (const dq of [-0.3, 0.1, 0.4]) {
        const dc = followerDc(V, law, q0 + dq);
        if (law !== "exponential-all") {
          expect(dc.t - dc.l).toBeLessThan(V.attackThreshold);
          expect(dc.l - dc.t).toBeLessThan(V.releaseThreshold);
        }
        const samples = Math.ceil((30 * activeTau(dc.vbe)) / SETTLE_H);
        const r = last(b, samples, () => tp66(dq), SETTLE_H);
        expect(Math.abs(absolute(b.rest, r, "tp65") - dc.t)).toBeLessThan(1e-12);
        expect(Math.abs(absolute(b.rest, r, "line") - dc.l)).toBeLessThan(1e-12);
        expect(Math.abs(num(r.iE, "iE") - dc.iE)).toBeLessThan(1e-15);
        expect(Math.abs(num(r.iB, "iB") - dc.iB)).toBeLessThan(1e-15);
        expect(dc.iB).toBeGreaterThan(0);
      }
    }
  }, 120_000);

  test("tp66 carries Qn09's base current through Rn36 (zero splitter drive, at rest)", () => {
    for (const law of LAWS) {
      const b = bench(law, CARD_ELEMENTS);
      const r = last(b, 10, () => splitter(0));
      const drop = absolute(b.rest, r, "tp67") - absolute(b.rest, r, "tp66");
      // The hand rest (detector-rest-hand.ts, nested bisection) gives I_B0 independently.
      const hand = handRest(BAND, law, baseline(BAND));
      expect(hand.iB).toBeGreaterThan(0);
      expect(Math.abs(num(r.iB, "iB") - hand.iB)).toBeLessThan(1e-15);
      if (law !== "exponential-all") {
        // Dn04-Dn05 PWL and off.
        expect(drop).toBeLessThan(V.preThreshold);
        expect(Math.abs(drop - V.r36 * hand.iB)).toBeLessThan(1e-12);
      } else {
        // Dn04-Dn05 in parallel with Rn36: V/Rn36 + I_pair(V) = I_B0.
        const want = bisect((x) => x / V.r36 + PRE.current(x) - hand.iB, 0, V.r36 * hand.iB, "the pre-integrator drop");
        expect(Math.abs(drop - want)).toBeLessThan(1e-12);
      }
    }
  });

  test("the cut-off network's decay (PWL integrator laws): after the falling tp66, the line decays as Cn06 into Eb and the leak", () => {
    for (const law of PWL_INTEGRATOR_LAWS) {
      const b = bench(law, TP66_DRIVEN);
      const R = parallel(V.rb + V.r40, V.leak);
      const tau = C06 * R;
      const z = (1 - H / (2 * tau)) / (1 + H / (2 * tau));
      const lInf = (V.eb * V.leak) / (V.leak + V.rb + V.r40);
      const q = ramp(-1.5, 96);
      let prev: { l: number; active: boolean } = { l: num(b.rest.volts.line, "line"), active: true };
      let checked = 0;
      run(b, 96 + 4800, (n) => tp66(q(n)), (_n, r) => {
        const l = absolute(b.rest, r, "line");
        const active = r.qn09Active;
        if (active === null) throw new Error("test: no qn09Active");
        if (!prev.active && !active) {
          // Dn08 stays off.
          expect(l - absolute(b.rest, r, "tp65")).toBeLessThan(V.releaseThreshold);
          expect(Math.abs(l - lInf - z * (prev.l - lInf))).toBeLessThan(1e-12);
          checked++;
        }
        prev = { l, active };
      });
      expect(checked).toBeGreaterThan(4000);
    }
  });

  test("the cut-off network's decay under exponential-all: each step against a hand trapezoid with the exponential attack and release", () => {
    const b = bench("exponential-all", TP66_DRIVEN);
    const k = H / (2 * C06);
    // Qn09 off: tp65 solves (T − Eb)/rb + (T − L)/Rn40 + I_attack(T − L) − I_release(L − T) = 0,
    // and the line takes Cn06's current (T − L)/Rn40 + I_attack − I_release − L/leak.
    const tAt = (l: number): number =>
      bisect((t) => (t - V.eb) / V.rb + (t - l) / V.r40 + ATTACK.current(t - l) - RELEASE.current(l - t), l - 1, l, "the cut-off tp65");
    const i06 = (l: number): number => {
      const t = tAt(l);
      return (t - l) / V.r40 + ATTACK.current(t - l) - RELEASE.current(l - t) - l / V.leak;
    };
    const q = ramp(-1.5, 96);
    let prev: { l: number; active: boolean } = { l: num(b.rest.volts.line, "line"), active: true };
    let cutOff = 0;
    let checked = 0;
    let maxRelease = 0;
    run(b, 96 + 4800, (n) => tp66(q(n)), (_n, r) => {
      const l = absolute(b.rest, r, "line");
      const active = r.qn09Active;
      if (active === null) throw new Error("test: no qn09Active");
      if (!prev.active && !active) {
        // Every 40th cut-off sample (each check is a nested bisection): the trapezoid
        // L(n) − L(n−1) = k·(i(L(n−1)) + i(L(n))), solved here for L(n) from the module's L(n−1).
        if (cutOff % 40 === 0) {
          const lPrev = prev.l;
          const iPrev = i06(lPrev);
          const want = bisect((x) => x - lPrev - k * (iPrev + i06(x)), lPrev - 0.01, lPrev + 0.01, "the cut-off line");
          expect(Math.abs(l - want)).toBeLessThan(1e-12);
          expect(Math.abs(absolute(b.rest, r, "tp65") - tAt(l))).toBeLessThan(1e-12);
          maxRelease = Math.max(maxRelease, r.currents.release);
          checked++;
        }
        cutOff++;
      }
      prev = { l, active };
    });
    expect(cutOff).toBeGreaterThan(4000);
    expect(checked).toBeGreaterThan(100);
    // The release diode conducts in the cut-off network, so its law is part of what is checked.
    expect(maxRelease).toBeGreaterThan(1e-7);
  }, 60_000);

  test("the two-anode rectifier with its bias path in the steady state: each anode's mean drop is Rn33 times its diode's mean current", () => {
    const topology: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "none", drive: "splitter" };
    for (const law of LAWS) {
      const b = bench(law, topology);
      // 2 s (about 29 τ of Rn33·Cn08); the last 100 cycles are whole cycles (48 samples each).
      const samples = 96_000;
      const from = samples - 4800;
      const sum = { drop1: 0, drop2: 0, i1: 0, i2: 0 };
      run(b, samples, (n) => splitter(Math.sin(2 * Math.PI * 1000 * n * H)), (n, r) => {
        if (n <= from) return;
        sum.drop1 += V.rail38 - absolute(b.rest, r, "anode1");
        sum.drop2 += V.rail38 - absolute(b.rest, r, "anode2");
        sum.i1 += r.currents.rectifier1;
        sum.i2 += r.currents.rectifier2;
      });
      const m = { drop1: sum.drop1 / 4800, drop2: sum.drop2 / 4800, i1: sum.i1 / 4800, i2: sum.i2 / 4800 };
      expect(Math.abs(m.drop1 - V.r34 * m.i1)).toBeLessThan(1e-9);
      expect(Math.abs(m.drop2 - V.r33 * m.i2)).toBeLessThan(1e-9);
      expect(Math.abs(m.i1 - m.i2)).toBeLessThan(1e-12);
      const I = m.i1 + m.i2;
      expect(Math.abs(m.drop1 - (V.r33 * I) / 2)).toBeLessThan(1e-9);
      expect(Math.abs(m.drop2 - (V.r33 * I) / 2)).toBeLessThan(1e-9);
      // The drive moves the drop well beyond its rest value.
      expect(m.drop1).toBeGreaterThan(2 * num(b.rest.anodeDrops?.anode1 ?? null, "rest drop"));
    }
  }, 120_000);

  test("zero drive leaves both anodes at rest", () => {
    for (const law of LAWS) {
      for (const downstream of ["none", "elements"] as const) {
        const b = bench(law, { rectifier: "two-diodes-bias-path", downstream, drive: "splitter" });
        run(b, 500, () => splitter(0), (_n, r) => {
          expect(Math.abs(num(r.anode1, "anode1"))).toBeLessThan(1e-12);
          expect(Math.abs(num(r.anode2, "anode2"))).toBeLessThan(1e-12);
        });
      }
    }
    // PWL, unloaded: the rest by hand, 2·(3.8 − P − thr)/(r_on + Rn33) = (P − 3.2)/Rn35.
    const b = bench("pwl", { rectifier: "two-diodes-bias-path", downstream: "none", drive: "splitter" });
    const g = 2 / (V.rectOhm + V.r33);
    const p = (g * (V.rail38 - V.rectThreshold) + V.rail32 / V.r35) / (g + 1 / V.r35);
    const anode = V.rail38 - (V.r33 * (V.rail38 - p - V.rectThreshold)) / (V.rectOhm + V.r33);
    const r = last(b, 500, () => splitter(0));
    expect(Math.abs(absolute(b.rest, r, "anode1") - anode)).toBeLessThan(1e-12);
    expect(Math.abs(absolute(b.rest, r, "anode2") - anode)).toBeLessThan(1e-12);
    expect(Math.abs(absolute(b.rest, r, "tp67") - p)).toBeLessThan(1e-12);
  });

  test("the drive reaches each anode through its own capacitor: a hand-solved linear network, sample by sample", () => {
    const topology: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "none", drive: "splitter" };
    const b = bench("pwl", topology);
    // The rest by hand: both diodes on, each with headroom r_on·I_k over its threshold.
    const gr = 2 / (V.rectOhm + V.r33);
    const p0 = (gr * (V.rail38 - V.rectThreshold) + V.rail32 / V.r35) / (gr + 1 / V.r35);
    const ik = (V.rail38 - p0 - V.rectThreshold) / (V.rectOhm + V.r33);
    const headroom = V.rectOhm * ik;
    const amp = 20e-6;
    expect(amp).toBeLessThan(headroom / 2);
    // Both on, the network is linear. The symmetric drive leaves tp67 at rest (the diode currents
    // change by equal and opposite amounts), so each anode is one node: Cn09 (Cn08) from +a (−a),
    // Rn34 (Rn33) to 3.8 V and r_on to the fixed tp67. In departures x, with the capacitor's
    // voltage a − x and its current g·x into the anode (g = 1/Rn34 + 1/r_on), the trapezoidal rule
    // gives x(n+1)·(1 + k·g) = a(n+1) − a(n) + x(n)·(1 − k·g).
    const k = H / (2 * C09);
    const g = 1 / V.r34 + 1 / V.rectOhm;
    const drives: readonly ((n: number) => number)[] = [() => amp, (n) => amp * Math.sin(2 * Math.PI * 10 * n * H)];
    for (const a of drives) {
      let x1 = 0;
      let x2 = 0;
      let aPrev = 0;
      let peak = 0;
      run(b, 2000, (n) => splitter(a(n)), (n, r) => {
        const an = a(n);
        x1 = (an - aPrev + x1 * (1 - k * g)) / (1 + k * g);
        x2 = (-an + aPrev + x2 * (1 - k * g)) / (1 + k * g);
        aPrev = an;
        const a1 = num(r.anode1, "anode1");
        const a2 = num(r.anode2, "anode2");
        const t67 = num(r.tp67, "tp67");
        // Both diodes stay on in every sample.
        expect(headroom + a1 - t67).toBeGreaterThan(0);
        expect(headroom + a2 - t67).toBeGreaterThan(0);
        expect(Math.abs(a1 - x1)).toBeLessThan(1e-12);
        expect(Math.abs(a2 - x2)).toBeLessThan(1e-12);
        expect(Math.abs(t67)).toBeLessThan(1e-12);
        peak = Math.max(peak, Math.abs(x1));
      });
      expect(peak).toBeGreaterThan(1e-6);
    }
  });
});

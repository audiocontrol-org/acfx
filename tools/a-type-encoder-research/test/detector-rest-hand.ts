// Test-only: the detector's zero-drive rest under CARD_ELEMENTS (two diodes on their own anodes
// with the bias path, Qn09 with base current, the integrator and the leak), solved by hand with
// nested scalar bisection, independent of detector-rest.ts and of the elements' Newton system.
// The resistors and rails come from cardValue, the PWL thresholds from the base model's own
// detectorCircuit, the junction laws from diodeCurrent and the base model's DiodePair.current,
// and Qn09's law (decision 2(b)) is written out here.
//
// At rest every capacitor is open, so:
//   - each rectifier diode carries I_k from its anode (3.8 V less Rn33·I_k) to tp67 P;
//   - KCL at tp67: 2·I_k = (P − 3.2)/Rn35 + I_B (Cn10 blocks DC, so the pre-integrator carries
//     only Qn09's base current);
//   - tp66 Q = P − V, with V the pre-integrator's drop at I_B (Rn36 alone while Dn04-Dn05 are
//     off; Rn36 in parallel with the pair under exponential-all);
//   - T = Q − Vbe, the line L from T through Rn40 and the integrator diodes into the leak;
//   - KCL at tp65: I_E = (T − Eb)/rb + L/leakOhm.
// The inner bisection is in Vbe given P (the tp65 residual rises with Vbe, bracketed in
// [0, 0.8] V); the outer is in P (the tp67 residual falls with P, bracketed in [3.2, 3.8] V).
import { cardValue } from "@/card-values";
import type { DiodeLaw } from "@/compressor-sim";
import { isBand } from "@/detector";
import { diodePair, singleDiode } from "@/detector-exp-network";
import { detectorCircuit } from "@/detector-step";
import { THERMAL_VOLTAGE, diodeCurrent, diodeModel, pwlDiode } from "@/diode";

/** The root of an increasing f on [lo, hi], bisected until the interval cannot shrink. */
export function bisect(f: (x: number) => number, lo0: number, hi0: number, name: string): number {
  let lo = lo0;
  let hi = hi0;
  if (!(f(lo) <= 0 && f(hi) >= 0)) throw new Error(`hand solve: ${name} is not bracketed in [${lo0}, ${hi0}] (f = ${f(lo)}, ${f(hi)})`);
  for (;;) {
    const mid = lo + 0.5 * (hi - lo);
    if (mid <= lo || mid >= hi) return mid;
    if (f(mid) < 0) lo = mid;
    else hi = mid;
  }
}

/** Qn09's currents at Vbe, the BC169 stand-in's law with the recombination term (decision 2(b)). */
const QN09 = {
  is: cardValue("BC169.IS"), nf: cardValue("BC169.NF"), bf: cardValue("BC169.BF"), ise: cardValue("BC169.ISE"), ne: cardValue("BC169.NE"),
};

export function qn09Hand(vbe: number): { iC: number; iB: number; iE: number } {
  if (vbe <= 0) return { iC: 0, iB: 0, iE: 0 };
  const { is, nf, bf, ise, ne } = QN09;
  const iC = is * Math.expm1(vbe / (nf * THERMAL_VOLTAGE));
  const iB = iC / bf + ise * Math.expm1(vbe / (ne * THERMAL_VOLTAGE));
  return { iC, iB, iE: iC + iB };
}

export interface HandRest {
  anode: number;
  /** Each rectifier diode's current. */
  ik: number;
  tp67: number;
  tp66: number;
  tp65: number;
  line: number;
  vbe: number;
  iE: number;
  iB: number;
  /** The pre-integrator pair's drop tp67 − tp66, and the integrator's tp65 − line. */
  preV: number;
  d0: number;
}

export interface HandValues {
  r33: number;
  r34: number;
  r35: number;
  r36: number;
  r40: number;
  leak: number;
  eb: number;
  rb: number;
  rail38: number;
  rail32: number;
  preThreshold: number;
  attackThreshold: number;
  releaseThreshold: number;
  /** The PWL rectifier diode's threshold and on-resistance (the base model's tangent at 0.1 mA). */
  rectThreshold: number;
  rectOhm: number;
}

export function handValues(band: number, baselineControlV: number): HandValues {
  if (!isBand(band)) throw new Error(`hand solve: no band ${band}`);
  const r = (n: string): number => cardValue(`R${band}${n}`);
  const r11 = r("11");
  const r12 = r("12");
  const base = detectorCircuit(band, baselineControlV);
  return {
    r33: r("33"), r34: r("34"), r35: r("35"), r36: r("36"), r40: r("40"),
    leak: r("10") + (r11 * r12) / (r11 + r12),
    eb: (cardValue("rail_9v1") * r("38")) / (r("38") + r("39")),
    rb: (r("38") * r("39")) / (r("38") + r("39")),
    rail38: cardValue("rail_3v8"), rail32: cardValue("rail_3v2"),
    preThreshold: base.preThreshold, attackThreshold: base.attackThreshold, releaseThreshold: base.releaseThreshold,
    rectThreshold: pwlDiode("1N914", 1e-4).thresholdV, rectOhm: base.r02,
  };
}

const PRE = diodePair("1N914", "1N914");
const ATTACK = diodePair("1N914", "SFD108");
const RELEASE = singleDiode("1N914");
const D1N914 = diodeModel("1N914");

/** The CARD_ELEMENTS rest of one band under one diode law, by nested bisection. */
export function handRest(band: number, law: DiodeLaw, baselineControlV: number): HandRest {
  const v = handValues(band, baselineControlV);
  if (v.r33 !== v.r34) throw new Error(`hand solve: needs Rn33 = Rn34 in band ${band}`);
  const thr = v.rectThreshold;
  const ron = v.rectOhm;
  const ik = (p: number): number => {
    if (law === "pwl") return Math.max(0, (v.rail38 - p - thr) / (ron + v.r33));
    return bisect((i) => i - diodeCurrent(D1N914, v.rail38 - v.r33 * i - p), 0, (v.rail38 - p) / v.r33, "the rectifier current");
  };
  const preV = (iB: number): number => {
    if (law !== "exponential-all") return v.r36 * iB;
    if (iB === 0) return 0;
    return bisect((x) => x / v.r36 + PRE.current(x) - iB, 0, v.r36 * iB, "the pre-integrator drop");
  };
  const lineOf = (t: number): number => {
    if (law !== "exponential-all") return (t * v.leak) / (v.leak + v.r40);
    return bisect((l) => l / v.leak - (t - l) / v.r40 - ATTACK.current(t - l) + RELEASE.current(l - t), 0, t, "the line");
  };
  const inner = (p: number): HandRest => {
    const at = (vbe: number): HandRest => {
      const q = qn09Hand(vbe);
      const pv = preV(q.iB);
      const tp66 = p - pv;
      const t = tp66 - vbe;
      const l = lineOf(t);
      return { anode: NaN, ik: NaN, tp67: p, tp66, tp65: t, line: l, vbe, iE: q.iE, iB: q.iB, preV: pv, d0: t - l };
    };
    const vbe = bisect((x) => {
      const r = at(x);
      return r.iE - (r.tp65 - v.eb) / v.rb - r.line / v.leak;
    }, 0, 0.8, "Qn09's Vbe");
    return at(vbe);
  };
  const p = bisect((x) => -(2 * ik(x) - (x - v.rail32) / v.r35 - inner(x).iB), v.rail32, v.rail38, "tp67");
  const r = inner(p);
  const i = ik(p);
  return { ...r, ik: i, anode: v.rail38 - v.r33 * i };
}

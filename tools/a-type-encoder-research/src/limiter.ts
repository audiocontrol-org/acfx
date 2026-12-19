// The in-band limiter (vocabulary block "limiter": Cn05, Cn04, Rn19, Dn00, Dn01) as a static
// clipper.
//
// Circuit (compressors.ts): the make-up amplifier's output drives Qn05's base through Rn20.
// From that base, Cn05 and Cn04 (10 µF each, in series) couple to the limiter node, which
// Rn19 returns to ground; Dn00 (anode at ground) and Dn01 (anode at the node) clamp it either
// way. In band (the capacitors short, the 10 µF pair is 5 µF), the base node sees a Thevenin
// source Vth = v_amp·Rn19/(Rn20 + Rn19), Rth = Rn20 || Rn19, loaded by the antiparallel pair.
// Qn05's base current is neglected (Estimated). The diodes are the 1N914 stand-in model
// (Estimated), with its series resistance.
import { cardValue } from "@/card-values";
import { diodeCurrent, diodeModel, type DiodeModel } from "@/diode";
import type { Band } from "@/summation";

export interface LimiterNetwork {
  rn19: number;
  rn20: number;
  divider: number;
  rthOhm: number;
}

export function limiterNetwork(band: Band): LimiterNetwork {
  const rn19 = cardValue(`R${band}19`);
  const rn20 = cardValue(`R${band}20`);
  return { rn19, rn20, divider: rn19 / (rn19 + rn20), rthOhm: (rn19 * rn20) / (rn19 + rn20) };
}

function bisect(f: (x: number) => number, lo: number, hi: number): number {
  let a = lo;
  let b = hi;
  let fa = f(a);
  if (fa * f(b) > 0) throw new Error(`bisection bracket [${lo}, ${hi}] does not straddle a root`);
  for (let i = 0; i < 200; i++) {
    const m = 0.5 * (a + b);
    const fm = f(m);
    if (fm === 0) return m;
    if (fa * fm < 0) {
      b = m;
    } else {
      a = m;
      fa = fm;
    }
  }
  return 0.5 * (a + b);
}

/** Forward current of one diode at terminal voltage v >= 0, with series resistance. */
function terminalCurrent(m: DiodeModel, v: number): number {
  if (v <= 0) return diodeCurrent(m, v);
  const vj = bisect((x) => x + m.rs * diodeCurrent(m, x) - v, 0, v);
  return diodeCurrent(m, vj);
}

/** Net current into the antiparallel pair at node voltage v. */
export function pairCurrent(v: number, m: DiodeModel = diodeModel("1N914")): number {
  return terminalCurrent(m, v) - terminalCurrent(m, -v);
}

/** Incremental conductance of the pair at v (central difference). */
export function pairConductance(v: number, m: DiodeModel = diodeModel("1N914")): number {
  const h = 1e-6;
  return (pairCurrent(v + h, m) - pairCurrent(v - h, m)) / (2 * h);
}

/** The limiter node voltage for a make-up amplifier output vAmp (static, in band). */
export function limiterOutput(band: Band, vAmp: number): number {
  const net = limiterNetwork(band);
  const m = diodeModel("1N914");
  const vth = vAmp * net.divider;
  const lo = Math.min(0, vth);
  const hi = Math.max(0, vth);
  if (lo === hi) return 0;
  return bisect((v) => (vth - v) / net.rthOhm - pairCurrent(v, m), lo, hi);
}

export interface Knee {
  /** Node voltage where the pair's incremental conductance equals 1/Rth. */
  nodeVolts: number;
  /** The make-up amplifier output that puts the node there. */
  ampVolts: number;
  pairCurrentA: number;
}

/**
 * The knee: the node voltage at which the pair's incremental conductance equals the source
 * conductance 1/Rth, where the clipper's incremental gain has fallen to half its
 * small-signal value.
 */
export function limiterKnee(band: Band): Knee {
  const net = limiterNetwork(band);
  const m = diodeModel("1N914");
  const gth = 1 / net.rthOhm;
  const nodeVolts = bisect((v) => pairConductance(v, m) - gth, 0.05, 1.5);
  const i = pairCurrent(nodeVolts, m);
  const vth = nodeVolts + i * net.rthOhm;
  return { nodeVolts, ampVolts: vth / net.divider, pairCurrentA: i };
}

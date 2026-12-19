// A fast form of the in-band limiter (limiter.ts) for sample-by-sample use: the static
// clipper tabulated once per band. The clipper maps the Thevenin drive Vth at Qn05's base to
// the node voltage v, with Vth = v + Rth·I_pair(v). Since that relation is explicit in v, the
// table is built on a grid of v (no root finding) and inverted by binary search and linear
// interpolation. The pair is symmetric (Dn00 and Dn01 are both 1N914), so the clipper is odd.
//
// Class: Estimated, as limiter.ts (1N914 stand-in, VT at 300.15 K, Qn05's base current
// neglected).
import { diodeModel } from "@/diode";
import { pairCurrent, limiterNetwork } from "@/limiter";
import type { Band } from "@/summation";

/** Node voltages from 0 to 0.8 V; at 0.8 V the drive is above 1 kV, beyond any run here. */
const NODE_TOP_V = 0.8;
const NODE_STEPS = 16000;

export interface LimiterTable {
  band: Band;
  /** Drive Vth at each grid node voltage (increasing). */
  drive: Float64Array;
  node: Float64Array;
  /** Small-signal gain dv/dVth at 0: 1 / (1 + Rth·G_pair(0)). */
  smallSignalGain: number;
}

const tables = new Map<Band, LimiterTable>();

export function limiterTable(band: Band): LimiterTable {
  const hit = tables.get(band);
  if (hit !== undefined) return hit;
  const net = limiterNetwork(band);
  const model = diodeModel("1N914");
  const node = new Float64Array(NODE_STEPS + 1);
  const drive = new Float64Array(NODE_STEPS + 1);
  for (let i = 0; i <= NODE_STEPS; i++) {
    const v = (NODE_TOP_V * i) / NODE_STEPS;
    node[i] = v;
    drive[i] = v + net.rthOhm * pairCurrent(v, model);
  }
  const h = NODE_TOP_V / NODE_STEPS;
  const slope = (drive[1] ?? NaN) / h;
  const table: LimiterTable = { band, drive, node, smallSignalGain: 1 / slope };
  tables.set(band, table);
  return table;
}

/** The node voltage for a drive vth (static clipper, odd). Throws beyond the table. */
export function clip(table: LimiterTable, vth: number): number {
  const a = Math.abs(vth);
  const d = table.drive;
  const last = d.length - 1;
  if (!(a <= (d[last] ?? NaN))) throw new Error(`limiter drive ${vth} V is outside the table (|Vth| up to ${d[last]} V)`);
  let lo = 0;
  let hi = last;
  while (hi - lo > 1) {
    const mid = (lo + hi) >> 1;
    if ((d[mid] ?? NaN) <= a) lo = mid;
    else hi = mid;
  }
  const d0 = d[lo] ?? NaN;
  const d1 = d[hi] ?? NaN;
  const v0 = table.node[lo] ?? NaN;
  const v1 = table.node[hi] ?? NaN;
  const v = v0 + ((v1 - v0) * (a - d0)) / (d1 - d0);
  return vth < 0 ? -v : v;
}

const PHASES = 256;

/**
 * The limiter's compression of a sine in dB (>= 0): the RMS of the clipped sine of drive
 * amplitude peakVth against the small-signal clipper's RMS, smallSignalGain·peakVth/√2.
 */
export function sineCompressionDb(table: LimiterTable, peakVth: number): number {
  if (peakVth === 0) return 0;
  let s = 0;
  for (let j = 0; j < PHASES; j++) {
    const v = clip(table, peakVth * Math.sin((2 * Math.PI * (j + 0.5)) / PHASES));
    s += v * v;
  }
  const rms = Math.sqrt(s / PHASES);
  return -20 * Math.log10(rms / ((table.smallSignalGain * Math.abs(peakVth)) / Math.SQRT2));
}

// The CAT22 compressor's gain element (vocabulary block "gain element", compressors.ts at the
// audit commit) as the gain law sees it: the two shunt-FET attenuator sections and the
// make-up amplifier, from card values.
//
// Attenuator (AC, the FET sources on the Qn00 emitter line, an AC ground through the
// follower; the drains sit at the sources' DC through Rn05, so Vds = 0 at rest):
//   attenuator input -Rn06- mid; mid -Rn07- Qn01 (drain to source, Rds1) to ground;
//   mid -Rn08- output; output -Qn02 (Rds2)- ground; the output drives Qn03's gate (no load).
//   H = [Z_mid / (Rn06 + Z_mid)] · [Rds2 / (Rn08 + Rds2)], Z_mid = (Rn07 + Rds1) ∥ (Rn08 + Rds2).
// Gates: Qn01's gate is the control line through Rn04 (no DC current); Qn02's gate is the
// Rn10 / (Rn11 ∥ Rn12) divider of the control line through Rn13. So Vgs1 = Vc − Vs1 and
// Vgs2 = k·Vc − Vs2, with k = Rn10 / (Rn10 + Rn11 ∥ Rn12) (card values) and Vs the source DC.
//
// Make-up amplifier (Qn03-Qn04 taken as an ideal non-inverting amplifier, Qn03's source
// following the attenuator output): Rn15 (∥ Cn03 in bands 2-4) from the output to Qn03's
// source; Cn02 from that source to the gain-set node; Rn16 from the output to the gain-set
// node; Rn17 AOT ∥ Rn18 from there to ground. With Y15 = 1/Rn15 + sCn03, Y2 = sCn02,
// Gg = 1/Rn17 + 1/Rn18, G16 = 1/Rn16:
//   M(s) = [Y15·Y2 + (Gg + G16)(Y2 + Y15)] / [G16·Y2 + Y15·Y2 + (Gg + G16)·Y15],
// DC gain 1 and in-band gain 1 + (Rn15 ∥ Rn16)/(Rn17 ∥ Rn18).
import { abs, polyAdd, polyMul, polyScale, response, type TransferFunction } from "@/analog";
import { cardValue } from "@/card-values";
import { limiterNetwork } from "@/limiter";
import type { Band } from "@/summation";

const par = (a: number, b: number): number => (a * b) / (a + b);
const rv = (band: Band, num: string): number => cardValue(`R${band}${num}`);

export interface AttenuatorParts {
  r06: number;
  r07: number;
  r08: number;
  /** Qn02's gate divider k = Rn10 / (Rn10 + Rn11 ∥ Rn12); Qn01's gate sees the line (k = 1). */
  gateScaleQn02: number;
}

const partsCache = new Map<Band, AttenuatorParts>();

export function attenuatorParts(band: Band): AttenuatorParts {
  const hit = partsCache.get(band);
  if (hit !== undefined) return hit;
  const parts: AttenuatorParts = {
    r06: rv(band, "06"),
    r07: rv(band, "07"),
    r08: rv(band, "08"),
    gateScaleQn02: rv(band, "10") / (rv(band, "10") + par(rv(band, "11"), rv(band, "12"))),
  };
  partsCache.set(band, parts);
  return parts;
}

/**
 * Channel resistance of a shunt FET at Vds = 0: Rds = seriesOhm + r0 / (1 − Vgs/Vp) above
 * pinch-off, infinite at or below it. The default form has seriesOhm = 0; for the
 * Shichman-Hodges JFET it is r0 = 1 / (2·BETA·|VTO|), Vp = VTO. The adopted form fits an
 * effective series resistance as well (gain-law.md).
 */
export function channelResistance(r0Ohm: number, pinchOffV: number, vgs: number, seriesOhm: number = 0): number {
  const x = 1 - vgs / pinchOffV;
  return x > 0 ? seriesOhm + r0Ohm / x : Infinity;
}

/** The attenuator's voltage gain for channel resistances rds1 (Qn01) and rds2 (Qn02). */
export function attenuatorGain(p: AttenuatorParts, rds1: number, rds2: number): number {
  const shunt2 = rds2 === Infinity ? 1 : rds2 / (p.r08 + rds2);
  const leg1 = p.r07 + rds1;
  const leg2 = rds2 === Infinity ? Infinity : p.r08 + rds2;
  const zMid = leg1 === Infinity ? leg2 : leg2 === Infinity ? leg1 : par(leg1, leg2);
  const first = zMid === Infinity ? 1 : zMid / (p.r06 + zMid);
  return first * shunt2;
}

const makeupCache = new Map<Band, TransferFunction>();

/** The make-up amplifier M(s), from card values (bands 2-4 carry Cn03, band 1 does not). */
export function makeupTransfer(band: Band): TransferFunction {
  const hit = makeupCache.get(band);
  if (hit !== undefined) return hit;
  const g15 = 1 / rv(band, "15");
  const c03 = band === 1 ? 0 : cardValue(`C${band}03`);
  const c02 = cardValue(`C${band}02`);
  const g16 = 1 / rv(band, "16");
  const gg = 1 / rv(band, "17") + 1 / rv(band, "18");
  const y15 = [g15, c03];
  const y2 = [0, c02];
  const num = polyAdd(polyMul(y15, y2), polyScale(polyAdd(y2, y15), gg + g16));
  const den = polyAdd(polyAdd(polyScale(y2, g16), polyMul(y15, y2)), polyScale(y15, gg + g16));
  const trim = (p: number[]): number[] => {
    const q = [...p];
    while (q.length > 1 && q[q.length - 1] === 0) q.pop();
    return q;
  };
  const tf = { num: trim(num), den: trim(den) };
  makeupCache.set(band, tf);
  return tf;
}

/** 20·log10 |M(f)| − 20·log10 |M(1 kHz)|: the make-up amplifier's shape against 1 kHz. */
const shapeCache = new Map<string, number>();

export function makeupShapeDb(band: Band, frequencyHz: number): number {
  const key = `${band}|${frequencyHz}`;
  const hit = shapeCache.get(key);
  if (hit !== undefined) return hit;
  const m = makeupTransfer(band);
  const db = 20 * Math.log10(abs(response(m, frequencyHz)) / abs(response(m, 1000)));
  shapeCache.set(key, db);
  return db;
}

/**
 * The default form's make-up gain from card values, in dB: 20·log10 |M(1 kHz)| plus the
 * limiter's Rn19/(Rn20 + Rn19) divider at Qn05's base (Qn05 an ideal follower).
 */
export function cardMakeupGainDb(band: Band): number {
  return 20 * Math.log10(abs(response(makeupTransfer(band), 1000)) * limiterNetwork(band).divider);
}

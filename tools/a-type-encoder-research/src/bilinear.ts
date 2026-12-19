// Bilinear transform of an analog transfer function, and grouping of a digital polynomial
// into real second-order factors.
import { abs, polyAdd, polyMul, polyScale, type Complex, type TransferFunction } from "@/analog";
import type { DigitalFilter } from "@/digital";
import { fromRoots, roots } from "@/poly-roots";

function power(p: readonly number[], k: number): number[] {
  let out: number[] = [1];
  for (let i = 0; i < k; i++) out = polyMul(out, p);
  return out;
}

/** s = c·(1 - z^-1)/(1 + z^-1) with c = 2·fs (no prewarp), or c = w/tan(w/(2fs)) (prewarp at w). */
export function bilinear(tf: TransferFunction, sampleRateHz: number, prewarpHz?: number): DigitalFilter {
  const n = Math.max(tf.num.length, tf.den.length) - 1;
  const c =
    prewarpHz === undefined
      ? 2 * sampleRateHz
      : (2 * Math.PI * prewarpHz) / Math.tan((Math.PI * prewarpHz) / sampleRateHz);
  const map = (coeffs: readonly number[]): number[] => {
    let out: number[] = [0];
    coeffs.forEach((ck, k) => {
      const term = polyMul(power([1, -1], k), power([1, 1], n - k));
      out = polyAdd(out, polyScale(term, ck * Math.pow(c, k)));
    });
    return out;
  };
  const b = map(tf.num);
  const a = map(tf.den);
  const a0 = a[0];
  if (a0 === undefined || a0 === 0) throw new Error("bilinear: degenerate denominator");
  return { b: b.map((x) => x / a0), a: a.map((x) => x / a0) };
}

/**
 * Splits a polynomial in z^-1 (ascending, p[0] != 0) into monic quadratics [1, c1, c2]
 * (complex pairs together, real roots paired) and returns them with the leading gain.
 */
export function quadraticFactors(p: readonly number[]): { gain: number; factors: [number, number, number][] } {
  const gain = p[0];
  if (gain === undefined || gain === 0) throw new Error("quadraticFactors: p[0] must be non-zero");
  while (p.length > 1 && p[p.length - 1] === 0) p = p.slice(0, -1);
  const rs = roots(p);
  const complexes = rs.filter((r) => r.im > 1e-9 * Math.max(1, abs(r)));
  const reals = rs.filter((r) => Math.abs(r.im) <= 1e-9 * Math.max(1, abs(r)));
  const groups: Complex[][] = complexes.map((r) => [r, { re: r.re, im: -r.im }]);
  for (let i = 0; i < reals.length; i += 2) {
    const r0 = reals[i];
    const r1 = reals[i + 1];
    if (r0 === undefined) throw new Error("quadraticFactors: internal error");
    groups.push(r1 === undefined ? [{ re: r0.re, im: 0 }] : [{ re: r0.re, im: 0 }, { re: r1.re, im: 0 }]);
  }
  const factors = groups.map((g): [number, number, number] => {
    const q = fromRoots(g);
    return [q[0] ?? 1, q[1] ?? 0, q[2] ?? 0];
  });
  return { gain, factors };
}

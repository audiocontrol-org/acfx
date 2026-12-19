// Digital filters B(z)/A(z), polynomials in ascending powers of z^-1 with a[0] = 1.
import { complex, div, polyval, type Complex } from "@/analog";

export interface DigitalFilter {
  b: number[];
  a: number[];
}

/** e^{-jω}: the value of z^-1 on the unit circle at frequency f. */
export function zInverse(frequencyHz: number, sampleRateHz: number): Complex {
  const w = (2 * Math.PI * frequencyHz) / sampleRateHz;
  return complex(Math.cos(w), -Math.sin(w));
}

export function digitalResponse(filter: DigitalFilter, frequencyHz: number, sampleRateHz: number): Complex {
  const zi = zInverse(frequencyHz, sampleRateHz);
  return div(polyval(filter.b, zi), polyval(filter.a, zi));
}

/**
 * Schur-Cohn step-down: true when every root of A (a in ascending z^-1, a[0] != 0) lies
 * strictly inside the unit circle in z, that is, 1/A is stable.
 */
export function isStable(a: readonly number[]): boolean {
  let p = [...a];
  while (p.length > 1) {
    const n = p.length - 1;
    const p0 = p[0];
    const pn = p[n];
    if (p0 === undefined || pn === undefined || p0 === 0) return false;
    const k = pn / p0;
    if (Math.abs(k) >= 1) return false;
    const next: number[] = [];
    for (let i = 0; i < n; i++) next.push(((p[i] ?? 0) - k * (p[n - i] ?? 0)) / (1 - k * k));
    p = next;
  }
  return true;
}

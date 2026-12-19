// Polynomial roots (Aberth-Ehrlich iteration) and the polynomial with given roots.
import { abs, add, complex, div, mul, polyval, sub, type Complex } from "@/analog";

/** Roots of a polynomial with real coefficients in descending powers: c[0]·x^n + ... + c[n]. */
export function roots(descending: readonly number[]): Complex[] {
  const lead = descending[0];
  if (lead === undefined || lead === 0) throw new Error("roots: leading coefficient must be non-zero");
  const n = descending.length - 1;
  if (n === 0) return [];
  const ascending = [...descending].reverse().map((c) => c / lead);
  const derivative = ascending.slice(1).map((c, i) => c * (i + 1));
  const radius = 1 + Math.max(...ascending.slice(0, n).map((c) => Math.abs(c)));
  let z: Complex[] = [];
  for (let k = 0; k < n; k++) {
    const t = (2 * Math.PI * k) / n + 0.4;
    z.push(complex(0.5 * radius * Math.cos(t), 0.5 * radius * Math.sin(t)));
  }
  for (let it = 0; it < 500; it++) {
    let moved = 0;
    const next: Complex[] = [];
    for (let i = 0; i < n; i++) {
      const zi = z[i];
      if (zi === undefined) throw new Error("roots: internal error");
      const p = polyval(ascending, zi);
      if (abs(p) === 0) {
        next.push(zi);
        continue;
      }
      const ratio = div(p, polyval(derivative, zi));
      let sum = complex(0);
      for (let j = 0; j < n; j++) {
        const zj = z[j];
        if (j === i || zj === undefined) continue;
        sum = add(sum, div(complex(1), sub(zi, zj)));
      }
      const step = div(ratio, sub(complex(1), mul(ratio, sum)));
      moved = Math.max(moved, abs(step) / Math.max(1, abs(zi)));
      next.push(sub(zi, step));
    }
    z = next;
    if (moved < 1e-15) return z;
  }
  return z;
}

/** Real polynomial (descending powers, leading 1) with the given roots (complex pairs conjugate). */
export function fromRoots(rs: readonly Complex[]): number[] {
  let poly: Complex[] = [complex(1)];
  for (const r of rs) {
    const next: Complex[] = [];
    for (let i = 0; i <= poly.length; i++) {
      const hi = poly[i] ?? complex(0);
      const lo = poly[i - 1] ?? complex(0);
      next.push(sub(hi, mul(r, lo)));
    }
    poly = next;
  }
  return poly.map((c) => c.re);
}

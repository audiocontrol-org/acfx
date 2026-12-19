// A small Levenberg-Marquardt least-squares solver with a forward-difference Jacobian, for
// fits of a few parameters.
import { leastSquares } from "@/least-squares";

export interface LmResult {
  parameters: number[];
  sumSquares: number;
  iterations: number;
}

function sumSq(r: readonly number[]): number {
  let s = 0;
  for (const x of r) s += x * x;
  return s;
}

/** Minimises Σ r_i(p)²; throws if a residual is not finite at the start. */
export function levenbergMarquardt(
  residuals: (p: readonly number[]) => number[],
  start: readonly number[],
  maxIterations = 200,
): LmResult {
  let p = [...start];
  let r = residuals(p);
  if (!r.every(Number.isFinite)) throw new Error("levenbergMarquardt: residuals are not finite at the start");
  let s = sumSq(r);
  let lambda = 1e-3;
  let it = 0;
  for (; it < maxIterations; it++) {
    const jac: number[][] = r.map(() => []);
    for (let j = 0; j < p.length; j++) {
      const h = 1e-7 * Math.max(1, Math.abs(p[j] ?? 0));
      const q = [...p];
      q[j] = (q[j] ?? 0) + h;
      const rq = residuals(q);
      rq.forEach((v, i) => jac[i]?.push((v - (r[i] ?? 0)) / h));
    }
    let improved = false;
    for (let tries = 0; tries < 30 && !improved; tries++) {
      // Augmented system: [J; sqrt(lambda)·D] dp = [-r; 0], D the column norms of J.
      const rows = jac.map((row) => [...row]);
      const rhs = r.map((v) => -v);
      for (let j = 0; j < p.length; j++) {
        let norm = 0;
        for (const row of jac) norm += (row[j] ?? 0) ** 2;
        const d = Math.sqrt(lambda * Math.max(norm, 1e-30));
        rows.push(p.map((_, k) => (k === j ? d : 0)));
        rhs.push(0);
      }
      const dp = leastSquares(rows, rhs);
      const q = p.map((v, j) => v + (dp[j] ?? 0));
      const rq = residuals(q);
      const sq = rq.every(Number.isFinite) ? sumSq(rq) : Infinity;
      if (sq < s) {
        const gain = (s - sq) / Math.max(s, 1e-300);
        p = q;
        r = rq;
        s = sq;
        lambda = Math.max(lambda / 3, 1e-12);
        improved = true;
        if (gain < 1e-14) return { parameters: p, sumSquares: s, iterations: it + 1 };
      } else {
        lambda *= 4;
      }
    }
    if (!improved) break;
  }
  return { parameters: p, sumSquares: s, iterations: it };
}

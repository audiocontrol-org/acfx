// Direct optimisation of a cascade of second-order sections against a target response.
// Each denominator is parametrised so that it is stable for every parameter value:
// with ρ = sqrt(maxA2) < 1, a2 = ρ²·tanh(u) and a1 = ρ·(1 + tanh(u))·tanh(v). In the scaled
// variable z/ρ this is the stability triangle |a2'| < 1, |a1'| < 1 + a2', so every pole of
// every section lies strictly inside radius ρ, for every parameter value. The objective is
// the complex log error ln(H/T) = ln|H/T| + j·arg(H/T), with magnitude and phase scaled by
// their budgets, minimised by Levenberg-Marquardt with a numerical Jacobian.
import { abs, complex, div, mul, polyMul, polyval, type Complex } from "@/analog";
import { zInverse, type DigitalFilter } from "@/digital";
import { leastSquares } from "@/least-squares";

export interface SectionParameters {
  u: number;
  v: number;
  b: [number, number, number];
}

export interface OptimiseOptions {
  /** Fixed factors F_N(z)/F_D(z) multiplying the optimised sections (not optimised). */
  fixedNumerator: readonly number[];
  fixedDenominator: readonly number[];
  /** In-band points: magnitude and phase, scaled by their budgets. */
  frequenciesHz: readonly number[];
  /** Above-band points: magnitude only, against the analog response, scaled by looseMagnitudeDb. */
  looseFrequenciesHz: readonly number[];
  looseMagnitudeDb: number;
  magnitudeBudgetDb: number;
  phaseBudgetDeg: number;
  iterations: number;
  /** Bound on |a2| (the squared pole radius of a complex pair). */
  maxA2: number;
}

const DB_PER_NEPER = 20 / Math.LN10;

export function sectionDenominator(s: SectionParameters, maxA2: number): [number, number, number] {
  const rho = Math.sqrt(maxA2);
  const t = Math.tanh(s.u);
  return [1, rho * (1 + t) * Math.tanh(s.v), maxA2 * t];
}

/** Inverse of sectionDenominator for an (a1, a2) pair with both poles inside radius sqrt(maxA2). */
export function sectionFromDenominator(a1: number, a2: number, maxA2: number): { u: number; v: number } {
  const rho = Math.sqrt(maxA2);
  const s2 = a2 / maxA2;
  const s1 = a1 / rho;
  if (Math.abs(s2) >= 1 || Math.abs(s1) >= 1 + s2) {
    throw new Error(`sectionFromDenominator: (${a1}, ${a2}) has a pole at or beyond radius ${rho}`);
  }
  return { u: Math.atanh(s2), v: Math.atanh(s1 / (1 + s2)) };
}

export function sectionsToFilter(
  sections: readonly SectionParameters[],
  fixedNumerator: readonly number[],
  maxA2: number,
): DigitalFilter {
  let b: number[] = [...fixedNumerator];
  let a: number[] = [1];
  for (const s of sections) {
    b = polyMul(b, s.b);
    a = polyMul(a, sectionDenominator(s, maxA2));
  }
  return { b, a };
}

function flatten(sections: readonly SectionParameters[]): number[] {
  return sections.flatMap((s) => [s.u, s.v, s.b[0], s.b[1], s.b[2]]);
}

function unflatten(p: readonly number[]): SectionParameters[] {
  if (p.length % 5 !== 0) throw new Error("unflatten: parameter count is not a multiple of 5");
  const out: SectionParameters[] = [];
  for (let i = 0; i < p.length; i += 5) {
    const [u, v, b0, b1, b2] = p.slice(i, i + 5);
    if (u === undefined || v === undefined || b0 === undefined || b1 === undefined || b2 === undefined) {
      throw new Error("unflatten: internal error");
    }
    out.push({ u, v, b: [b0, b1, b2] });
  }
  return out;
}

interface GridPoint {
  zi: Complex;
  t: Complex;
  fixed: Complex;
  /** In-band points carry magnitude and phase; loose (above-band) points magnitude only. */
  loose: boolean;
}

function residuals(p: readonly number[], grid: readonly GridPoint[], options: OptimiseOptions): number[] {
  const sections = unflatten(p);
  const out: number[] = [];
  const magScale = DB_PER_NEPER / options.magnitudeBudgetDb;
  const looseScale = DB_PER_NEPER / options.looseMagnitudeDb;
  const phaseScale = 180 / Math.PI / options.phaseBudgetDeg;
  for (const g of grid) {
    let h = g.fixed;
    for (const s of sections) {
      h = mul(h, div(polyval(s.b, g.zi), polyval(sectionDenominator(s, options.maxA2), g.zi)));
    }
    const ratio = div(h, g.t);
    const m = abs(ratio);
    if (m === 0) throw new Error("residuals: response has a zero on the grid");
    if (g.loose) out.push(Math.log(m) * looseScale);
    else out.push(Math.log(m) * magScale, Math.atan2(ratio.im, ratio.re) * phaseScale);
  }
  return out;
}

function sumSquares(r: readonly number[]): number {
  return r.reduce((acc, x) => acc + x * x, 0);
}

/** Levenberg-Marquardt from the given start; returns the optimised sections. */
export function optimiseSections(
  target: (frequencyHz: number) => Complex,
  sampleRateHz: number,
  start: readonly SectionParameters[],
  options: OptimiseOptions,
): SectionParameters[] {
  const point = (f: number, loose: boolean): GridPoint => {
    const zi = zInverse(f, sampleRateHz);
    const fixed = div(polyval(options.fixedNumerator, zi), polyval(options.fixedDenominator, zi));
    return { zi, t: target(f), fixed, loose };
  };
  const grid: GridPoint[] = [
    ...options.frequenciesHz.map((f) => point(f, false)),
    ...options.looseFrequenciesHz.map((f) => point(f, true)),
  ];
  let p = flatten(start);
  let r = residuals(p, grid, options);
  let cost = sumSquares(r);
  let lambda = 1e-3;
  for (let it = 0; it < options.iterations; it++) {
    const jac: number[][] = r.map(() => []);
    for (let j = 0; j < p.length; j++) {
      const pj = p[j] ?? 0;
      const h = 1e-7 * Math.max(1, Math.abs(pj));
      const plus = [...p];
      const minus = [...p];
      plus[j] = pj + h;
      minus[j] = pj - h;
      const rp = residuals(plus, grid, options);
      const rm = residuals(minus, grid, options);
      rp.forEach((v, i) => jac[i]?.push((v - (rm[i] ?? 0)) / (2 * h)));
    }
    let improved = false;
    for (let attempt = 0; attempt < 12 && !improved; attempt++) {
      const damping = p.map((_, j) => {
        let d = 0;
        for (const row of jac) d += (row[j] ?? 0) ** 2;
        return Math.sqrt(lambda * Math.max(d, 1e-12));
      });
      const rows = [...jac, ...damping.map((d, j) => p.map((_, k) => (k === j ? d : 0)))];
      const rhs = [...r.map((x) => -x), ...p.map(() => 0)];
      const step = leastSquares(rows, rhs);
      const trial = p.map((x, j) => x + (step[j] ?? 0));
      const rt = residuals(trial, grid, options);
      const ct = sumSquares(rt);
      if (Number.isFinite(ct) && ct < cost) {
        p = trial;
        r = rt;
        cost = ct;
        lambda = Math.max(lambda / 3, 1e-12);
        improved = true;
      } else {
        lambda *= 4;
      }
    }
    if (!improved) break;
  }
  return unflatten(p);
}

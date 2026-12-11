// Complex arithmetic, polynomials and analog transfer-function evaluation.
// Coefficients are in ascending powers of the variable (s for analog, z^-1 for digital).

export type Complex = { re: number; im: number };

/** H(s) = num(s) / den(s), coefficients in ascending powers of s. */
export type TransferFunction = { num: readonly number[]; den: readonly number[] };

export function complex(re: number, im: number = 0): Complex {
  return { re, im };
}

export function add(a: Complex, b: Complex): Complex {
  return { re: a.re + b.re, im: a.im + b.im };
}

export function sub(a: Complex, b: Complex): Complex {
  return { re: a.re - b.re, im: a.im - b.im };
}

export function mul(a: Complex, b: Complex): Complex {
  return { re: a.re * b.re - a.im * b.im, im: a.re * b.im + a.im * b.re };
}

export function div(a: Complex, b: Complex): Complex {
  const d = b.re * b.re + b.im * b.im;
  if (d === 0) throw new Error("Complex division by zero");
  return { re: (a.re * b.re + a.im * b.im) / d, im: (a.im * b.re - a.re * b.im) / d };
}

export function abs(a: Complex): number {
  return Math.hypot(a.re, a.im);
}

export function arg(a: Complex): number {
  return Math.atan2(a.im, a.re);
}

/** Evaluates a polynomial with ascending real coefficients at a complex point (Horner). */
export function polyval(coeffs: readonly number[], x: Complex): Complex {
  let acc = complex(0);
  for (let i = coeffs.length - 1; i >= 0; i--) {
    const c = coeffs[i];
    if (c === undefined) throw new Error("polyval: sparse coefficient array");
    acc = add(mul(acc, x), complex(c));
  }
  return acc;
}

export function polyAdd(a: readonly number[], b: readonly number[]): number[] {
  const n = Math.max(a.length, b.length);
  const out: number[] = [];
  for (let i = 0; i < n; i++) out.push((a[i] ?? 0) + (b[i] ?? 0));
  return out;
}

export function polyScale(a: readonly number[], k: number): number[] {
  return a.map((c) => c * k);
}

export function polyMul(a: readonly number[], b: readonly number[]): number[] {
  if (a.length === 0 || b.length === 0) throw new Error("polyMul: empty polynomial");
  const out: number[] = new Array<number>(a.length + b.length - 1).fill(0);
  a.forEach((ai, i) => {
    b.forEach((bj, j) => {
      out[i + j] = (out[i + j] ?? 0) + ai * bj;
    });
  });
  return out;
}

/** The analog response H(j·2π·f). */
export function response(tf: TransferFunction, frequencyHz: number): Complex {
  const s = complex(0, 2 * Math.PI * frequencyHz);
  return div(polyval(tf.num, s), polyval(tf.den, s));
}

export function toDbDeg(h: Complex): { magnitudeDb: number; phaseDeg: number } {
  return { magnitudeDb: 20 * Math.log10(abs(h)), phaseDeg: (arg(h) * 180) / Math.PI };
}

export function evaluate(tf: TransferFunction, frequencyHz: number): { magnitudeDb: number; phaseDeg: number } {
  return toDbDeg(response(tf, frequencyHz));
}

/** Natural frequency (Hz) and Q of a second-order denominator d0 + d1 s + d2 s^2. */
export function secondOrderParameters(den: readonly number[]): { f0Hz: number; q: number } {
  const [d0, d1, d2] = den;
  if (den.length !== 3 || d0 === undefined || d1 === undefined || d2 === undefined) {
    throw new Error(`secondOrderParameters needs a 2nd-order denominator, got ${den.length - 1}`);
  }
  const w0 = Math.sqrt(d0 / d2);
  return { f0Hz: w0 / (2 * Math.PI), q: (w0 * d2) / d1 };
}

/** n log-spaced points from lo to hi inclusive. */
export function logGrid(lo: number, hi: number, n: number): number[] {
  if (n < 2 || lo <= 0 || hi <= lo) throw new Error(`logGrid: bad range ${lo}..${hi} with ${n} points`);
  const out: number[] = [];
  for (let i = 0; i < n; i++) out.push(lo * Math.pow(hi / lo, i / (n - 1)));
  return out;
}

/** Wraps an angle in degrees to (-180, 180]. */
export function wrapDeg(d: number): number {
  let x = d % 360;
  if (x <= -180) x += 360;
  if (x > 180) x -= 360;
  return x;
}

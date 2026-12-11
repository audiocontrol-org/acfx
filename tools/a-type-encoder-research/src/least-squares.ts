// Dense linear least squares by Householder QR with column scaling.

/** Solves min ||A x - b||_2 for a tall matrix A (rows x cols, row-major arrays). */
export function leastSquares(a: readonly (readonly number[])[], b: readonly number[]): number[] {
  const rows = a.length;
  const first = a[0];
  if (first === undefined) throw new Error("leastSquares: empty matrix");
  const cols = first.length;
  if (rows < cols) throw new Error(`leastSquares: ${rows} rows cannot determine ${cols} unknowns`);
  if (b.length !== rows) throw new Error("leastSquares: right-hand side length mismatch");

  const m: number[][] = a.map((r) => {
    if (r.length !== cols) throw new Error("leastSquares: ragged matrix");
    return [...r];
  });
  const rhs = [...b];
  const scale: number[] = [];
  for (let j = 0; j < cols; j++) {
    let norm = 0;
    for (let i = 0; i < rows; i++) norm = Math.hypot(norm, at(m, i, j));
    if (norm === 0) throw new Error(`leastSquares: column ${j} is identically zero`);
    scale.push(norm);
    for (let i = 0; i < rows; i++) set(m, i, j, at(m, i, j) / norm);
  }

  for (let k = 0; k < cols; k++) {
    let alpha = 0;
    for (let i = k; i < rows; i++) alpha = Math.hypot(alpha, at(m, i, k));
    if (alpha === 0) throw new Error(`leastSquares: rank deficient at column ${k}`);
    if (at(m, k, k) > 0) alpha = -alpha;
    const v: number[] = new Array<number>(rows).fill(0);
    for (let i = k; i < rows; i++) v[i] = at(m, i, k);
    v[k] = (v[k] ?? 0) - alpha;
    let vnorm2 = 0;
    for (let i = k; i < rows; i++) vnorm2 += (v[i] ?? 0) ** 2;
    if (vnorm2 === 0) continue;
    for (let j = k; j < cols; j++) {
      let dot = 0;
      for (let i = k; i < rows; i++) dot += (v[i] ?? 0) * at(m, i, j);
      const f = (2 * dot) / vnorm2;
      for (let i = k; i < rows; i++) set(m, i, j, at(m, i, j) - f * (v[i] ?? 0));
    }
    let dot = 0;
    for (let i = k; i < rows; i++) dot += (v[i] ?? 0) * (rhs[i] ?? 0);
    const f = (2 * dot) / vnorm2;
    for (let i = k; i < rows; i++) rhs[i] = (rhs[i] ?? 0) - f * (v[i] ?? 0);
  }

  const x: number[] = new Array<number>(cols).fill(0);
  for (let k = cols - 1; k >= 0; k--) {
    let s = rhs[k] ?? 0;
    for (let j = k + 1; j < cols; j++) s -= at(m, k, j) * (x[j] ?? 0);
    const d = at(m, k, k);
    if (Math.abs(d) < 1e-14) throw new Error(`leastSquares: singular at column ${k}`);
    x[k] = s / d;
  }
  return x.map((xi, j) => xi / (scale[j] ?? 1));
}

function at(m: readonly (readonly number[])[], i: number, j: number): number {
  const v = m[i]?.[j];
  if (v === undefined) throw new Error(`leastSquares: index ${i},${j} out of range`);
  return v;
}

function set(m: number[][], i: number, j: number, v: number): void {
  const row = m[i];
  if (row === undefined) throw new Error(`leastSquares: row ${i} out of range`);
  row[j] = v;
}

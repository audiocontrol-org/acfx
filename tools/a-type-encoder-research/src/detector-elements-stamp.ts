// Sensitivity only: not scored, not adopted, not used to tune. The detector elements system's
// preallocated workspace and its stamping primitives (detector-elements-system.ts): each adds a
// branch current or a junction row into the rows f and the row-major Jacobian, in a fixed order,
// with no allocation. Omitted: nothing; this file models no element.

/**
 * Preallocated buffers for one layout: the rows f and the row-major Jacobian (n × n), the sum of
 * |branch current| stamped into each row (absF, for the KCL rounding floor), and the residual
 * check's KCL per node (ELEMENTS_NODES order), capacitor residuals (CAPACITORS order), their
 * limits in the same orders, and PWL margins (bit order), NaN where absent.
 */
export interface Workspace {
  readonly n: number;
  readonly f: Float64Array;
  readonly jac: Float64Array;
  readonly absF: Float64Array;
  readonly kcl: Float64Array;
  readonly cap: Float64Array;
  readonly kclLimit: Float64Array;
  readonly capLimit: Float64Array;
  readonly margins: Float64Array;
}

export function at(x: Float64Array, i: number | null): number {
  if (i === null) throw new Error(`detector elements: a node or junction that is not an unknown here`);
  const v = x[i];
  if (v === undefined) throw new Error(`detector elements: no unknown ${i} (size ${x.length})`);
  return v;
}

function addF(ws: Workspace, row: number, v: number): void {
  const f = ws.f[row];
  if (f === undefined) throw new Error(`detector elements: no row ${row}`);
  ws.f[row] = f + v;
}

function addAbs(ws: Workspace, row: number, v: number): void {
  const a = ws.absF[row];
  if (a === undefined) throw new Error(`detector elements: no row ${row}`);
  ws.absF[row] = a + Math.abs(v);
}

function addJ(ws: Workspace, row: number, col: number | null, g: number): void {
  if (col === null) return;
  const k = row * ws.n + col;
  const v = ws.jac[k];
  if (v === undefined) throw new Error(`detector elements: no Jacobian entry ${row},${col}`);
  ws.jac[k] = v + g;
}

/** Current i from node `from` to node `to` (null: a fixed node), with dI/dx at up to two unknowns. */
export function branch(ws: Workspace, from: number | null, to: number | null, i: number, c1: number | null, g1: number, c2: number | null, g2: number): void {
  if (from !== null) {
    addF(ws, from, -i);
    addAbs(ws, from, i);
    addJ(ws, from, c1, -g1);
    addJ(ws, from, c2, -g2);
  }
  if (to !== null) {
    addF(ws, to, i);
    addAbs(ws, to, i);
    addJ(ws, to, c1, g1);
    addJ(ws, to, c2, g2);
  }
}

/** A junction row: its value and dRow/dx at up to four unknowns. */
export function row(
  ws: Workspace, r: number, value: number, c1: number | null, g1: number, c2: number | null, g2: number,
  c3: number | null, g3: number, c4: number | null, g4: number,
): void {
  addF(ws, r, value);
  addJ(ws, r, c1, g1);
  addJ(ws, r, c2, g2);
  addJ(ws, r, c3, g3);
  addJ(ws, r, c4, g4);
}

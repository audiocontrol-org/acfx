// A small linear circuit for the block model's summing networks: conductances, capacitors and
// voltage-controlled current sources between named nodes, some of which are inputs (known
// voltages). The same netlist is solved two ways, so the time-domain and small-signal block
// models share one circuit:
//   - acSolve: complex nodal analysis at one frequency;
//   - transientStepper: the trapezoidal rule (each capacitor a companion conductance 2C/h with
//     a history current), which is the bilinear transform of the network.
// "gnd" is the reference.
import { add, complex, div, mul, sub, type Complex } from "@/analog";

export const GROUND = "gnd";

export interface Netlist {
  inputs: readonly string[];
  conductances: readonly { a: string; b: string; g: number }[];
  capacitors: readonly { a: string; b: string; c: number }[];
  /** A current gm·v(control) leaving node `from` and entering node `to` through the source. */
  vccs: readonly { from: string; to: string; control: string; gm: number }[];
}

interface Indexed {
  unknowns: string[];
  index: Map<string, number>;
  /** Index into the input vector, or -1. */
  inputIndex: Map<string, number>;
}

function indexNodes(net: Netlist): Indexed {
  const unknowns: string[] = [];
  const index = new Map<string, number>();
  const inputIndex = new Map<string, number>(net.inputs.map((n, i) => [n, i]));
  const see = (n: string): void => {
    if (n === GROUND || inputIndex.has(n) || index.has(n)) return;
    index.set(n, unknowns.length);
    unknowns.push(n);
  };
  for (const e of net.conductances) { see(e.a); see(e.b); }
  for (const e of net.capacitors) { see(e.a); see(e.b); }
  for (const e of net.vccs) { see(e.from); see(e.to); see(e.control); }
  return { unknowns, index, inputIndex };
}

/** Stamps y between a and b into the unknown block (yuu) and the unknown-input block (yuk). */
type Stamp<T> = (row: string, col: string, y: T) => void;

function stamper<T>(ix: Indexed, uu: T[][], uk: T[][], plus: (a: T, b: T) => T, zero: T): Stamp<T> {
  return (row, col, y) => {
    const r = ix.index.get(row);
    if (r === undefined) return;
    const cu = ix.index.get(col);
    const rowUu = uu[r];
    const rowUk = uk[r];
    if (rowUu === undefined || rowUk === undefined) throw new Error(`mna: row ${row} out of range`);
    if (cu !== undefined) {
      rowUu[cu] = plus(rowUu[cu] ?? zero, y);
      return;
    }
    const ck = ix.inputIndex.get(col);
    if (ck !== undefined) rowUk[ck] = plus(rowUk[ck] ?? zero, y);
  };
}

function stampTwoTerminal<T>(stamp: Stamp<T>, a: string, b: string, y: T, neg: (x: T) => T): void {
  stamp(a, a, y);
  stamp(b, b, y);
  stamp(a, b, neg(y));
  stamp(b, a, neg(y));
}

/** Solves A x = b in place by Gaussian elimination with partial pivoting (complex). */
function solveComplex(a: Complex[][], b: Complex[]): Complex[] {
  const n = b.length;
  for (let k = 0; k < n; k++) {
    let piv = k;
    for (let i = k + 1; i < n; i++) if (Math.hypot(a[i]?.[k]?.re ?? 0, a[i]?.[k]?.im ?? 0) > Math.hypot(a[piv]?.[k]?.re ?? 0, a[piv]?.[k]?.im ?? 0)) piv = i;
    [a[k], a[piv]] = [a[piv] ?? [], a[k] ?? []];
    [b[k], b[piv]] = [b[piv] ?? complex(0), b[k] ?? complex(0)];
    const rk = a[k] ?? [];
    const p = rk[k] ?? complex(0);
    if (p.re === 0 && p.im === 0) throw new Error("mna: singular network");
    for (let i = k + 1; i < n; i++) {
      const ri = a[i] ?? [];
      const f = div(ri[k] ?? complex(0), p);
      for (let j = k; j < n; j++) ri[j] = sub(ri[j] ?? complex(0), mul(f, rk[j] ?? complex(0)));
      b[i] = sub(b[i] ?? complex(0), mul(f, b[k] ?? complex(0)));
    }
  }
  const x: Complex[] = Array.from({ length: n }, () => complex(0));
  for (let i = n - 1; i >= 0; i--) {
    let s = b[i] ?? complex(0);
    const ri = a[i] ?? [];
    for (let j = i + 1; j < n; j++) s = sub(s, mul(ri[j] ?? complex(0), x[j] ?? complex(0)));
    x[i] = div(s, ri[i] ?? complex(1));
  }
  return x;
}

/** Node voltages at frequencyHz for the given input phasors (one per net.inputs entry). */
export function acSolve(net: Netlist, frequencyHz: number, inputs: readonly Complex[]): Map<string, Complex> {
  if (inputs.length !== net.inputs.length) throw new Error(`mna: ${inputs.length} input phasors for ${net.inputs.length} inputs`);
  const ix = indexNodes(net);
  const n = ix.unknowns.length;
  const k = net.inputs.length;
  const uu = Array.from({ length: n }, () => Array.from({ length: n }, () => complex(0)));
  const uk = Array.from({ length: n }, () => Array.from({ length: k }, () => complex(0)));
  const stamp = stamper<Complex>(ix, uu, uk, add, complex(0));
  const neg = (x: Complex): Complex => complex(-x.re, -x.im);
  const w = 2 * Math.PI * frequencyHz;
  for (const e of net.conductances) stampTwoTerminal(stamp, e.a, e.b, complex(e.g), neg);
  for (const e of net.capacitors) stampTwoTerminal(stamp, e.a, e.b, complex(0, w * e.c), neg);
  for (const e of net.vccs) {
    stamp(e.from, e.control, complex(e.gm));
    stamp(e.to, e.control, complex(-e.gm));
  }
  const rhs = uu.map((_, r) => {
    let s = complex(0);
    for (let j = 0; j < k; j++) s = sub(s, mul(uk[r]?.[j] ?? complex(0), inputs[j] ?? complex(0)));
    return s;
  });
  const x = solveComplex(uu, rhs);
  const out = new Map<string, Complex>(net.inputs.map((name, i) => [name, inputs[i] ?? complex(0)]));
  ix.unknowns.forEach((name, i) => out.set(name, x[i] ?? complex(0)));
  out.set(GROUND, complex(0));
  return out;
}

function invertReal(a: number[][]): number[][] {
  const n = a.length;
  const m = a.map((row, i) => [...row, ...Array.from({ length: n }, (_, j) => (i === j ? 1 : 0))]);
  for (let k = 0; k < n; k++) {
    let piv = k;
    for (let i = k + 1; i < n; i++) if (Math.abs(m[i]?.[k] ?? 0) > Math.abs(m[piv]?.[k] ?? 0)) piv = i;
    [m[k], m[piv]] = [m[piv] ?? [], m[k] ?? []];
    const rk = m[k] ?? [];
    const p = rk[k] ?? 0;
    if (p === 0) throw new Error("mna: singular network");
    for (let j = 0; j < 2 * n; j++) rk[j] = (rk[j] ?? 0) / p;
    for (let i = 0; i < n; i++) {
      if (i === k) continue;
      const ri = m[i] ?? [];
      const f = ri[k] ?? 0;
      if (f !== 0) for (let j = 0; j < 2 * n; j++) ri[j] = (ri[j] ?? 0) - f * (rk[j] ?? 0);
    }
  }
  return m.map((row) => row.slice(n));
}

export interface TransientStepper {
  /** Advance one sample with the given input voltages (one per net.inputs entry). */
  step(inputs: Float64Array): void;
  /** A node's voltage after the last step. */
  index(node: string): number;
  voltages: Float64Array;
}

/** Trapezoidal-rule stepper at sampleRateHz, from rest (every node and capacitor at 0). */
export function transientStepper(net: Netlist, sampleRateHz: number): TransientStepper {
  const ix = indexNodes(net);
  const n = ix.unknowns.length;
  const k = net.inputs.length;
  const h = 1 / sampleRateHz;
  const uu = Array.from({ length: n }, () => Array.from({ length: n }, () => 0));
  const uk = Array.from({ length: n }, () => Array.from({ length: k }, () => 0));
  const stamp = stamper<number>(ix, uu, uk, (a, b) => a + b, 0);
  const neg = (x: number): number => -x;
  for (const e of net.conductances) stampTwoTerminal(stamp, e.a, e.b, e.g, neg);
  for (const e of net.capacitors) stampTwoTerminal(stamp, e.a, e.b, (2 * e.c) / h, neg);
  for (const e of net.vccs) {
    stamp(e.from, e.control, e.gm);
    stamp(e.to, e.control, -e.gm);
  }
  const inv = invertReal(uu);
  // Node of each capacitor terminal: [unknown index or -1, input index or -1].
  const caps = net.capacitors.map((e) => ({
    geq: (2 * e.c) / h,
    au: ix.index.get(e.a) ?? -1, ak: ix.inputIndex.get(e.a) ?? -1,
    bu: ix.index.get(e.b) ?? -1, bk: ix.inputIndex.get(e.b) ?? -1,
    vPrev: 0, iPrev: 0,
  }));
  const voltages = new Float64Array(n);
  const rhs = new Float64Array(n);
  const nodeV = (u: number, kk: number, inputs: Float64Array): number => (u >= 0 ? voltages[u] ?? 0 : kk >= 0 ? inputs[kk] ?? 0 : 0);
  return {
    voltages,
    index(node: string): number {
      const i = ix.index.get(node);
      if (i === undefined) throw new Error(`mna: ${node} is not an unknown node`);
      return i;
    },
    step(inputs: Float64Array): void {
      if (inputs.length !== k) throw new Error(`mna: ${inputs.length} inputs for ${k}`);
      for (let r = 0; r < n; r++) {
        let s = 0;
        const row = uk[r] ?? [];
        for (let j = 0; j < k; j++) s -= (row[j] ?? 0) * (inputs[j] ?? 0);
        rhs[r] = s;
      }
      for (const c of caps) {
        const j = c.geq * c.vPrev + c.iPrev;
        if (c.au >= 0) rhs[c.au] = (rhs[c.au] ?? 0) + j;
        if (c.bu >= 0) rhs[c.bu] = (rhs[c.bu] ?? 0) - j;
      }
      for (let r = 0; r < n; r++) {
        let s = 0;
        const row = inv[r] ?? [];
        for (let j = 0; j < n; j++) s += (row[j] ?? 0) * (rhs[j] ?? 0);
        voltages[r] = s;
      }
      for (const c of caps) {
        const v = nodeV(c.au, c.ak, inputs) - nodeV(c.bu, c.bk, inputs);
        const j = c.geq * c.vPrev + c.iPrev;
        c.iPrev = c.geq * v - j;
        c.vPrev = v;
      }
    },
  };
}

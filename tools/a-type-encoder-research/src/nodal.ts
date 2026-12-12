// A small complex nodal-analysis solver for linear small-signal networks: admittances
// between named nodes, voltage-controlled current sources, and one driven node held at 1 V.
// "gnd" is the reference. Every other named node is an unknown.
import { add, complex, div, mul, sub, abs, type Complex } from "@/analog";

export const GND = "gnd";

export class NodalNetwork {
  private readonly nodes: string[] = [];
  private readonly index = new Map<string, number>();
  private readonly admittances: Array<{ a: string; b: string; y: Complex }> = [];
  private readonly sources: Array<{ from: string; to: string; control: string; gm: number }> = [];

  constructor(private readonly driven: string) {}

  private node(name: string): void {
    if (name === GND || name === this.driven || this.index.has(name)) return;
    this.index.set(name, this.nodes.length);
    this.nodes.push(name);
  }

  /** An admittance y between nodes a and b. */
  admittance(a: string, b: string, y: Complex): this {
    if (a === b) throw new Error(`admittance from ${a} to itself`);
    this.node(a);
    this.node(b);
    this.admittances.push({ a, b, y });
    return this;
  }

  conductance(a: string, b: string, g: number): this {
    return this.admittance(a, b, complex(g));
  }

  /** A current gm·v(control) flowing out of node `from` into node `to` (through the source). */
  vccs(from: string, to: string, control: string, gm: number): this {
    this.node(from);
    this.node(to);
    this.node(control);
    this.sources.push({ from, to, control, gm });
    return this;
  }

  /** Node voltages with the driven node at 1 V. */
  solve(): ReadonlyMap<string, Complex> {
    const n = this.nodes.length;
    const m: Complex[][] = Array.from({ length: n }, () => Array.from({ length: n + 1 }, () => complex(0)));
    const at = (r: number, c: number): Complex => {
      const row = m[r];
      const v = row?.[c];
      if (row === undefined || v === undefined) throw new Error(`matrix index ${r},${c} out of range`);
      return v;
    };
    const put = (r: number, c: number, v: Complex): void => {
      const row = m[r];
      if (row === undefined) throw new Error(`matrix row ${r} out of range`);
      row[c] = v;
    };
    // Unknown index, or -1 for ground, or n for the driven node (its column is the RHS, negated).
    const col = (name: string): number => {
      if (name === GND) return -1;
      if (name === this.driven) return n;
      const i = this.index.get(name);
      if (i === undefined) throw new Error(`unknown node ${name}`);
      return i;
    };
    // KCL rows: sum of currents leaving each unknown node = 0. Driven-node terms go to the RHS.
    const stamp = (row: number, c: number, y: Complex): void => {
      if (row < 0 || row === n) return;
      if (c < 0) return;
      if (c === n) put(row, n, sub(at(row, n), y));
      else put(row, c, add(at(row, c), y));
    };
    for (const { a, b, y } of this.admittances) {
      const ia = col(a);
      const ib = col(b);
      stamp(ia, ia, y);
      stamp(ia, ib, mul(y, complex(-1)));
      stamp(ib, ib, y);
      stamp(ib, ia, mul(y, complex(-1)));
    }
    for (const { from, to, control, gm } of this.sources) {
      const ic = col(control);
      stamp(col(from), ic, complex(gm));
      stamp(col(to), ic, complex(-gm));
    }
    for (let k = 0; k < n; k++) {
      let pivot = k;
      for (let r = k + 1; r < n; r++) if (abs(at(r, k)) > abs(at(pivot, k))) pivot = r;
      if (abs(at(pivot, k)) === 0) throw new Error(`singular network at node ${this.nodes[k]}`);
      const rowK = m[k];
      const rowP = m[pivot];
      if (rowK === undefined || rowP === undefined) throw new Error("pivot row out of range");
      m[k] = rowP;
      m[pivot] = rowK;
      for (let r = k + 1; r < n; r++) {
        const f = div(at(r, k), at(k, k));
        for (let c = k; c <= n; c++) put(r, c, sub(at(r, c), mul(f, at(k, c))));
      }
    }
    const x: Complex[] = Array.from({ length: n }, () => complex(0));
    const solved = (i: number): Complex => {
      const v = x[i];
      if (v === undefined) throw new Error(`solution index ${i} out of range`);
      return v;
    };
    for (let r = n - 1; r >= 0; r--) {
      let acc = at(r, n);
      for (let c = r + 1; c < n; c++) acc = sub(acc, mul(at(r, c), solved(c)));
      x[r] = div(acc, at(r, r));
    }
    const out = new Map<string, Complex>([[this.driven, complex(1)]]);
    this.nodes.forEach((name, i) => out.set(name, solved(i)));
    return out;
  }
}

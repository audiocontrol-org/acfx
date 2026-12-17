// The C++ lab's generated summing-network tables (plan
// docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md, Task 2, decision 5(a)). Part of
// scripts/cpp-reference.ts, the one addition to the frozen reference.
//
// The block model steps its two linear summing networks with mna.ts's transientStepper: the
// inverse of the nodal matrix with every capacitor at 2C/h, the input matrix, and per capacitor
// the history geq·vPrev + iPrev. Those are private to transientStepper's closure, so this script
// repeats its construction (indexNodes, the stamps, invertReal) operation for operation, and
// before printing anything it asserts that stepping the printed tables (parsed back from their
// 17-digit text) reproduces transientStepper's own voltages bit for bit over 1000 samples of
// seeded random inputs, for every network, configuration and rate.
import { BANDS_ON } from "@/c3-measure";
import { GROUND, transientStepper, type Netlist } from "@/mna";
import { additionNetlist, lineNetlist } from "@/summing-network";
import { GENERATED_RATES_HZ, NumberLog } from "./cpp-reference-tables";

/** A configuration's class (core effect design decision 5, design record §5a). */
type LineConfigurationClass = "hardwareReference" | "estimated";

/** The seven line-network configurations of the lab (decision 5): stock, studio trick, all off, each band alone. */
const LAB_CONFIGURATIONS: readonly { id: string; bandsOn: readonly boolean[] }[] = [
  { id: "stock", bandsOn: BANDS_ON.stock },
  { id: "studioTrick", bandsOn: BANDS_ON["studio-trick"] },
  { id: "allOff", bandsOn: BANDS_ON["all-off"] },
  ...[0, 1, 2, 3].map((i) => ({ id: `band${i + 1}Alone`, bandsOn: [0, 1, 2, 3].map((j) => j === i) })),
];

/** The other nine band combinations (core effect plan, Task 2), by the number of bands on, then in band order. */
const OTHER_CONFIGURATIONS: readonly { id: string; bandsOn: readonly boolean[] }[] = Array.from({ length: 16 }, (_, m) =>
  [0, 1, 2, 3].map((b) => ((m >> (3 - b)) & 1) === 1),
)
  .filter((on) => !LAB_CONFIGURATIONS.some((c) => c.bandsOn.every((x, i) => x === on[i])))
  .map((on) => ({ id: `bands${on.map((x, i) => (x ? String(i + 1) : "")).join("")}`, bandsOn: on }))
  .sort((a, b) => a.id.length - b.id.length || a.id.localeCompare(b.id));

/**
 * Every band combination (core effect design decision 5): the lab's seven first, in their order (their
 * indices are unchanged), then the other nine. Each line network follows the band-off rule
 * (block-model.md "The band-off rule": an off band's Rn09 removed, the line load kept: lineNetlist).
 * Stock (all on) is the hardware-reference baseline; every other combination is Estimated, the studio
 * trick included.
 */
export const LINE_CONFIGURATIONS: readonly { id: string; bandsOn: readonly boolean[]; class: LineConfigurationClass }[] = [
  ...LAB_CONFIGURATIONS,
  ...OTHER_CONFIGURATIONS,
].map((c) => ({ ...c, class: c.id === "stock" ? "hardwareReference" : "estimated" }));
if (LINE_CONFIGURATIONS.length !== 16) throw new Error(`summing tables: ${LINE_CONFIGURATIONS.length} line configurations, not 16`);

interface Capacitor {
  geq: number;
  au: number;
  ak: number;
  bu: number;
  bk: number;
}

interface Operator {
  unknowns: string[];
  inputs: number;
  inverse: number[][];
  inputMatrix: number[][];
  capacitors: Capacitor[];
}

/** transientStepper's construction (mna.ts), repeated operation for operation. */
function buildOperator(net: Netlist, sampleRateHz: number): Operator {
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
  const n = unknowns.length;
  const k = net.inputs.length;
  const h = 1 / sampleRateHz;
  const uu = Array.from({ length: n }, () => Array.from({ length: n }, () => 0));
  const uk = Array.from({ length: n }, () => Array.from({ length: k }, () => 0));
  const stamp = (row: string, col: string, y: number): void => {
    const r = index.get(row);
    if (r === undefined) return;
    const rowUu = uu[r];
    const rowUk = uk[r];
    if (rowUu === undefined || rowUk === undefined) throw new Error(`summing tables: row ${row} out of range`);
    const cu = index.get(col);
    if (cu !== undefined) {
      rowUu[cu] = (rowUu[cu] ?? 0) + y;
      return;
    }
    const ck = inputIndex.get(col);
    if (ck !== undefined) rowUk[ck] = (rowUk[ck] ?? 0) + y;
  };
  const two = (a: string, b: string, y: number): void => {
    stamp(a, a, y);
    stamp(b, b, y);
    stamp(a, b, -y);
    stamp(b, a, -y);
  };
  for (const e of net.conductances) two(e.a, e.b, e.g);
  for (const e of net.capacitors) two(e.a, e.b, (2 * e.c) / h);
  for (const e of net.vccs) {
    stamp(e.from, e.control, e.gm);
    stamp(e.to, e.control, -e.gm);
  }
  return {
    unknowns,
    inputs: k,
    inverse: invertReal(uu),
    inputMatrix: uk,
    capacitors: net.capacitors.map((e) => ({
      geq: (2 * e.c) / h,
      au: index.get(e.a) ?? -1, ak: inputIndex.get(e.a) ?? -1,
      bu: index.get(e.b) ?? -1, bk: inputIndex.get(e.b) ?? -1,
    })),
  };
}

/** mna.ts's invertReal, repeated. */
function invertReal(a: number[][]): number[][] {
  const n = a.length;
  const m = a.map((row, i) => [...row, ...Array.from({ length: n }, (_, j) => (i === j ? 1 : 0))]);
  for (let k = 0; k < n; k++) {
    let piv = k;
    for (let i = k + 1; i < n; i++) if (Math.abs(m[i]?.[k] ?? 0) > Math.abs(m[piv]?.[k] ?? 0)) piv = i;
    [m[k], m[piv]] = [m[piv] ?? [], m[k] ?? []];
    const rk = m[k] ?? [];
    const p = rk[k] ?? 0;
    if (p === 0) throw new Error("summing tables: singular network");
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

const at = (xs: ArrayLike<number>, i: number, what: string): number => {
  const v = xs[i];
  if (v === undefined) throw new Error(`summing tables: no ${what}[${i}]`);
  return v;
};

/** Steps an operator as the C++ lab will, in transientStepper's order of operations. */
function operatorStepper(op: Operator): (inputs: Float64Array) => Float64Array {
  const n = op.unknowns.length;
  const v = new Float64Array(n);
  const rhs = new Float64Array(n);
  const vPrev = new Float64Array(op.capacitors.length);
  const iPrev = new Float64Array(op.capacitors.length);
  const node = (u: number, kk: number, inputs: Float64Array): number => (u >= 0 ? at(v, u, "v") : kk >= 0 ? at(inputs, kk, "input") : 0);
  return (inputs) => {
    for (let r = 0; r < n; r++) {
      let s = 0;
      const row = op.inputMatrix[r] ?? [];
      for (let j = 0; j < op.inputs; j++) s -= at(row, j, "inputMatrix") * at(inputs, j, "input");
      rhs[r] = s;
    }
    op.capacitors.forEach((c, i) => {
      const j = c.geq * at(vPrev, i, "vPrev") + at(iPrev, i, "iPrev");
      if (c.au >= 0) rhs[c.au] = at(rhs, c.au, "rhs") + j;
      if (c.bu >= 0) rhs[c.bu] = at(rhs, c.bu, "rhs") - j;
    });
    for (let r = 0; r < n; r++) {
      let s = 0;
      const row = op.inverse[r] ?? [];
      for (let j = 0; j < n; j++) s += at(row, j, "inverse") * at(rhs, j, "rhs");
      v[r] = s;
    }
    op.capacitors.forEach((c, i) => {
      const volts = node(c.au, c.ak, inputs) - node(c.bu, c.bk, inputs);
      const j = c.geq * at(vPrev, i, "vPrev") + at(iPrev, i, "iPrev");
      iPrev[i] = c.geq * volts - j;
      vPrev[i] = volts;
    });
    return v;
  };
}

/** A seeded generator (mulberry32) of values in [-1, 1). */
function seeded(seed: number): () => number {
  let s = seed >>> 0;
  return () => {
    s = (s + 0x6d2b79f5) >>> 0;
    let t = s;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return (((t ^ (t >>> 14)) >>> 0) / 4294967296) * 2 - 1;
  };
}

const CHECK_SAMPLES = 1000;

/** The operator parsed back from its printed text, stepped against transientStepper bit for bit. */
function checkAgainstStepper(net: Netlist, sampleRateHz: number, printed: Operator, what: string): void {
  const reference = transientStepper(net, sampleRateHz);
  const ours = operatorStepper(printed);
  const random = seeded(0x5eed);
  const inputs = new Float64Array(net.inputs.length);
  for (let s = 0; s < CHECK_SAMPLES; s++) {
    for (let j = 0; j < inputs.length; j++) inputs[j] = random();
    reference.step(inputs);
    const v = ours(inputs);
    printed.unknowns.forEach((name, i) => {
      const want = at(reference.voltages, reference.index(name), "reference");
      const got = at(v, i, "voltage");
      if (!Object.is(want, got)) throw new Error(`summing tables: ${what} node ${name} at sample ${s}: tables give ${got}, transientStepper ${want}`);
    });
  }
}

/** The operator with every number replaced by its value parsed from the printed 17-digit text. */
function viaText(op: Operator): Operator {
  const t = (x: number): number => {
    const text = Object.is(x, -0) ? "-0" : x.toPrecision(17);
    return Number(text);
  };
  return {
    unknowns: op.unknowns,
    inputs: op.inputs,
    inverse: op.inverse.map((r) => r.map(t)),
    inputMatrix: op.inputMatrix.map((r) => r.map(t)),
    capacitors: op.capacitors.map((c) => ({ ...c, geq: t(c.geq) })),
  };
}

interface Sizes {
  nodes: number;
  inputs: number;
  capacitors: number;
}

function tableInit(log: NumberLog, op: Operator, sizes: Sizes, what: string, indent: string): string {
  const n = op.unknowns.length;
  const idx = (name: string): number => op.unknowns.indexOf(name);
  const row = (xs: readonly number[], w: string): string => `{${xs.map((x, i) => log.real(x, `${w}[${i}]`)).join(", ")}}`;
  const lines: string[] = [
    `${indent}{  // ${what}; unknowns: ${op.unknowns.join(", ")}`,
    `${indent}    ${log.int(n, `${what} nodes`)}, ${log.int(op.inputs, `${what} inputs`)}, ${log.int(op.capacitors.length, `${what} capacitors`)},`,
    `${indent}    {  // inverse`,
    ...op.inverse.map((r, i) => `${indent}        ${row(r, `${what} inverse[${i}]`)},`),
    `${indent}    },`,
    `${indent}    {  // inputMatrix`,
    ...op.inputMatrix.map((r, i) => `${indent}        ${row(r, `${what} inputMatrix[${i}]`)},`),
    `${indent}    },`,
    `${indent}    {  // capacitors: geq, a unknown, a input, b unknown, b input`,
    ...op.capacitors.map((c, i) =>
      `${indent}        {${log.real(c.geq, `${what} geq[${i}]`)}, ${[c.au, c.ak, c.bu, c.bk].map((x) => log.int(x, `${what} terminal`)).join(", ")}},`),
    `${indent}    },`,
    `${indent}    ${["line", "pin8", "tp61"].map((name) => log.int(idx(name), `${what} ${name}`)).join(", ")},  // line, pin8, tp61 (−1: not in this network)`,
    `${indent}},`,
  ];
  if (n > sizes.nodes || op.inputs > sizes.inputs || op.capacitors.length > sizes.capacitors) throw new Error(`summing tables: ${what} exceeds the table sizes`);
  return lines.join("\n");
}

interface RateOperators {
  fs: number;
  additionOp: Operator;
  lines: { id: string; op: Operator }[];
}

const operatorsByRate: Map<number, RateOperators> = new Map();

/** One rate's operators, built and checked against transientStepper once. */
function operatorsAt(fs: number): RateOperators {
  const hit = operatorsByRate.get(fs);
  if (hit !== undefined) return hit;
  const addition = additionNetlist();
  const additionOp = viaText(buildOperator(addition, fs));
  checkAgainstStepper(addition, fs, additionOp, `${fs} Hz addition network`);
  const lines = LINE_CONFIGURATIONS.map((cfg) => {
    const net = lineNetlist(cfg.bandsOn);
    const op = viaText(buildOperator(net, fs));
    checkAgainstStepper(net, fs, op, `${fs} Hz line network ${cfg.id}`);
    return { id: cfg.id, op };
  });
  const r = { fs, additionOp, lines };
  operatorsByRate.set(fs, r);
  return r;
}

/** The table sizes: the largest network over every rate. */
function tableSizes(): Sizes {
  const all = GENERATED_RATES_HZ.map(operatorsAt).flatMap((r) => [r.additionOp, ...r.lines.map((l) => l.op)]);
  return {
    nodes: Math.max(...all.map((o) => o.unknowns.length)),
    inputs: Math.max(...all.map((o) => o.inputs)),
    capacitors: Math.max(...all.map((o) => o.capacitors.length)),
  };
}

/** The per-rate summing header's file name, named by rate. */
export const summingRateFile = (sampleRateHz: number): string => `a-type-encoder-summing-tables-${sampleRateHz}.h`;

/** The per-rate summing table's C++ name. */
const summingRateName = (sampleRateHz: number): string => `kSummingTables${sampleRateHz}Hz`;

/** a-type-encoder-summing-table-types.h: the operator types, sizes and line configurations. */
export function summingTableTypesBody(log: NumberLog): string {
  const sizes = tableSizes();
  return [
    "// One linear network's trapezoidal step operator (mna.ts transientStepper). Per sample, with",
    "// inputs u (the network's input voltages, in its input order):",
    "//   rhs[r] = 0; then rhs[r] -= inputMatrix[r][j]·u[j] for j = 0..inputs−1;",
    "//   for each capacitor in order: J = geq·vPrev + iPrev; rhs[aUnknown] += J, rhs[bUnknown] −= J",
    "//     (each where the index is ≥ 0);",
    "//   v[r] = 0; then v[r] += inverse[r][j]·rhs[j] for j = 0..nodes−1;",
    "//   for each capacitor in order: vc = v(a) − v(b), a terminal's voltage being v[unknown] if",
    "//     ≥ 0, else u[input] if ≥ 0, else 0 (ground); iPrev = geq·vc − (geq·vPrev + iPrev); vPrev = vc.",
    "// Every capacitor starts at vPrev = iPrev = 0 (rest). Entries past a table's own sizes are zero.",
    "// The sizes are the largest network over every generated rate.",
    `inline constexpr int kMaxSummingNodes = ${log.int(sizes.nodes, "kMaxSummingNodes")};`,
    `inline constexpr int kMaxSummingInputs = ${log.int(sizes.inputs, "kMaxSummingInputs")};`,
    `inline constexpr int kMaxSummingCapacitors = ${log.int(sizes.capacitors, "kMaxSummingCapacitors")};`,
    "",
    "struct SummingCapacitor {",
    "    double geq;  // 2C/h",
    "    int aUnknown, aInput, bUnknown, bInput;  // terminal a and b: unknown index, input index, or −1",
    "};",
    "",
    "struct SummingTable {",
    "    int nodes, inputs, capacitorCount;",
    "    double inverse[kMaxSummingNodes][kMaxSummingNodes];",
    "    double inputMatrix[kMaxSummingNodes][kMaxSummingInputs];",
    "    SummingCapacitor capacitors[kMaxSummingCapacitors];",
    "    int line, pin8, tp61;  // unknown indices of these nodes, −1 where the network has none",
    "};",
    "",
    "// The line network's inputs are y1..y4 (the band outputs, an off band's input unconnected); the",
    "// addition network's one input is the line (summing-network.ts lineNetlist, additionNetlist).",
    `inline constexpr int kLineConfigurationCount = ${log.int(LINE_CONFIGURATIONS.length, "kLineConfigurationCount")};`,
    "// Configurations, in table order (kLineConfigurationIds): the lab's seven (stock, the studio",
    "// trick, all off, each band alone), then the other nine band combinations. Each follows the",
    "// band-off rule (block-model.md: an off band's Rn09 removed, the line load kept).",
    "inline constexpr bool kLineConfigurationBandsOn[kLineConfigurationCount][4] = {",
    ...LINE_CONFIGURATIONS.map((c) => `    {${c.bandsOn.map((on) => (on ? "true" : "false")).join(", ")}},  // ${c.id}`),
    "};",
    "inline constexpr const char* kLineConfigurationIds[kLineConfigurationCount] = {",
    ...LINE_CONFIGURATIONS.map((c) => `    "${c.id}",`),
    "};",
    "",
    "// A configuration's class (core effect design decision 5, design record §5a): stock (all on) is",
    "// the hardware-reference baseline; every other combination is Estimated, the studio trick included.",
    "enum class LineConfigurationClass { hardwareReference, estimated };",
    "inline constexpr LineConfigurationClass kLineConfigurationClasses[kLineConfigurationCount] = {",
    ...LINE_CONFIGURATIONS.map((c) => `    LineConfigurationClass::${c.class},  // ${c.id}`),
    "};",
    "",
    "struct RateSummingTables {",
    "    double sampleRateHz;",
    "    SummingTable addition;",
    "    SummingTable line[kLineConfigurationCount];",
    "};",
  ].join("\n");
}

/** a-type-encoder-summing-tables-<rate>.h: one rate's addition and line networks. */
export function summingRateBody(log: NumberLog, fs: number): string {
  const sizes = tableSizes();
  const r = operatorsAt(fs);
  const out: string[] = [`inline constexpr RateSummingTables ${summingRateName(fs)} = {`];
  out.push(`        ${log.real(r.fs, `summing rate ${r.fs}`)},  // sample rate, Hz`);
  out.push(tableInit(log, r.additionOp, sizes, `${r.fs} Hz addition network`, "        "));
  out.push("        {");
  for (const l of r.lines) out.push(tableInit(log, l.op, sizes, `${r.fs} Hz line network ${l.id}`, "            "));
  out.push("        },", "};");
  return out.join("\n");
}

/** a-type-encoder-summing-tables.h: the index over the per-rate headers. */
export function summingIndexBody(log: NumberLog): string {
  return [
    "// The generated rates' summing tables, ascending (one header per rate, included above).",
    `inline constexpr int kSummingRateCount = ${log.int(GENERATED_RATES_HZ.length, "kSummingRateCount")};`,
    "inline constexpr RateSummingTables kSummingTables[kSummingRateCount] = {",
    ...GENERATED_RATES_HZ.map((r) => `    ${summingRateName(r)},`),
    "};",
  ].join("\n");
}

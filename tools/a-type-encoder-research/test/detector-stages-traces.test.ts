import { afterAll, describe, expect, test } from "bun:test";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { DETECTOR_STAGES_DIR } from "@/fixtures";
import { TRACE_NODES, loadDetectorStagesTraces, traceFor, type TraceNode } from "@/detector-stages-traces";

const TRACES_PATH = join(DETECTOR_STAGES_DIR, "detector-stages-traces.json");

const made: string[] = [];
/** A temporary directory, removed after the file's tests. */
function tempDir(): string {
  const dir = mkdtempSync(join(tmpdir(), "dst-"));
  made.push(dir);
  return dir;
}
afterAll(() => {
  for (const dir of made) rmSync(dir, { recursive: true, force: true });
});

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

/** The vendored traces file, parsed, as a plain record for building altered copies. */
function rawTraces(): { root: Record<string, unknown>; entries: Record<string, unknown>[] } {
  const raw: unknown = JSON.parse(readFileSync(TRACES_PATH, "utf8"));
  if (!isRecord(raw)) throw new Error("bad traces file");
  const traces = raw["traces"];
  if (!Array.isArray(traces)) throw new Error("traces file has no traces array");
  const entries = traces.map((e: unknown, i: number) => {
    if (!isRecord(e)) throw new Error(`trace ${i} is not an object`);
    return e;
  });
  return { root: raw, entries };
}

/** Writes a copy of the traces file with the given top-level fields replaced. */
function writeCopy(fields: Record<string, unknown>): string {
  const { root } = rawTraces();
  const p = join(tempDir(), "traces.json");
  writeFileSync(p, JSON.stringify({ ...root, ...fields }));
  return p;
}

/** The first entry of the vendored file, with its number arrays as plain arrays. */
function firstEntry(): Record<string, unknown> {
  const e = rawTraces().entries[0];
  if (e === undefined) throw new Error("traces file is empty");
  return e;
}

function numbers(v: unknown, what: string): number[] {
  if (!Array.isArray(v)) throw new Error(`${what} is not an array`);
  return v.map((x: unknown, i: number) => {
    if (typeof x !== "number") throw new Error(`${what}[${i}] is not a number`);
    return x;
  });
}

describe("detector-stages traces", () => {
  test("traces load: 16 entries, 9 nodes, 1280 samples each, uniform at 64 points per cycle", () => {
    const traces = loadDetectorStagesTraces(TRACES_PATH);
    expect(traces.length).toBe(16);
    expect(TRACE_NODES.length).toBe(9);
    for (const t of traces) {
      expect(Object.keys(t.volts).sort()).toEqual([...TRACE_NODES].sort());
      expect(Object.keys(t.nodeMap).sort()).toEqual([...TRACE_NODES].sort());
      expect(t.timebaseSeconds.length).toBe(1280);
      for (const node of TRACE_NODES) expect(t.volts[node].length).toBe(1280);
      for (let i = 1; i < t.timebaseSeconds.length; i++) {
        const step = (t.timebaseSeconds[i] ?? Number.NaN) - (t.timebaseSeconds[i - 1] ?? Number.NaN);
        expect(Math.abs(step * 64000 - 1)).toBeLessThan(1e-9);
      }
      expect(t.timebaseSeconds[1279]).toBeCloseTo(t.stopSeconds, 12);
      expect(t.run === "zero-signal").toBe(t.inputDbv === null);
    }
    const levels = traces.map((t) => `${t.band}:${t.inputDbv === null ? "zero" : t.inputDbv}`).sort();
    const expected: string[] = [];
    for (const band of [1, 2, 3, 4]) for (const l of ["zero", -45, -40, -30]) expected.push(`${band}:${l}`);
    expect(levels).toEqual(expected.sort());
  });

  test("a traces file of another format is refused", () => {
    const p = writeCopy({ format: "cat22-reference-curve" });
    expect(() => loadDetectorStagesTraces(p)).toThrow(/format must be "cat22-detector-stages-traces", found "cat22-reference-curve"/);
  });

  test("a non-uniform timebase is refused", () => {
    const e = firstEntry();
    const tb = numbers(e["timebaseSeconds"], "timebaseSeconds");
    // 1e-12 s is about 6.4e-8 of the 1/64000 s step: above the 1e-9 tolerance, far below any visible error.
    tb[100] = (tb[100] ?? 0) + 1e-12;
    const p = writeCopy({ traces: [{ ...e, timebaseSeconds: tb }] });
    expect(() => loadDetectorStagesTraces(p)).toThrow(/traces\[0\]\.timebaseSeconds is not uniform at 64 points per cycle: step 10[01] /);
  });

  test("traces with another validation class are refused", () => {
    const { root } = rawTraces();
    const prov = root["provenance"];
    if (!isRecord(prov)) throw new Error("no provenance");
    const p = writeCopy({ provenance: { ...prov, validationClass: "fitting data (not an acceptance curve)" } });
    expect(() => loadDetectorStagesTraces(p)).toThrow(
      /provenance\.validationClass must be "diagnostic \(not fitting data, not an acceptance curve\)"/,
    );
  });

  test("a missing node is refused, naming it", () => {
    const e = firstEntry();
    const volts = e["volts"];
    if (!isRecord(volts)) throw new Error("no volts");
    const stripped = Object.fromEntries(Object.entries(volts).filter(([k]) => k !== "follower"));
    const p = writeCopy({ traces: [{ ...e, volts: stripped }] });
    expect(() => loadDetectorStagesTraces(p)).toThrow(/follower/);
  });

  test("unequal lengths are refused, naming the node", () => {
    const e = firstEntry();
    const volts = e["volts"];
    if (!isRecord(volts)) throw new Error("no volts");
    const short = numbers(volts["rectifier"], "rectifier").slice(1);
    const p = writeCopy({ traces: [{ ...e, volts: { ...volts, rectifier: short } }] });
    expect(() => loadDetectorStagesTraces(p)).toThrow(/rectifier/);
  });

  test("traceFor selects by band and level, and a reordered file gives the same trace", () => {
    const traces = loadDetectorStagesTraces(TRACES_PATH);
    const t = traceFor(traces, 2, -40);
    expect(t.band).toBe(2);
    expect(t.inputDbv).toBe(-40);
    expect(t.run).toBe("driven");
    const zero = traceFor(traces, 3, null);
    expect(zero.band).toBe(3);
    expect(zero.run).toBe("zero-signal");

    const { entries } = rawTraces();
    const p = writeCopy({ traces: [...entries].reverse() });
    const reordered = loadDetectorStagesTraces(p);
    const r = traceFor(reordered, 2, -40);
    expect(r.nodeMap).toEqual(t.nodeMap);
    for (const node of TRACE_NODES) expect(r.volts[node]).toEqual(t.volts[node]);
    expect(r.timebaseSeconds).toEqual(t.timebaseSeconds);
  });

  test("traceFor throws on no trace and on more than one", () => {
    const traces = loadDetectorStagesTraces(TRACES_PATH);
    expect(() => traceFor(traces, 2, -20)).toThrow(/band 2/);
    const t = traceFor(traces, 1, -45);
    expect(() => traceFor([...traces, t], 1, -45)).toThrow(/more than one/);
  });

  test("each band's node map names its own nets", () => {
    const traces = loadDetectorStagesTraces(TRACES_PATH);
    const expected: Record<1 | 2 | 3 | 4, Partial<Record<TraceNode, string>>> = {
      1: { rectifier: "tp67", preIntegrator: "tp66", follower: "tp65", control: "tp75" },
      2: { rectifier: "tp40", preIntegrator: "tp39", follower: "tp38", control: "tp48" },
      3: { rectifier: "tp21", preIntegrator: "tp20", follower: "tp19", control: "tp29" },
      4: { rectifier: "tp3", preIntegrator: "tp1", follower: "tp2", control: "tp11" },
    };
    for (const t of traces) {
      const want = expected[t.band];
      for (const [node, net] of Object.entries(want)) {
        expect(Object.entries(t.nodeMap).find(([k]) => k === node)?.[1]).toBe(net);
      }
    }
  });
});

/**
 * Loader for the vendored CAT22 detector-stages replay traces
 * (tests/fixtures/a-type-encoder/detector-stages/detector-stages-traces.json, see VENDORED.md there).
 *
 * The file has its own format ("cat22-detector-stages-traces"), not the curve-fixture format: one
 * entry per band and run, each the last 20 cycles before the run's stop on one uniform timebase of
 * 64 points per cycle at 1 kHz, for nine named nodes. Anything else is refused, naming what is wrong.
 */
import { readFileSync } from "node:fs";
import { isBand, type Band } from "@/detector";
import { DETECTOR_STAGES_VALIDATION_CLASS } from "@/fixtures";

export const DETECTOR_STAGES_TRACES_FORMAT = "cat22-detector-stages-traces";

/** The traces' sample step: 64 points per cycle at 1000 Hz. */
export const TRACE_STEP_SECONDS = 1 / 64000;

/** Relative tolerance on each timebase step against TRACE_STEP_SECONDS. */
const STEP_RELATIVE_TOLERANCE = 1e-9;

export type TraceNode =
  | "compressorInput"
  | "compressorOutput"
  | "mix"
  | "splitterCollector"
  | "splitterEmitter"
  | "rectifier"
  | "preIntegrator"
  | "follower"
  | "control";

export const TRACE_NODES: readonly TraceNode[] = [
  "compressorInput",
  "compressorOutput",
  "mix",
  "splitterCollector",
  "splitterEmitter",
  "rectifier",
  "preIntegrator",
  "follower",
  "control",
];

export interface StageTrace {
  band: Band;
  run: "zero-signal" | "driven";
  inputDbv: number | null;
  stopSeconds: number;
  settled: boolean;
  launchCommit: string;
  timebaseSeconds: Float64Array;
  nodeMap: Record<TraceNode, string>;
  volts: Record<TraceNode, Float64Array>;
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function fail(file: string, where: string, problem: string): never {
  throw new Error(`Invalid detector-stages traces ${file}: ${where} ${problem}`);
}

function field(file: string, obj: Record<string, unknown>, name: string, where: string): unknown {
  if (!(name in obj)) fail(file, `${where}${name}`, "is missing");
  return obj[name];
}

function finiteNumber(file: string, obj: Record<string, unknown>, name: string, where: string): number {
  const v = field(file, obj, name, where);
  if (typeof v !== "number" || !Number.isFinite(v)) fail(file, `${where}${name}`, "must be a finite number");
  return v;
}

function samples(file: string, v: unknown, where: string): Float64Array {
  if (!Array.isArray(v)) return fail(file, where, "must be an array of numbers");
  const out = new Float64Array(v.length);
  v.forEach((x: unknown, i: number) => {
    if (typeof x !== "number" || !Number.isFinite(x)) fail(file, `${where}[${i}]`, "must be a finite number");
    out[i] = x;
  });
  return out;
}

/** Reads one entry per trace node from `obj`, refusing a missing node by name. */
function perNode<T>(
  file: string,
  obj: unknown,
  where: string,
  read: (v: unknown, at: string) => T,
): Record<TraceNode, T> {
  if (!isRecord(obj)) return fail(file, where, "must be an object");
  const one = (node: TraceNode): T => read(field(file, obj, node, `${where}.`), `${where}.${node}`);
  return {
    compressorInput: one("compressorInput"),
    compressorOutput: one("compressorOutput"),
    mix: one("mix"),
    splitterCollector: one("splitterCollector"),
    splitterEmitter: one("splitterEmitter"),
    rectifier: one("rectifier"),
    preIntegrator: one("preIntegrator"),
    follower: one("follower"),
    control: one("control"),
  };
}

function checkTimebase(file: string, tb: Float64Array, where: string): void {
  if (tb.length < 2) fail(file, where, "must hold at least two samples");
  for (let i = 1; i < tb.length; i++) {
    const step = (tb[i] ?? Number.NaN) - (tb[i - 1] ?? Number.NaN);
    if (!(Math.abs(step / TRACE_STEP_SECONDS - 1) <= STEP_RELATIVE_TOLERANCE)) {
      fail(file, where, `is not uniform at 64 points per cycle: step ${i} is ${step} s, expected ${TRACE_STEP_SECONDS} s`);
    }
  }
}

function parseEntry(file: string, v: unknown, where: string): StageTrace {
  if (!isRecord(v)) return fail(file, where, "must be an object");
  const p = `${where}.`;
  const bandValue = finiteNumber(file, v, "band", p);
  if (!isBand(bandValue)) return fail(file, `${p}band`, "must be 1, 2, 3 or 4");
  const run = field(file, v, "run", p);
  if (run !== "zero-signal" && run !== "driven") return fail(file, `${p}run`, 'must be "zero-signal" or "driven"');
  const level = field(file, v, "inputDbv", p);
  if (run === "zero-signal" && level !== null) return fail(file, `${p}inputDbv`, "must be null for the zero-signal run");
  if (run === "driven" && (typeof level !== "number" || !Number.isFinite(level))) {
    return fail(file, `${p}inputDbv`, "must be a finite number for a driven run");
  }
  const inputDbv = typeof level === "number" ? level : null;
  const settled = field(file, v, "settled", p);
  if (typeof settled !== "boolean") return fail(file, `${p}settled`, "must be a boolean");
  const launchCommit = field(file, v, "launchCommit", p);
  if (typeof launchCommit !== "string") return fail(file, `${p}launchCommit`, "must be a string");
  const timebaseSeconds = samples(file, field(file, v, "timebaseSeconds", p), `${p}timebaseSeconds`);
  checkTimebase(file, timebaseSeconds, `${p}timebaseSeconds`);
  const nodeMap = perNode(file, field(file, v, "nodeMap", p), `${p}nodeMap`, (x, at) => {
    if (typeof x !== "string" || x.length === 0) return fail(file, at, "must be a non-empty string");
    return x;
  });
  const volts = perNode(file, field(file, v, "volts", p), `${p}volts`, (x, at) => samples(file, x, at));
  for (const node of TRACE_NODES) {
    if (volts[node].length !== timebaseSeconds.length) {
      fail(file, `${p}volts.${node}`, `has ${volts[node].length} samples, timebaseSeconds has ${timebaseSeconds.length}`);
    }
  }
  return {
    band: bandValue,
    run,
    inputDbv,
    stopSeconds: finiteNumber(file, v, "stopSeconds", p),
    settled,
    launchCommit,
    timebaseSeconds,
    nodeMap,
    volts,
  };
}

/** Loads the replay traces, refusing another format or validation class, a missing node, unequal lengths or a non-uniform timebase. */
export function loadDetectorStagesTraces(path: string): readonly StageTrace[] {
  const parsed: unknown = JSON.parse(readFileSync(path, "utf8"));
  if (!isRecord(parsed)) return fail(path, "(root)", "must be an object");
  const format = field(path, parsed, "format", "");
  if (format !== DETECTOR_STAGES_TRACES_FORMAT) {
    return fail(path, "format", `must be "${DETECTOR_STAGES_TRACES_FORMAT}", found ${JSON.stringify(format)}`);
  }
  const curve = field(path, parsed, "curve", "");
  if (curve !== "detector-stages") return fail(path, "curve", `must be "detector-stages", found ${JSON.stringify(curve)}`);
  const provenance = field(path, parsed, "provenance", "");
  if (!isRecord(provenance)) return fail(path, "provenance", "must be an object");
  const validationClass = field(path, provenance, "validationClass", "provenance.");
  if (validationClass !== DETECTOR_STAGES_VALIDATION_CLASS) {
    return fail(path, "provenance.validationClass", `must be "${DETECTOR_STAGES_VALIDATION_CLASS}", found ${JSON.stringify(validationClass)}`);
  }
  const traces = field(path, parsed, "traces", "");
  if (!Array.isArray(traces)) return fail(path, "traces", "must be an array");
  return traces.map((e: unknown, i: number) => parseEntry(path, e, `traces[${i}]`));
}

/** The one trace for `band` at `inputDbv` (null: the zero-signal run); throws on none or more than one. */
export function traceFor(traces: readonly StageTrace[], band: Band, inputDbv: number | null): StageTrace {
  const found = traces.filter((t) => t.band === band && t.inputDbv === inputDbv);
  const what = `band ${band} at ${inputDbv === null ? "zero signal" : `${inputDbv} dBV`}`;
  if (found.length > 1) throw new Error(`more than one detector-stages trace for ${what} (${found.length})`);
  const [only] = found;
  if (only === undefined) throw new Error(`no detector-stages trace for ${what}`);
  return only;
}

// A disk cache of optimised designs, so a long selection run can be relaunched and the tests
// can reuse the report's designs. The key is the full input (the transfer function's
// coefficients, the sample rate and every design option) plus a hash of the code that designs
// (src/sos-design.ts and its @/ import closure, by name and bytes), so an entry can only be
// reused for exactly the computation that produced it; a change to the model, the options or
// the designing code misses. Delete .design-cache.json to force recomputation.
import { createHash } from "node:crypto";
import { existsSync, readFileSync, renameSync, writeFileSync } from "node:fs";
import { basename, resolve } from "node:path";
import type { TransferFunction } from "@/analog";
import type { DigitalFilter } from "@/digital";
import { designSections, type DesignOptions } from "@/sos-design";

export const DESIGN_CACHE_PATH: string = resolve(import.meta.dir, "../.design-cache.json");

const SRC_DIR = resolve(import.meta.dir);
const PRODUCER_ROOT = resolve(SRC_DIR, "sos-design.ts");
const AT_IMPORT = /\bfrom\s+"@\/([^"]+)"|\bimport\s+"@\/([^"]+)"/g;

/** src/sos-design.ts and every src module it imports through @/, transitively, sorted. */
export function designProducerFiles(): readonly string[] {
  const seen = new Set<string>();
  const pending = [PRODUCER_ROOT];
  while (pending.length > 0) {
    const file = pending.pop();
    if (file === undefined || seen.has(file)) continue;
    seen.add(file);
    for (const m of readFileSync(file, "utf8").matchAll(AT_IMPORT)) {
      const spec = m[1] ?? m[2];
      if (spec === undefined) throw new Error(`${file}: unparsed @/ import ${m[0]}`);
      const target = resolve(SRC_DIR, `${spec}.ts`);
      if (!existsSync(target)) throw new Error(`${file}: @/${spec} resolves to no file (${target})`);
      pending.push(target);
    }
  }
  return [...seen].sort();
}

let producerHash: string | undefined;

/** 16 hex characters over the design producer files' base names and bytes. */
export function designProducerHash(): string {
  if (producerHash !== undefined) return producerHash;
  const h = createHash("sha256");
  for (const f of designProducerFiles()) {
    h.update(basename(f));
    h.update(readFileSync(f));
  }
  producerHash = h.digest("hex").slice(0, 16);
  return producerHash;
}

let entries: Map<string, DigitalFilter> | undefined;

function isNumberArray(v: unknown): v is number[] {
  return Array.isArray(v) && v.every((x) => typeof x === "number" && Number.isFinite(x));
}

function load(): Map<string, DigitalFilter> {
  if (entries !== undefined) return entries;
  entries = new Map();
  if (!existsSync(DESIGN_CACHE_PATH)) return entries;
  const raw: unknown = JSON.parse(readFileSync(DESIGN_CACHE_PATH, "utf8"));
  if (typeof raw !== "object" || raw === null || Array.isArray(raw)) {
    throw new Error(`design cache ${DESIGN_CACHE_PATH} is not an object; delete it to rebuild`);
  }
  for (const [key, value] of Object.entries(raw)) {
    if (typeof value !== "object" || value === null || !("b" in value) || !("a" in value)) {
      throw new Error(`design cache entry ${key} is malformed; delete ${DESIGN_CACHE_PATH} to rebuild`);
    }
    const { b, a } = value;
    if (!isNumberArray(b) || !isNumberArray(a)) {
      throw new Error(`design cache entry ${key} has non-numeric coefficients; delete ${DESIGN_CACHE_PATH} to rebuild`);
    }
    entries.set(key, { b, a });
  }
  return entries;
}

function save(map: Map<string, DigitalFilter>): void {
  const tmp = `${DESIGN_CACHE_PATH}.tmp`;
  writeFileSync(tmp, JSON.stringify(Object.fromEntries(map)));
  renameSync(tmp, DESIGN_CACHE_PATH);
}

/** designSections, reusing a cached result for identical inputs. */
export function cachedDesign(tf: TransferFunction, sampleRateHz: number, options: DesignOptions): DigitalFilter {
  const key = JSON.stringify({ producer: designProducerHash(), num: tf.num, den: tf.den, sampleRateHz, options });
  const map = load();
  const hit = map.get(key);
  if (hit !== undefined) return hit;
  const filter = designSections(tf, sampleRateHz, options);
  map.set(key, filter);
  save(map);
  return filter;
}

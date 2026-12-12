// A disk cache of optimised designs, so a long selection run can be relaunched and the tests
// can reuse the report's designs. The key is the full input (the transfer function's
// coefficients, the sample rate and every design option), so an entry can only be reused for
// exactly the computation that produced it; a change to the model or the options misses.
// Delete .design-cache.json to force recomputation.
import { existsSync, readFileSync, renameSync, writeFileSync } from "node:fs";
import { resolve } from "node:path";
import type { TransferFunction } from "@/analog";
import type { DigitalFilter } from "@/digital";
import { designSections, type DesignOptions } from "@/sos-design";

export const DESIGN_CACHE_PATH: string = resolve(import.meta.dir, "../.design-cache.json");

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
  const key = JSON.stringify({ num: tf.num, den: tf.den, sampleRateHz, options });
  const map = load();
  const hit = map.get(key);
  if (hit !== undefined) return hit;
  const filter = designSections(tf, sampleRateHz, options);
  map.set(key, filter);
  save(map);
  return filter;
}

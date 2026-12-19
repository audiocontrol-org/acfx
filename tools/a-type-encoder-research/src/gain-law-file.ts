// The fitted gain laws on disk: docs/a-type-encoder/research/data/gain-law-fit.json, written by
// scripts/fit-gain-law.ts and read by the block model. Reading validates every field it uses
// and throws on anything missing: there is no default law.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import { isBand, type Band } from "@/detector";
import { gainLawFromParameters, type GainLaw } from "@/gain-law";

export const GAIN_LAW_FIT_PATH: string = resolve(import.meta.dir, "../../../docs/a-type-encoder/research/data/gain-law-fit.json");

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function numberAt(o: Record<string, unknown>, key: string, where: string): number {
  const v = o[key];
  if (typeof v !== "number" || !Number.isFinite(v)) throw new Error(`${where}: ${key} must be a finite number`);
  return v;
}

function recordAt(o: Record<string, unknown>, key: string, where: string): Record<string, unknown> {
  const v = o[key];
  if (!isRecord(v)) throw new Error(`${where}: ${key} must be an object`);
  return v;
}

function parseLaw(raw: unknown, where: string): GainLaw {
  if (!isRecord(raw)) throw new Error(`${where}: must be an object`);
  const band = raw.band;
  if (typeof band !== "number" || !isBand(band)) throw new Error(`${where}: band must be 1-4`);
  const ctx = recordAt(raw, "context", where);
  const vgs = recordAt(ctx, "baselineVgs", `${where}.context`);
  const context = {
    band,
    baselineControlV: numberAt(ctx, "baselineControlV", `${where}.context`),
    baselineVgs: { qn01: numberAt(vgs, "qn01", `${where}.context.baselineVgs`), qn02: numberAt(vgs, "qn02", `${where}.context.baselineVgs`) },
    baselineGainDb1k: numberAt(ctx, "baselineGainDb1k", `${where}.context`),
  };
  const law = gainLawFromParameters(
    context,
    numberAt(raw, "r0Ohm", where),
    numberAt(raw, "pinchOffV", where),
    numberAt(raw, "seriesOhm", where),
  );
  const residual = recordAt(raw, "residualDb", where);
  return { ...law, residualDb: { max: numberAt(residual, "max", `${where}.residualDb`), rms: numberAt(residual, "rms", `${where}.residualDb`) } };
}

const cache = new Map<string, ReadonlyMap<Band, GainLaw>>();

/** The four fitted laws. Throws if the file is missing or any band is absent or malformed. */
export function loadGainLaws(path: string = GAIN_LAW_FIT_PATH): ReadonlyMap<Band, GainLaw> {
  const hit = cache.get(path);
  if (hit !== undefined) return hit;
  let text: string;
  try {
    text = readFileSync(path, "utf8");
  } catch (e) {
    throw new Error(`no fitted gain law at ${path}: run scripts/fit-gain-law.ts first (${String(e)})`);
  }
  const parsed: unknown = JSON.parse(text);
  if (!isRecord(parsed) || !Array.isArray(parsed.bands)) throw new Error(`${path}: bands must be an array`);
  const laws = new Map<Band, GainLaw>();
  parsed.bands.forEach((b: unknown, i: number) => {
    const law = parseLaw(b, `${path} bands[${i}]`);
    if (laws.has(law.band)) throw new Error(`${path}: band ${law.band} appears twice`);
    laws.set(law.band, law);
  });
  for (const b of [1, 2, 3, 4] as const) if (!laws.has(b)) throw new Error(`${path}: no law for band ${b}`);
  cache.set(path, laws);
  return laws;
}

export function lawFor(laws: ReadonlyMap<Band, GainLaw>, band: Band): GainLaw {
  const law = laws.get(band);
  if (law === undefined) throw new Error(`no gain law for band ${band}`);
  return law;
}

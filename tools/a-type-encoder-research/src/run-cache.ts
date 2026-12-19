// A resumable store for long plausibility runs: each finished run is appended to a JSONL file
// named by a fingerprint of the model, so a relaunch skips what is done and a changed model
// starts a new file. The store never truncates. The fingerprint covers every data file the
// simulation reads at run time (MODEL_DATA_PATHS: the fitted gain laws and the card values,
// each by base name and bytes) and every src/*.ts file. The filter designs the simulation
// reuses from .design-cache.json are keyed by the revision of their own producing code
// (src/design-cache.ts), so they are covered through the src files.
import { createHash } from "node:crypto";
import { appendFileSync, existsSync, mkdirSync, readdirSync, readFileSync } from "node:fs";
import { basename, resolve } from "node:path";
import { CARD_VALUES_PATH } from "@/card-values";
import { GAIN_LAW_FIT_PATH } from "@/gain-law-file";

const SRC_DIR = resolve(import.meta.dir);
export const RUN_CACHE_DIR = resolve(import.meta.dir, "../.plausibility-cache");

/** Every data file the simulation reads at run time, in fingerprint order. */
export const MODEL_DATA_PATHS: readonly string[] = [GAIN_LAW_FIT_PATH, CARD_VALUES_PATH];

/** 16 hex characters over each data file's base name and bytes, then every *.ts in srcDir. */
export function fingerprintOf(dataPaths: readonly string[], srcDir: string): string {
  const h = createHash("sha256");
  for (const p of dataPaths) {
    h.update(basename(p));
    h.update(readFileSync(p));
  }
  for (const f of readdirSync(srcDir).filter((n) => n.endsWith(".ts")).sort()) {
    h.update(f);
    h.update(readFileSync(resolve(srcDir, f)));
  }
  return h.digest("hex").slice(0, 16);
}

export function modelFingerprint(): string {
  return fingerprintOf(MODEL_DATA_PATHS, SRC_DIR);
}

export interface RunCache<T> {
  get(key: string): T | undefined;
  getOrRun(key: string, run: () => T): T;
  size(): number;
}

/** A cache of JSON values of one kind (`kind` names the file), validated by `parse` on load. */
export function openRunCache<T>(kind: string, parse: (raw: unknown) => T): RunCache<T> {
  mkdirSync(RUN_CACHE_DIR, { recursive: true });
  const path = resolve(RUN_CACHE_DIR, `${kind}-${modelFingerprint()}.jsonl`);
  const entries = new Map<string, T>();
  if (existsSync(path)) {
    for (const line of readFileSync(path, "utf8").split("\n")) {
      if (line.trim() === "") continue;
      const raw: unknown = JSON.parse(line);
      if (typeof raw !== "object" || raw === null || !("key" in raw) || !("value" in raw) || typeof raw.key !== "string") {
        throw new Error(`${path}: malformed entry`);
      }
      entries.set(raw.key, parse(raw.value));
    }
  }
  return {
    get: (key) => entries.get(key),
    size: () => entries.size,
    getOrRun(key: string, run: () => T): T {
      const hit = entries.get(key);
      if (hit !== undefined) return hit;
      const value = run();
      appendFileSync(path, `${JSON.stringify({ key, value })}\n`);
      entries.set(key, value);
      return value;
    },
  };
}

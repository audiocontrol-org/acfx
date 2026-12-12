// A resumable store for long plausibility runs: each finished run is appended to a JSONL file
// named by a fingerprint of the model (the fitted laws and every source file), so a relaunch
// skips what is done and a changed model starts a new file. The store never truncates.
import { createHash } from "node:crypto";
import { appendFileSync, existsSync, mkdirSync, readdirSync, readFileSync } from "node:fs";
import { resolve } from "node:path";
import { GAIN_LAW_FIT_PATH } from "@/gain-law-file";

const SRC_DIR = resolve(import.meta.dir);
export const RUN_CACHE_DIR = resolve(import.meta.dir, "../.plausibility-cache");

export function modelFingerprint(): string {
  const h = createHash("sha256");
  h.update(readFileSync(GAIN_LAW_FIT_PATH));
  for (const f of readdirSync(SRC_DIR).filter((n) => n.endsWith(".ts")).sort()) {
    h.update(f);
    h.update(readFileSync(resolve(SRC_DIR, f)));
  }
  return h.digest("hex").slice(0, 16);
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

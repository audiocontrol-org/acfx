// C3 (static gain and boost against level) on the block model. Each cell runs its
// configuration and a matched all-off run (every band off, the direct path) at the same
// frequency and level, by the settling rule (settled-run.ts). The boost is the variant's gain
// less the all-off gain, and is never taken without that run.
import type { CompressorOptions } from "@/compressor-sim";
import { settledRun, type SettledRun } from "@/settled-run";

export type { SettledRun } from "@/settled-run";

export type Configuration = "stock" | "studio-trick" | "all-off";
export type Variant = "stock" | "studio-trick";

export const BANDS_ON: Readonly<Record<Configuration, readonly boolean[]>> = {
  stock: [true, true, true, true],
  "studio-trick": [false, false, true, true],
  "all-off": [false, false, false, false],
};

export function runKey(config: Configuration, frequencyHz: number, levelDbv: number): string {
  return `${config} ${frequencyHz} Hz ${levelDbv} dBV`;
}

/** The boost of a variant against its matched all-off run; throws if either run is missing. */
export function c3Boost(
  runs: ReadonlyMap<string, SettledRun>,
  variant: Variant,
  frequencyHz: number,
  levelDbv: number,
): { gainDb: number; boostDb: number; allOff: SettledRun } {
  const v = runs.get(runKey(variant, frequencyHz, levelDbv));
  if (v === undefined) throw new Error(`C3: no ${variant} run at ${frequencyHz} Hz, ${levelDbv} dBV`);
  const allOff = runs.get(runKey("all-off", frequencyHz, levelDbv));
  if (allOff === undefined) {
    throw new Error(`C3: no matched all-off run at ${frequencyHz} Hz, ${levelDbv} dBV; a boost needs it`);
  }
  return { gainDb: v.gainDb, boostDb: v.gainDb - allOff.gainDb, allOff };
}

/** Runs one C3 cell (the variant and its matched all-off run) and returns both runs and the boost. */
export function measureC3Cell(
  variant: Variant,
  frequencyHz: number,
  levelDbv: number,
  sampleRateHz: number,
  options: CompressorOptions = {},
): { runs: Map<string, SettledRun>; gainDb: number; boostDb: number } {
  const runs = new Map<string, SettledRun>();
  for (const config of [variant, "all-off"] as const) {
    runs.set(runKey(config, frequencyHz, levelDbv), settledRun({ bandsOn: BANDS_ON[config] }, frequencyHz, levelDbv, sampleRateHz, options));
  }
  const b = c3Boost(runs, variant, frequencyHz, levelDbv);
  return { runs, gainDb: b.gainDb, boostDb: b.boostDb };
}

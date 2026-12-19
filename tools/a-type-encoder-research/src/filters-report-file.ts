// Reads the realisation coefficients from the Task 3 output,
// docs/a-type-encoder/research/data/filters-report.txt (written by scripts/filters-report.ts):
// the "COEFFICIENTS" section, one "<block> at <rate> Hz" header followed by a "b:" and an
// "a:" line, ascending powers of z^-1. Throws if the section or any block and rate is missing.
import { readFileSync } from "node:fs";
import { resolve } from "node:path";

export const FILTERS_REPORT_PATH: string = resolve(import.meta.dir, "../../../docs/a-type-encoder/research/data/filters-report.txt");

export const REPORT_BLOCKS = ["input low-pass", "band 1", "band 2", "band 3", "band 4"] as const;
export type ReportBlock = (typeof REPORT_BLOCKS)[number];
export const REPORT_RATES: readonly number[] = [44100, 48000, 88200, 96000];

export interface Realisation {
  block: ReportBlock;
  rateHz: number;
  b: number[];
  a: number[];
}

function parseList(line: string | undefined, label: "b" | "a", where: string): number[] {
  const prefix = `  ${label}: `;
  if (line === undefined || !line.startsWith(prefix)) throw new Error(`${where}: expected a "${label}:" line`);
  const values = line
    .slice(prefix.length)
    .split(",")
    .map((s) => Number(s.trim()));
  if (values.length === 0 || values.some((v) => !Number.isFinite(v))) throw new Error(`${where}: malformed ${label} list`);
  return values;
}

function isReportBlock(s: string): s is ReportBlock {
  return REPORT_BLOCKS.some((b) => b === s);
}

export function parseRealisations(text: string, where: string): Realisation[] {
  const lines = text.split("\n");
  const start = lines.findIndex((l) => l.startsWith("COEFFICIENTS"));
  if (start < 0) throw new Error(`${where}: no COEFFICIENTS section`);
  const found: Realisation[] = [];
  for (let i = start + 1; i < lines.length; i++) {
    const m = /^(.+) at (\d+) Hz$/.exec(lines[i] ?? "");
    if (m === null) continue;
    const name = m[1] ?? "";
    if (!isReportBlock(name)) throw new Error(`${where}: unknown block "${name}"`);
    const rateHz = Number(m[2]);
    const at = `${where}, ${name} at ${rateHz} Hz`;
    found.push({ block: name, rateHz, b: parseList(lines[i + 1], "b", at), a: parseList(lines[i + 2], "a", at) });
    i += 2;
  }
  for (const block of REPORT_BLOCKS) {
    for (const rateHz of REPORT_RATES) {
      if (!found.some((r) => r.block === block && r.rateHz === rateHz)) {
        throw new Error(`${where}: no coefficients for ${block} at ${rateHz} Hz`);
      }
    }
  }
  return found;
}

export function loadRealisations(path: string = FILTERS_REPORT_PATH): Realisation[] {
  return parseRealisations(readFileSync(path, "utf8"), path);
}

/** The filter order (denominator degree) of one block at one rate. */
export function realisationOrder(all: readonly Realisation[], block: ReportBlock, rateHz: number): number {
  const r = all.find((x) => x.block === block && x.rateHz === rateHz);
  if (r === undefined) throw new Error(`no realisation for ${block} at ${rateHz} Hz`);
  return r.a.length - 1;
}

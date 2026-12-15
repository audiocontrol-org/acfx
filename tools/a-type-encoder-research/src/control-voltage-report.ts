// Diagnostic only: not scored, not adopted, not used to tune. Text formatting for the
// control-voltage comparison's "(ii) Rise" section (scripts/control-voltage-comparison.ts), moved
// out of the script so that its keys can be tested against the detector-stages comparison's
// line-mean check (controlVoltageModelMeans and lineMeanMismatches in detector-stages-report.ts),
// which reads this section keyed "<variant> <level> <band>" (the elements plan
// docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md, Task 11). The text is the
// script's, unchanged. Formatting only: every figure and agreement comes from
// control-voltage-comparison.ts.
//
// Omitted: nothing is modelled here.
import type { ComparisonRow } from "@/control-voltage-comparison";
import type { Band } from "@/detector";

/** The fields of a comparison row the (ii) section prints. */
export type RiseFields = Pick<
  ComparisonRow,
  "band" | "inputDbv" | "modelRiseVolts" | "circuitRiseVolts" | "riseDifferenceVolts" | "riseRatio" | "riseRule" | "riseGainEffectDb" | "riseAgrees" | "excluded"
> & { nearBoundary: Pick<ComparisonRow["nearBoundary"], "rise"> };

const fx = (v: number, d: number): string => v.toFixed(d);
const mv = (volts: number): string => (volts * 1e3).toFixed(4);
const signed = (v: number, d: number): string => `${v >= 0 ? "+" : ""}${v.toFixed(d)}`;
const near = (b: boolean | null): string => (b === true ? " [near the boundary]" : "");
const yn = (b: boolean | null): string => (b === null ? "not scored" : b ? "agrees" : "does not agree");

/**
 * The (ii) Rise section, per variant in the order given, then a blank line. rowsOf throws for a
 * variant with no rows; baselineOf gives the band's gain-law baselineControlV.
 */
export function riseSectionLines(
  variantIds: readonly string[], rowsOf: (id: string) => readonly RiseFields[], baselineOf: (band: Band) => number,
): string[] {
  const lines = [
    "(ii) Rise, per variant, band and level: the model's rise (its 2 s probe mean minus baselineControlV) beside the circuit's controlRiseVolts.",
    "     Difference is model minus circuit, in mV; ratio is model/circuit (null where the circuit's |rise| is under 10 mV);",
    "     gain effect is the law's gainDb at the circuit's mean control voltage minus at that voltage plus the difference, at the circuit's",
    "     input level, in dB (positive: the model loses gain relative to the card). The gain law is flat below a control-voltage knee, so many",
    "     gain effects are exactly 0 dB; that is the law's result.",
  ];
  for (const id of variantIds) {
    lines.push(`  ${id}:`);
    for (const r of rowsOf(id)) {
      const ratio = r.riseRatio === null ? "null" : fx(r.riseRatio, 4);
      lines.push(`    ${r.inputDbv} dBV band ${r.band}: model mean ${fx(baselineOf(r.band) + r.modelRiseVolts, 6)} V; model rise ${mv(r.modelRiseVolts)} mV; circuit rise ${mv(r.circuitRiseVolts)} mV; ` +
        `difference ${signed(r.riseDifferenceVolts * 1e3, 4)} mV; ratio ${ratio}; rule ${r.riseRule}; ` +
        `gain effect ${signed(r.riseGainEffectDb, 4)} dB; (ii) ${yn(r.riseAgrees)}${near(r.nearBoundary.rise)}` +
        (r.excluded === null ? "" : ` (excluded: ${r.excluded})`));
    }
  }
  lines.push("");
  return lines;
}

// Sensitivity only: not scored, not adopted, not used to tune. The detector-stages report's
// sections on the detector elements that run replays (scripts/detector-stages-comparison.ts; the
// elements plan docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md, Task 10):
// the rest diagnostic (decision 11), R2 under the rectifier configurations (decisions 6, 8 and 17)
// and R3 under the elements (decision 10). Each loop calls the replays and the comparison
// (detector-stages-elements.ts); every line comes from the formatter
// (detector-stages-elements-report.ts). Split from the script to keep it within 500 lines.
//
// Omitted: nothing is modelled here; every figure comes from the replays and the card.
import type { DiodeLaw } from "@/compressor-sim";
import type { CircuitCells, DrivenLevel } from "@/control-voltage-comparison";
import { BANDS, type Band } from "@/detector";
import { CARD_ELEMENTS, RECTIFIER_CONFIGS, type ElementsTopology } from "@/detector-elements-circuit";
import { RECTIFIER_LAWS } from "@/detector-replay";
import { REPLAY_FORMS, replayElementsFromTp66, replayRectifierConfig } from "@/detector-replay-elements";
import { detectorRestFor } from "@/detector-rest";
import { anodeBiasZeroSignalVolts, circuitCellFor, rebasedTrace, replayDrive, seamCheck, type CardStageCell, type Stage } from "@/detector-stages-card";
import { rectifierDriveSeam } from "@/detector-stages-comparison";
import {
  anodeBiasTested,
  compareElementsR3,
  compareReplayConfig,
  loadingEffect,
  restDiagnostic,
  type ConfigRow,
  type ElementsR3Row,
} from "@/detector-stages-elements";
import {
  anodeBiasTestedLines,
  configCountLines,
  configRowLine,
  DECISION_17_RULE,
  elementsR3RatiosLine,
  elementsR3RowLine,
  loadingEffectLine,
  ONE_CIRCUIT_NOTE,
  R2_CONFIG_INTRO,
  R3_ELEMENTS_INTRO,
  REST_DIAGNOSTIC_INTRO,
  restDiagnosticLines,
} from "@/detector-stages-elements-report";
import { cellName, countLines, mv, smv6 } from "@/detector-stages-report";
import { R2_CONFIG_HEADING } from "@/detector-stages-rules";
import { traceFor, type StageTrace } from "@/detector-stages-traces";
import type { GainLaw } from "@/gain-law";
import { lawFor } from "@/gain-law-file";

export const DIODE_LAWS: readonly DiodeLaw[] = ["pwl", "exponential-rectifier", "exponential-all"];

/** R3 under the elements: tp66 imposed (decision 10). */
const TP66_DRIVEN: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" };

/** What the sections need of the script's loaded fixtures. */
export interface SectionsContext {
  cells: readonly { band: Band; level: DrivenLevel }[];
  cardAt: (band: Band, level: DrivenLevel) => CardStageCell;
  zeroMeansOf: (band: Band) => Record<Stage, number>;
  traces: readonly StageTrace[];
  circuits: CircuitCells;
  laws: ReadonlyMap<Band, GainLaw>;
  log: (s: string) => void;
}

const baselineOf = (ctx: SectionsContext, band: Band): number => lawFor(ctx.laws, band).context.baselineControlV;

/** Decision 11: the solved absolute rest per band and diode law. */
export function restDiagnosticSection(ctx: SectionsContext): string[] {
  return [
    ...REST_DIAGNOSTIC_INTRO,
    ...BANDS.flatMap((band) =>
      DIODE_LAWS.flatMap((law) => {
        const z = ctx.zeroMeansOf(band);
        const rest = detectorRestFor(band, law, CARD_ELEMENTS, baselineOf(ctx, band));
        return restDiagnosticLines(restDiagnostic(band, law, rest, z, anodeBiasZeroSignalVolts(z, band), baselineOf(ctx, band)));
      })),
  ];
}

function nodeRow(rows: readonly ConfigRow[], node: "tp67" | "tp66", what: string): ConfigRow {
  const found = rows.filter((x) => x.node === node);
  const [r] = found;
  if (found.length !== 1 || r === undefined) throw new Error(`${found.length} ${node} configuration rows for ${what}`);
  return r;
}

/** Decisions 6, 8 and 17: every law × configuration × form, with the anode-bias increment, the loading effect and the counts. */
export function configSection(ctx: SectionsContext): { lines: string[]; rows: ConfigRow[] } {
  const lines: string[] = [...R2_CONFIG_INTRO];
  const rows: ConfigRow[] = [];
  const at = (law: string, config: string, form: string, band: Band, level: DrivenLevel): ConfigRow[] =>
    rows.filter((r) => r.law === law && r.config === config && r.form === form && r.band === band && r.inputDbv === level);
  for (const law of RECTIFIER_LAWS) {
    lines.push(`  ${law}:${law === "pwl" ? "" : ` (${ONE_CIRCUIT_NOTE})`}`);
    for (const config of RECTIFIER_CONFIGS) {
      for (const form of REPLAY_FORMS) {
        ctx.log(`R2 ${law} ${config} ${form}`);
        lines.push(`    ${R2_CONFIG_HEADING(law, config, form)}:`);
        for (const { band, level } of ctx.cells) {
          const c = ctx.cardAt(band, level);
          const trace = traceFor(ctx.traces, band, level);
          const circuit = circuitCellFor(ctx.circuits, band, level);
          const gainLaw = lawFor(ctx.laws, band);
          const replay = replayRectifierConfig(band, law, config, form, replayDrive(trace).a);
          const cellRows = compareReplayConfig(band, level, law, config, form, replay, c, circuit, gainLaw, rectifierDriveSeam(trace).flagged);
          rows.push(...cellRows);
          const drops = replay.anodeDrops === null ? "" : `; anode mean drops below 3.8 V (last window): ${mv(replay.anodeDrops.anode1)} mV, ${mv(replay.anodeDrops.anode2)} mV`;
          lines.push(`        ${cellName(c)}${drops}:`);
          for (const r of cellRows) {
            lines.push(configRowLine(r));
            if (form === "loaded") lines.push(loadingEffectLine(loadingEffect(r, nodeRow(at(law, config, "isolated", band, level), r.node, `${law} ${config} isolated ${cellName(c)}`), c, circuit, gainLaw)));
          }
          if (config === "two-diodes-bias-path") {
            const config2 = nodeRow(at(law, "two-diodes", form, band, level), "tp67", `${law} two-diodes ${form} ${cellName(c)}`);
            lines.push(...anodeBiasTestedLines(anodeBiasTested(nodeRow(cellRows, "tp67", `${law} ${config} ${form} ${cellName(c)}`), config2, c, ctx.zeroMeansOf(band), circuit, gainLaw)));
          }
        }
      }
    }
  }
  lines.push("  R2 under the configurations: counts per law, configuration and form (out of the eligible rows; two rows per cell, tp67 and tp66):");
  lines.push(...DECISION_17_RULE);
  for (const law of RECTIFIER_LAWS) {
    lines.push(`    ${law}:`);
    lines.push(...configCountLines(rows.filter((r) => r.law === law), "      "));
  }
  return { lines, rows };
}

/** Decision 10: tp65 and the line from the card's tp66, per diode law, with the counts. */
export function r3ElementsSection(ctx: SectionsContext): { lines: string[]; byLaw: ReadonlyMap<DiodeLaw, ElementsR3Row[]> } {
  const lines: string[] = [...R3_ELEMENTS_INTRO];
  const byLaw = new Map<DiodeLaw, ElementsR3Row[]>();
  for (const law of DIODE_LAWS) {
    ctx.log(`R3 under the elements ${law}`);
    const rows: ElementsR3Row[] = [];
    lines.push(`  ${law}:`);
    for (const { band, level } of ctx.cells) {
      const c = ctx.cardAt(band, level);
      const trace = traceFor(ctx.traces, band, level);
      const tp66Rest = detectorRestFor(band, law, TP66_DRIVEN, baselineOf(ctx, band)).volts.tp66;
      const replay = replayElementsFromTp66(band, law, rebasedTrace(trace, "preIntegrator", ctx.zeroMeansOf(band).preIntegrator, tp66Rest));
      const seam = seamCheck(trace, "preIntegrator");
      const cellRows = compareElementsR3(band, level, law, replay, c, circuitCellFor(ctx.circuits, band, level), lawFor(ctx.laws, band), seam.flagged);
      rows.push(...cellRows);
      lines.push(`    ${cellName(c)}: pre-integrator trace seam ${smv6(seam.seamStep)} mV against ${smv6(seam.periodicStep)} mV, departure ` +
        `${(seam.departure * 1e3).toFixed(6)} mV${seam.flagged ? " [trace seam]" : ""}`);
      for (const r of cellRows) lines.push(elementsR3RowLine(r));
      const [first] = cellRows;
      if (first === undefined) throw new Error(`no R3 element rows for ${cellName(c)}`);
      lines.push(elementsR3RatiosLine(first, replay.qn09CutOffSamples));
    }
    byLaw.set(law, rows);
  }
  lines.push("  R3 under the elements: counts per law (out of the eligible rows; two rows per cell, tp65 and the line):");
  for (const [law, rows] of byLaw) {
    lines.push(`    ${law}:`);
    lines.push(...countLines(rows, (r) => `${cellName(r)} ${r.node}`, "      "));
  }
  return { lines, byLaw };
}

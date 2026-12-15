// Sensitivity only: not scored, not adopted, not used to tune. Text formatting for the
// detector-stages report's sections on the detector elements
// (scripts/detector-stages-comparison.ts; the elements plan
// docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md, Task 10). Formatting only:
// every figure, agreement, reading and count comes from detector-stages-elements.ts,
// detector-stages-closed-loop.ts, detector-stages-rules.ts and detector-discretisation.ts; nothing
// here scores or reads. As in detector-stages-report.ts, the one computation beyond formatting is
// the "near the boundary" mark on an unscored size (the tested anode-bias increment, its card-side
// estimate and the loading effect), within ±50% of the 0.25 dB screen it is stated beside: it
// marks a size, not a verdict. The rest-only control's rows (decision 4(b)) are unscored: they
// carry no near-the-boundary mark and no reading, whatever their figures hold.
//
// Omitted: nothing is modelled here; every figure comes from the comparison modules.
import { nearBoundary } from "@/control-voltage-comparison";
import type { DiscretisationError } from "@/detector-discretisation";
import { DISCRETISATION_CYCLES, DISCRETISATION_RATE_HZ, DISCRETISATION_REFERENCE_RATE_HZ, DISCRETISATION_T_END_S, synchronousAt48k } from "@/detector-discretisation";
import type { RectifierLaw } from "@/detector-replay";
import { REPLAY_SAMPLES } from "@/detector-replay";
import type { IntegratorRow } from "@/detector-stages-comparison";
import {
  countedOnce,
  type AnodeBiasTested,
  type ConfigRow,
  type ElementsR3Row,
  type LoadingEffect,
  type RestDiagnosticRow,
  type RestModelColumns,
  type RestOnlyRow,
  type RestOnlyStep,
} from "@/detector-stages-elements";
import { cellName, countLines, mv, near, signed, smv } from "@/detector-stages-report";
import { STAGE_LIMIT_DB } from "@/detector-stages-rules";

/** The marker a decision carried before the operator's approval replaced it (review Minor 26). */
export const PROPOSAL_MARKER = "(proposal;";
export const EXISTING_ONLY_FLAG = "--existing-variants-only";

/** The script's arguments: none (all twelve variants in (C)) or the one flag (the six existing only). Anything else is refused. */
export function runScope(args: readonly string[]): "all" | "existing-only" {
  if (args.length === 0) return "all";
  if (args.length === 1 && args[0] === EXISTING_ONLY_FLAG) return "existing-only";
  const at = args.indexOf(EXISTING_ONLY_FLAG);
  if (at > 0) throw new Error(`${EXISTING_ONLY_FLAG} must be the only argument; found it at position ${at + 1} of ${args.join(" ")}`);
  throw new Error(`unknown arguments: ${args.join(" ")} (the only argument accepted is ${EXISTING_ONLY_FLAG})`);
}

export const RULING_MARKER = "**Operator, 2026-12-15:**";
/** The operator's 2026-12-15 rulings each quoted decision must carry (decision 4: one; 8: two; 9: one; 11: one). */
export const EXPECTED_RULINGS: ReadonlyMap<number, number> = new Map([[4, 1], [8, 2], [9, 1], [11, 1]]);

/**
 * Refuses the quoted decisions unless each carries exactly the expected number of the operator's
 * 2026-12-15 rulings (EXPECTED_RULINGS; none in the others), so a lost ruling cannot pass unseen.
 */
export function checkRulings(quoted: readonly string[], what: string): void {
  const found = new Map<number, number>();
  let decision: number | null = null;
  for (const l of quoted) {
    const head = /^(\d+)\. \*\*/.exec(l);
    if (head?.[1] !== undefined) decision = Number(head[1]);
    const n = l.split(RULING_MARKER).length - 1;
    if (n === 0) continue;
    if (decision === null) throw new Error(`checkRulings: ${what}: a ruling before any decision heading`);
    found.set(decision, (found.get(decision) ?? 0) + n);
  }
  const keys = [...new Set([...found.keys(), ...EXPECTED_RULINGS.keys()])].sort((a, b) => a - b);
  const wrong = keys.filter((k) => (found.get(k) ?? 0) !== (EXPECTED_RULINGS.get(k) ?? 0));
  if (wrong.length > 0) {
    throw new Error(`checkRulings: ${what}: the operator's 2026-12-15 rulings per decision differ from the expected: ` +
      wrong.map((k) => `decision ${k} has ${found.get(k) ?? 0}, expected ${EXPECTED_RULINGS.get(k) ?? 0}`).join("; "));
  }
}

/** A quoted decision, refused while any line still carries the proposal marker. */
export function approvedSection(lines: readonly string[], what: string): readonly string[] {
  const at = lines.findIndex((l) => l.includes(PROPOSAL_MARKER));
  if (at >= 0) throw new Error(`${what} still carries "${PROPOSAL_MARKER}" (line ${at + 1} of the section): it is not yet approved`);
  return lines;
}

const yn = (b: boolean | null): string => (b === null ? "not scored" : b ? "agrees" : "does not agree");
const sizeNear = (db: number): string => near(nearBoundary(db, STAGE_LIMIT_DB));
const uA = (amps: number): string => (amps * 1e6).toFixed(4);
const nA = (amps: number): string => (amps * 1e9).toFixed(3);
const v6 = (volts: number): string => volts.toFixed(6);

/** The shared figures of a scored rise (R2 configuration and R3 elements rows). */
function riseFigures(r: ConfigRow | ElementsR3Row): string {
  const ratio = r.ruleRatio === null ? "null" : r.ruleRatio.toFixed(4);
  const status = r.excluded !== null ? `excluded: ${r.excluded}` : `${yn(r.agrees)}${near(r.nearBoundary)}; reading: ${r.reading ?? "none"}`;
  return `model rise ${mv(r.modelRiseVolts)} mV; card rise ${mv(r.cardRiseVolts)} mV; difference ${smv(r.differenceVolts)} mV (${signed(r.differencePercent, 2)} %); ` +
    `model last-window change ${smv(r.modelLastWindowChangeVolts)} mV; line-equivalent ${smv(r.lineEquivalentVolts)} mV; gain effect ${signed(r.gainEffectDb, 4)} dB; ` +
    `rule (ii) ${r.rule}, ratio ${ratio}, ${r.ruleAgrees ? "within" : "outside"} (descriptive); ${status}`;
}

/** Decision 17's mark on a duplicate row, or "". */
function countedMark(r: ConfigRow): string {
  const c = countedOnce(r);
  return c.note === null ? "" : `; [${c.note} (decision 17)]`;
}

/** R2 under a configuration (decision 8): one node's row. */
export function configRowLine(r: ConfigRow): string {
  const note = r.omissionNote === null ? "" : `; note: includes the Qn09 base-current omission (R3; Qn09 is absent in the isolated form): ` +
    `line-equivalent ${smv(r.omissionNote.lineEquivalentVolts)} mV, gain effect ${signed(r.omissionNote.gainEffectDb, 4)} dB`;
  return `          ${r.node}: ${riseFigures(r)}${note}${countedMark(r)}`;
}

/** Decision 8, beside a configuration-3 cell: the tested increment from tp67, and the card-side estimate as the tp67 rise change it predicts. */
export function anodeBiasTestedLines(a: AnodeBiasTested): string[] {
  return [
    `          anode-bias increment, tested (unscored, no reading; tp67: configuration 3's tp67 rise less configuration 2's, ${a.law}, ${a.form}): ` +
      `${smv(a.incrementVolts)} mV; line-equivalent ${smv(a.lineEquivalentVolts)} mV; gain effect ${signed(a.gainEffectDb, 4)} dB beside the ${STAGE_LIMIT_DB} dB screen${sizeNear(a.gainEffectDb)}`,
    `          card-side estimate as the tp67 rise change it predicts (unscored): ${smv(a.estimateAsRiseChangeVolts)} mV (the estimated drop increment ` +
      `${smv(a.estimateIncrementVolts)} mV, negated); line-equivalent ${smv(a.estimateLineEquivalentVolts)} mV; gain effect ${signed(a.estimateGainEffectDb, 4)} dB beside the ` +
      `${STAGE_LIMIT_DB} dB screen${sizeNear(a.estimateGainEffectDb)}`,
  ];
}

/** Decision 8, beside a loaded row: loaded less isolated at the node, the base current's effect at the card's drive. */
export function loadingEffectLine(e: LoadingEffect): string {
  return `          loading effect at ${e.node} (unscored, no reading; loaded less isolated, ${e.law}, ${e.config}): ${smv(e.differenceVolts)} mV; ` +
    `line-equivalent ${smv(e.lineEquivalentVolts)} mV; gain effect ${signed(e.gainEffectDb, 4)} dB beside the ${STAGE_LIMIT_DB} dB screen${sizeNear(e.gainEffectDb)}`;
}

/** Decision 17's counts for the configuration rows: per law, configuration and form, the duplicates named instead of counted. */
export function configCountLines(rows: readonly ConfigRow[], indent: string): string[] {
  const groups = new Map<string, ConfigRow[]>();
  for (const r of rows) {
    const g = groups.get(r.heading);
    if (g === undefined) groups.set(r.heading, [r]);
    else g.push(r);
  }
  return [...groups].flatMap(([heading, g]) => {
    const [first] = g;
    if (first === undefined) throw new Error(`configCountLines: no rows under ${heading}`);
    const c = countedOnce(first);
    if (g.some((r) => countedOnce(r).note !== c.note)) throw new Error(`configCountLines: rows under ${heading} differ in decision 17's counting`);
    if (!c.counted) return [`${indent}${heading} (${g.length} rows): not counted: ${c.note ?? "none"} (decision 17)`];
    return [`${indent}${heading}:`, ...countLines(g, (r) => `${cellName(r)} ${r.node}`, `${indent}  `)];
  });
}

/** R3 under the elements (decision 10): one node's row. */
export function elementsR3RowLine(r: ElementsR3Row): string {
  return `      ${r.node}: ${riseFigures(r)}`;
}

/** R3 under the elements: the descriptive ratios beside the card's, and the cut-off count. Not read. */
export function elementsR3RatiosLine(r: ElementsR3Row, qn09CutOffSamples: number): string {
  return `      descriptive only (not read): model tp65/tp66 ${r.modelTp65OverTp66.toFixed(6)}, card ${r.cardTp65OverTp66.toFixed(6)}; ` +
    `model line/tp65 ${r.modelLineOverTp65.toFixed(6)}, card ${r.cardLineOverTp65.toFixed(6)}; Qn09 cut off in ${qn09CutOffSamples} of ${REPLAY_SAMPLES} samples`;
}

/** A row that gives a reading, in the readings summary, with decision 17's mark where it is a duplicate. */
export function readingLine(r: ConfigRow | ElementsR3Row): string {
  const mark = r.kind === "rectifier" ? countedMark(r) : "";
  return `      ${cellName(r)} ${r.node}: ${r.reading ?? "none"} (gain effect ${signed(r.gainEffectDb, 4)} dB${near(r.nearBoundary)})${mark}`;
}

/** Decision 11: the solved absolute rest beside the base's implied Qn09 rest and the card's zero-signal means. A diagnostic. */
export function restDiagnosticLines(r: RestDiagnosticRow): string[] {
  const z = r.card.zeroMeans;
  return [
    ...restModelLines(r),
    `    card zero-signal means: rectifier ${v6(z.rectifier)} V, pre-integrator ${v6(z.preIntegrator)} V, follower ${v6(z.follower)} V, control ${v6(z.control)} V; ` +
      `card tp65 − line ${mv(r.card.tp65LessLineVolts)} mV; card-side anode-drop estimate at zero signal ${mv(r.card.anodeBiasZeroSignalVolts)} mV`,
  ];
}

/** Decision 11's model columns: the solved absolute rest beside the base's implied Qn09 rest. A diagnostic. */
export function restModelLines(r: RestModelColumns): string[] {
  const v = r.volts;
  const c = r.currents;
  return [
    `  band ${r.band}, ${r.law}: anode 1 ${v6(v.anode1)} V, anode 2 ${v6(v.anode2)} V, tp67 ${v6(v.tp67)} V, tp66 ${v6(v.tp66)} V, tp65 ${v6(v.tp65)} V, line ${v6(v.line)} V`,
    `    d0 ${mv(r.d0)} mV; I_E0 ${uA(r.iE0)} uA; I_B0 ${nA(r.iB0)} nA; Vbe(I_E0) ${mv(r.vbe0)} mV; anode drops ${mv(r.anodeDrops.anode1)} mV, ${mv(r.anodeDrops.anode2)} mV; ` +
      `largest KCL residual ${r.maxResidualA.toExponential(2)} A`,
    `    quiescent currents: rectifier 1 ${uA(c.rectifier1)} uA, rectifier 2 ${uA(c.rectifier2)} uA, pre-integrator pair ${uA(c.pre)} uA, attack ${uA(c.attack)} uA, ` +
      `release ${uA(c.release)} uA, leak ${uA(c.leak)} uA`,
    `    Qn09 rest current: base (implied, (baselineControlV − theveninEb)/rb, no leak) ${uA(r.base.qn09RestCurrentA)} uA, counterpart (solved) ${uA(r.counterpart.qn09RestCurrentA)} uA; ` +
      `cut-off margin (tp65's rest less theveninEb): base ${mv(r.base.cutOffMarginVolts)} mV, counterpart ${mv(r.counterpart.cutOffMarginVolts)} mV`,
  ];
}

/** Under decision 4(b): R3's integrator replay under the rest-only control, beside the base's row. Unscored, no reading. */
export function restOnlyIntegratorLine(control: IntegratorRow, rectifierLaw: RectifierLaw, base: IntegratorRow): string {
  if (control.law !== base.law || control.band !== base.band || control.inputDbv !== base.inputDbv) {
    throw new Error(`restOnlyIntegratorLine: control ${control.law} band ${control.band} ${control.inputDbv} dBV beside base ${base.law} band ${base.band} ${base.inputDbv} dBV`);
  }
  return `      ${control.law}, rest-only control (eb placed by the ${rectifierLaw} elements rest; unscored, no reading): line rise ${mv(control.lineRiseVolts)} mV; ` +
    `ripple min ${smv(control.lineMinVolts)} mV, max ${smv(control.lineMaxVolts)} mV; last-window change ${smv(control.lineLastWindowChangeVolts)} mV; ` +
    `Qn09 cut off in ${control.qn09CutOffSamples} of ${REPLAY_SAMPLES} samples; base to rest-only (the rest placement): line rise ${smv(control.lineRiseVolts - base.lineRiseVolts)} mV`;
}

/** A figure's text in its row kind's unit: dB for the mix and the running gains, mV for a rise, the ratio otherwise. */
function inUnit(kind: RestOnlyRow["figures"]["kind"], x: number, sign: boolean): string {
  switch (kind) {
    case "mix":
    case "gain":
      return `${sign ? signed(x, 4) : x.toFixed(4)} dB`;
    case "rise":
      return `${sign ? smv(x) : mv(x)} mV`;
    case "transfer":
    case "constructed":
      return sign ? signed(x, 6) : x.toFixed(6);
  }
}

/** Under decision 4(b): a rest-only control's (C) row with the two step differences. No near-the-boundary mark, no reading, no count. */
export function restOnlyRowLine(r: RestOnlyRow, step: RestOnlyStep): string {
  const f = r.figures;
  if (step.band !== f.band || step.inputDbv !== f.inputDbv || step.quantity !== f.quantity) {
    throw new Error(`restOnlyRowLine: step band ${step.band} ${step.inputDbv} dBV ${step.quantity} beside row band ${f.band} ${f.inputDbv} dBV ${f.quantity}`);
  }
  const figures = f.kind === "mix"
    ? `model ${f.modelDbv.toFixed(4)} dBV; card ${f.cardDbv.toFixed(4)} dBV; difference ${signed(f.differenceDb, 4)} dB`
    : f.kind === "gain"
      ? `model ${f.modelDb.toFixed(4)} dB; card ${f.cardDb.toFixed(4)} dB; difference ${signed(f.differenceDb, 4)} dB`
      : `model ${inUnit(f.kind, f.model, false)}; card ${inUnit(f.kind, f.card, false)}; difference ${inUnit(f.kind, f.difference, true)}; ` +
        `line-equivalent ${smv(f.lineEquivalentVolts)} mV; gain effect ${signed(f.gainEffectDb, 4)} dB`;
  const stability = f.excluded === null ? "" : `; ${f.excluded}`;
  const name = f.kind === "mix" ? "Thevenin mix" : f.quantity;
  return `      ${name}: ${figures}${stability}; unscored (rest-only control: no reading, not counted); ` +
    `base to rest-only (the rest placement) ${inUnit(f.kind, step.baseToRestOnly, true)}, rest-only to counterpart (the elements) ${inUnit(f.kind, step.restOnlyToCounterpart, true)}, ` +
    `base to counterpart ${inUnit(f.kind, step.baseToCounterpart, true)}`;
}

/** The omissions that remain under the elements (the elements plan's Task 10; decision 2 under 2(b); design §9). Unscored. */
export function remainingOmissionLines(): string[] {
  return [
    "The omissions that remain under the detector elements (listed, unscored):",
    "  - the splitter's source resistance (design §9, approved: detector.md, \"Splitter source resistance\": at most Rn32 ∥ Rn33 = 872 Ω in the fast attack, 0.09 ms);",
    "  - the coupling capacitor Cn07;",
    "  - Cn06's return through Qn06's emitter (taken as AC ground);",
    "  - the rectifier diodes' series resistance RS (as detector-exp.ts);",
    "  - the BC169 stand-in parameters decision 2 lists as omitted: RB, RE and RC (each under 1 Ω); VAF and VAR (Early effect); IKF and IKR (high injection);",
    "    ISC and NC (base-collector leakage), BR and NR (reverse operation); XTI, XTB and EG (temperature; the model runs at 300.15 K); the charge and",
    "    capacitance parameters. Under decision 2(b) ISE and NE are modelled (the recombination term), so they are not omitted.",
    "  - VAF's order of size (decision 2), unscored: the Early effect scales the forward current by about 1 + |V_bc|/VAF − Vbe/VAR, about +5.7% at",
    "    V_bc = −8 V (the Task 3 review's full-model check). card-values.json carries no Qn09 collector connection, so V_CE is not computed here and",
    "    the size is stated unsized.",
  ];
}

const sci = (x: number): string => x.toExponential(2);

/** Decision 13 (operator, 2026-12-15): the elements and classic detectors' discretisation errors at 48 kHz, unscored; 5 kHz stated as having no window. */
export function discretisationLines(errors: readonly DiscretisationError[]): string[] {
  if (synchronousAt48k(5000)) throw new Error("discretisationLines: 5 kHz is stated as having no synchronous window at 48 kHz");
  const hzs = [...new Set(errors.map((e) => e.hz))];
  return [
    `Numerical uncertainty (decision 13, operator 2026-12-15; unscored: no reading uses it and it enters no count): the elements detector's discretisation error at`,
    `${DISCRETISATION_RATE_HZ} Hz, beside the classic detector's, by test/detector-convergence.test.ts's method: the splitter driven at A·sin(2πft) from rest (CARD_ELEMENTS;`,
    `the classic detector on the same signed drive), the line at t = ${DISCRETISATION_T_END_S} s and the trapezoid-weighted mean of the line over the last ${DISCRETISATION_CYCLES} whole cycles,`,
    `each |Q(h) − Q(h/32)| at h = 1/${DISCRETISATION_RATE_HZ} s (reference ${DISCRETISATION_REFERENCE_RATE_HZ} Hz); baselineControlV the band's gain law's; at ${hzs.join(", ")} Hz.`,
    ...errors.map((e) =>
      `  ${e.law} band ${e.band}, ${e.peakVolts} V peak, ${e.hz} Hz: elements: line ${sci(e.elements.line)} V, window mean ${sci(e.elements.windowMean)} V; ` +
      `classic: line ${sci(e.classic.line)} V, window mean ${sci(e.classic.windowMean)} V`),
    `  5000 Hz: ${DISCRETISATION_RATE_HZ} Hz has no sample-synchronous window at 5000 Hz (${DISCRETISATION_RATE_HZ} is not a multiple of 5000), so no ${DISCRETISATION_RATE_HZ} Hz ` +
      "figure is given there; the convergence test prints its 5 kHz errors on a 40, 80 and 160 kHz family (reference 1280 kHz).",
  ];
}

/** The header block: the elements plan's approved decisions, quoted, and how they apply here. */
export function elementsHeaderLines(
  planRel: string, blobHash: string, quoted: readonly { title: string; lines: readonly string[] }[], scope: "all" | "existing-only",
): string[] {
  return [
    `The detector elements: the elements plan ${planRel}, git blob hash ${blobHash}, read at run time. Its operator-approved decisions 4, 8-11 and 17,`,
    `quoted verbatim from the plan file (the script refuses to run while a quoted decision still carries "${PROPOSAL_MARKER}"):`,
    ...quoted.flatMap((q) => [`${q.title}:`, ...q.lines.map((l) => (l === "" ? "" : `  | ${l}`))]),
    "How the elements decisions apply here:",
    "  - Approved (operator, 2026-12-14): decision 2(b) (Qn09's base current includes the BC169 stand-in's ISE/NE recombination term), 4(b) (the rest-only",
    "    control), 17(a), the rest as recommended; and the operator's rulings of 2026-12-15 quoted above in decisions 4, 8, 9 and 11.",
    "  - R2 under the configurations: each rectifier law × configuration × form, read by decision 4's R2 rule under decision 8's heading. The base-current",
    "    note goes on every isolated tp66 row, in all three configurations (Qn09 is absent in each); loaded rows carry no such note.",
    "  - The tested anode-bias increment is computed from tp67: configuration 3's tp67 rise less configuration 2's, one per law and form, printed beside each",
    "    configuration-3 cell, and carried to the line from tp67 at the card's downstream transfer. The card-side estimate beside it is printed negated, as",
    "    the tp67 rise change it predicts, carried the same way, so that agreement reads as equal figures (operator, 2026-12-15).",
    "  - R3 under the elements: R3 tests the follower's Vbe law and the leak. It does not test the base-current omission. That is read only through",
    "    R2-loaded and (C). (In R3 the card's tp66 is imposed as an ideal source, so Qn09's base current reaches nothing modelled, and R3 cannot test it.)",
    "  - (C): under the six variants with the elements, tp66/tp67, tp65/tp66 and line/tp65 read by decision 9, the discriminating test on the card's rise",
    "    into the stage (operator, 2026-12-15). Under the six existing variants they read \"no reading: ... by construction\", as before.",
    "  - Decision 4(b): a rest-only control's rows are unscored: no reading, no near-the-boundary mark, no count; beside them the two steps.",
    "  - Decision 11: the rest diagnostic is a diagnostic; it enters nothing and gives no reading.",
    "  - Decision 13: the detector's discretisation error at 48 kHz is printed beside the readings as a numerical uncertainty, unscored.",
    ...(scope === "existing-only"
      ? [`  - This run: (C) under the six existing variants only (${EXISTING_ONLY_FLAG}, the elements plan's Task 10 check run); every replay section runs in full.`]
      : []),
  ];
}

export const REST_DIAGNOSTIC_INTRO: readonly string[] = [
  "(Rest) The detector elements' solved absolute rest (decision 11), per band and diode law: the CARD_ELEMENTS rest (two diodes with the bias path,",
  "     Qn09 with its base current, the integrator and the leak). Beside it the base variant's implied Qn09 rest current and cut-off margin (decision 4)",
  "     and the card's zero-signal means. A diagnostic: it enters nothing and gives no reading.",
];

export const R2_CONFIG_INTRO: readonly string[] = [
  "(R2 under the configurations) The rectifier stage under each configuration (decision 8), per rectifier law, configuration, form, band and level.",
  "     Drive: the card's signed splitter drive a, repeated periodically for 2 s at 64 kHz from the configuration's own solved rest; tp67 and tp66 over the",
  "     last 100 cycles, rises against that rest. Configurations: single-source (|a| behind r_02), two-diodes (two diodes on ideal anodes at 3.8 V ± a),",
  "     two-diodes-bias-path (each anode through Cn08/Cn09, biased by Rn33/Rn34). Forms: isolated (tp66 loaded by Rn37/Cn10 alone, Qn09 absent) and loaded",
  "     (Qn09 with its base current, the integrator with the law's diodes, and the leak). Each row reads by decision 4's R2 rule, unchanged in thresholds,",
  "     eligibility (the seam of the splitter outputs and a excludes) and discriminating. Beside each configuration-3 cell, the tested anode-bias increment",
  "     and the card-side estimate; beside each loaded row, the loading effect (loaded less isolated). Both are unscored and give no reading.",
];

/** Decision 6, under the exponential laws. */
export const ONE_CIRCUIT_NOTE = "configurations 1 and 2 are one circuit under this law (detector-exp.ts already has two diodes on ideal anodes)";

export const DECISION_17_RULE: readonly string[] = [
  "  Decision 17 (a): duplicate rows are printed with their figures and readings, and counted once. Configuration-1 isolated rows are the parent R2",
  "  table's rows (\"already counted in the parent R2 table\"); under the exponential laws configuration-2 rows are configuration 1's circuit (\"same",
  "  circuit as configuration 1, not counted again\"). The counts below are of distinct circuits.",
];

export const R3_ELEMENTS_INTRO: readonly string[] = [
  "(R3 under the elements) The follower and integrator with the elements (decision 10), per diode law, band and level: the card's pre-integrator trace",
  "     (tp66), rebased onto the model's solved absolute tp66 rest, imposed on tp66 as an ideal source, into Qn09 (BC169 law with base current), the",
  "     integrator and the leak, 2 s at 64 kHz; tp65 and the line over the last 100 cycles, rises against the solved rest. tp65 is set beside the card's",
  "     follower rise (carried at the card's line/tp65), the line beside the card's control rise, by decision 4's 0.25 dB stage rule. The pre-integrator",
  "     trace's seam excludes. The model's tp65/tp66 and line/tp65 beside the card's are descriptive only.",
  "     R3 tests the follower's Vbe law and the leak. It does not test the base-current omission. That is read only through R2-loaded and (C).",
];

export const REST_ONLY_R3_NOTE: readonly string[] = [
  "  Under decision 4(b) of the elements plan, each base row is followed by its rest-only control's (the classic integrator with eb placed by the elements'",
  "  solved rest, theveninEb − T_rest, for each rectifier law whose variant steps that integrator), unscored, with the step from the base (the rest placement).",
  "  The counterpart's step is not printed here: R3 under the elements is driven from the card's tp66, not from its follower, so it is not the same replay.",
  "  The base-to-rest-only step is exactly zero while Qn09 never cuts off, because eb enters only the cut-off check: that is by construction, not a finding.",
];

export const C_ELEMENTS_NOTE: readonly string[] = [
  "    Under the six variants with the detector elements, tp66/tp67, tp65/tp66 and line/tp65 are no longer 1 by construction, and each reads by decision 9",
  "    as the rectifier efficiency does. Each base variant is followed by its rest-only control (decision 4(b): unscored, no reading, no count, with the",
  "    two steps: base to rest-only is the rest placement, rest-only to counterpart the elements) and then by its counterpart with the elements.",
  "    The base-to-rest-only step is exactly zero while Qn09 never cuts off, because eb enters only the cut-off check: that is by construction, not a finding.",
];

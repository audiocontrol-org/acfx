// The detector's rectifier, pre-integrator and non-linear integrator as a sample-by-sample
// piecewise-linear circuit (detector.md), for the block model's time domain.
//
// Voltages are relative to the zero-signal rest point. The rectifier is a source |a| (a the
// amplifier's drive, amplifierGain·v_mix) behind r_02 that can only source current (Dn02 or
// Dn03 conducting); Rn35 pulls its output (tp67) toward the 3.2 V rail, E35 = 3.2 V less the
// rest cathode. The pre-integrator is Rn36, bypassed by Dn04-Dn05 (PWL, forward from tp67),
// into Rn37 and Cn10. Qn09 follows tp66 (its Vbe folded into the rest point), and cuts off
// when it would have to sink current: then the network pulls tp65 above the follower's level,
// and tp65 is set by Rn38 ∥ Rn39 toward their Thevenin voltage Eb (relative) and the
// integrator's current. The integrator is Rn40, bypassed by Dn06-Dn07 (attack, tp65 to the
// line) and Dn08 (release, line to tp65), into Cn06 on the control line.
//
// Each capacitor steps by the trapezoidal rule. Within a step every element is linear in its
// region (a diode on or off, Qn09 active or cut off), so each region's capacitor current is
// affine in the new capacitor voltage, and the step is solved exactly by trying the regions
// and keeping the one that is consistent.
//
// Diodes: PWL tangents at the Task 4 reference currents (Estimated). Omitted, as in
// detector.md: the coupling capacitors Cn07-Cn09, the control-line leak through R110 and the
// gate divider, and the splitter's source resistance.
import { cardValue } from "@/card-values";
import { DIODE_REFERENCE_CURRENTS, type Band } from "@/detector";
import { rectifierRest } from "@/detector-amplifier";
import { pwlDiode, seriesPwl } from "@/diode";

export interface DetectorCircuit {
  r02: number;
  r35: number;
  r36: number;
  r37: number;
  c10: number;
  e35: number;
  preThreshold: number;
  preOhm: number;
  r40: number;
  c06: number;
  attackThreshold: number;
  attackOhm: number;
  releaseThreshold: number;
  releaseOhm: number;
  rb: number;
  /** Rn38/Rn39 Thevenin voltage, relative to tp65's rest (taken as the baseline control voltage). */
  eb: number;
}

const rv = (band: Band, num: string): number => cardValue(`R${band}${num}`);

/** The band's detector circuit; baselineControlV maps the rest point onto the control line's volts. */
export function detectorCircuit(band: Band, baselineControlV: number): DetectorCircuit {
  const ref = DIODE_REFERENCE_CURRENTS;
  const rect = pwlDiode("1N914", ref.rectifier);
  const pre = seriesPwl(pwlDiode("1N914", ref.preIntegrator), pwlDiode("1N914", ref.preIntegrator));
  const attack = seriesPwl(pwlDiode("1N914", ref.integrator), pwlDiode("SFD108", ref.integrator));
  const release = pwlDiode("1N914", ref.integrator);
  const r38 = rv(band, "38");
  const r39 = rv(band, "39");
  const thevenin = (cardValue("rail_9v1") * r38) / (r38 + r39);
  return {
    r02: rect.onResistanceOhm,
    r35: rv(band, "35"),
    r36: rv(band, "36"),
    r37: rv(band, "37"),
    c10: cardValue(`C${band}10`),
    e35: cardValue("rail_3v2") - rectifierRest(band, ref.rectifier).restCathodeV,
    preThreshold: pre.thresholdV,
    preOhm: pre.onResistanceOhm,
    r40: rv(band, "40"),
    c06: cardValue(`C${band}06`),
    attackThreshold: attack.thresholdV,
    attackOhm: attack.onResistanceOhm,
    releaseThreshold: release.thresholdV,
    releaseOhm: release.onResistanceOhm,
    rb: (r38 * r39) / (r38 + r39),
    eb: thevenin - baselineControlV,
  };
}

/** The zero-signal equilibrium: tp67 = tp66 = tp65 = line = E35·r02/(r02 + Rn35). */
export function restLevel(c: DetectorCircuit): number {
  return (c.e35 * c.r02) / (c.r02 + c.r35);
}

export interface DetectorState {
  /** Cn10's voltage and current (into Cn10) after the last step. */
  v10: number;
  i10: number;
  /** The control line (Cn06's voltage) and its current. */
  line: number;
  i06: number;
  /** tp66 after the last step. */
  tp66: number;
}

export function restState(c: DetectorCircuit): DetectorState {
  const e0 = restLevel(c);
  return { v10: e0, i10: 0, line: e0, i06: 0, tp66: e0 };
}

const EPS = 1e-12;

/** The pre-integrator step's result: Cn10's voltage and current, tp66, and the rectifier node tp67 (relative). */
export interface PreIntegratorResult {
  v10: number;
  i10: number;
  tp66: number;
  tp67: number;
}

/** The integrator step's result: the control line, Cn06's current, and Qn09's emitter tp65 (relative). */
export interface IntegratorResult {
  line: number;
  i06: number;
  tp65: number;
}

/** Pre-integrator step: the new Cn10 voltage, its current, tp66 and tp67, for rectifier drive s >= 0. */
export function preIntegratorStep(c: DetectorCircuit, prev: DetectorState, s: number, h: number): PreIntegratorResult {
  const k = h / (2 * c.c10);
  const base = prev.v10 + k * prev.i10;
  const r3637 = c.r36 + c.r37;
  const gp = 1 / c.r02 + 1 / c.r35;
  // Region 1: rectifier on, Dn04-Dn05 off. p = (s/r02 + E35/R35 + v/(R36+R37)) / (gp + 1/(R36+R37)).
  {
    const den = gp + 1 / r3637;
    const pa = (s / c.r02 + c.e35 / c.r35) / den;
    const pb = 1 / r3637 / den;
    // i = (p - v)/r3637 = alpha + beta v
    const alpha = pa / r3637;
    const beta = (pb - 1) / r3637;
    const v = (base + k * alpha) / (1 - k * beta);
    const i = alpha + beta * v;
    const p = pa + pb * v;
    if (s - p >= -EPS && i * c.r36 <= c.preThreshold + EPS) return { v10: v, i10: i, tp66: v + i * c.r37, tp67: p };
  }
  // Region 2: rectifier on, Dn04-Dn05 on. d = p - q.
  {
    const gx = 1 / c.r36 + 1 / c.preOhm;
    const jt = c.preThreshold / c.preOhm;
    const dd = gp * (1 + c.r37 * gx) + gx;
    // d = (s/r02 + E35/R35 - gp·(v - R37·jt) + jt) / dd = da + db·v
    const da = (s / c.r02 + c.e35 / c.r35 + gp * c.r37 * jt + jt) / dd;
    const db = -gp / dd;
    const alpha = gx * da - jt;
    const beta = gx * db;
    const v = (base + k * alpha) / (1 - k * beta);
    const d = da + db * v;
    const i = alpha + beta * v;
    const q = v + c.r37 * i;
    const p = q + d;
    if (s - p >= -EPS && d >= c.preThreshold - EPS) return { v10: v, i10: i, tp66: q, tp67: p };
  }
  // Region 3: rectifier off: Cn10 discharges through Rn37, Rn36 and Rn35 toward E35.
  {
    const rs = c.r35 + c.r36 + c.r37;
    const alpha = c.e35 / rs;
    const beta = -1 / rs;
    const v = (base + k * alpha) / (1 - k * beta);
    const i = alpha + beta * v;
    const p = c.e35 - i * c.r35;
    if (s - p <= EPS) return { v10: v, i10: i, tp66: v + i * c.r37, tp67: p };
  }
  throw new Error(`pre-integrator: no consistent region for drive ${s} V, Cn10 at ${prev.v10} V`);
}

/**
 * Integrator step: the new control line (relative), Cn06's current and tp65, with Qn09 following
 * tp66. tp65 is tp66 while Qn09 conducts, and the network's value (Rn38 ∥ Rn39 and the
 * integrator) when it is cut off.
 */
export function integratorStep(c: DetectorCircuit, prev: DetectorState, tp66: number, h: number): IntegratorResult {
  const k = h / (2 * c.c06);
  const base = prev.line + k * prev.i06;
  const solve = (alpha: number, beta: number): { line: number; i: number } => {
    const line = (base + k * alpha) / (1 - k * beta);
    return { line, i: alpha + beta * line };
  };
  const t = tp66;
  const active = (line: number, i: number): boolean => (t - c.eb) / c.rb + i >= -EPS;
  // Active, no bypass diode.
  {
    const r = solve(t / c.r40, -1 / c.r40);
    const d = t - r.line;
    if (d <= c.attackThreshold + EPS && -d <= c.releaseThreshold + EPS && active(r.line, r.i)) return { line: r.line, i06: r.i, tp65: t };
  }
  // Active, Dn06-Dn07 (attack) on.
  {
    const r = solve(t / c.r40 + (t - c.attackThreshold) / c.attackOhm, -1 / c.r40 - 1 / c.attackOhm);
    if (t - r.line >= c.attackThreshold - EPS && active(r.line, r.i)) return { line: r.line, i06: r.i, tp65: t };
  }
  // Active, Dn08 (release) on.
  {
    const r = solve(t / c.r40 + (t + c.releaseThreshold) / c.releaseOhm, -1 / c.r40 - 1 / c.releaseOhm);
    if (r.line - t >= c.releaseThreshold - EPS && active(r.line, r.i)) return { line: r.line, i06: r.i, tp65: t };
  }
  // Qn09 cut off, Dn08 off: tp65 = (Eb/Rb + line/R40) / (1/Rb + 1/R40); i = (tp65 - line)/R40.
  {
    const g = 1 / c.rb + 1 / c.r40;
    const ta = c.eb / c.rb / g;
    const tb = 1 / c.r40 / g;
    const r = solve(ta / c.r40, (tb - 1) / c.r40);
    const t65 = ta + tb * r.line;
    if (t65 >= t - EPS && r.line - t65 <= c.releaseThreshold + EPS) return { line: r.line, i06: r.i, tp65: t65 };
  }
  // Qn09 cut off, Dn08 on.
  {
    const g = 1 / c.rb + 1 / c.r40 + 1 / c.releaseOhm;
    const ta = (c.eb / c.rb - c.releaseThreshold / c.releaseOhm) / g;
    const tb = (1 / c.r40 + 1 / c.releaseOhm) / g;
    // i = (t65 - line)/R40 + (t65 - line + thr)/rr
    const ga = 1 / c.r40 + 1 / c.releaseOhm;
    const alpha = ga * ta + c.releaseThreshold / c.releaseOhm;
    const beta = ga * (tb - 1);
    const r = solve(alpha, beta);
    const t65 = ta + tb * r.line;
    if (t65 >= t - EPS && r.line - t65 >= c.releaseThreshold - EPS) return { line: r.line, i06: r.i, tp65: t65 };
  }
  throw new Error(`integrator: no consistent region for tp66 ${tp66} V, line at ${prev.line} V`);
}

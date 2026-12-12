// Diodes of the detector and rectifier, modelled piecewise-linearly (Estimated).
//
// Each diode is a tangent to its SPICE model's forward characteristic at a stated
// reference current: off below thresholdV, then a resistance onResistanceOhm. The model
// parameters come from card values (1N914.*, SFD108.*, read from audio-circuits
// lib/sim/models at auditCommit). The thresholds are Estimated twice over: the models are
// stand-ins, and the tangent depends on the reference current chosen.
import { cardValue } from "@/card-values";

export type DiodeType = "1N914" | "SFD108";

/** I = IS·(e^(Vj/(N·VT)) - 1) + ISR·(e^(Vj/(NR·VT)) - 1), V = Vj + RS·I. */
export interface DiodeModel {
  type: DiodeType;
  is: number;
  n: number;
  rs: number;
  isr: number;
  nr: number;
}

export interface PwlDiode {
  type: DiodeType;
  referenceCurrentA: number;
  thresholdV: number;
  onResistanceOhm: number;
  evidenceClass: "Estimated";
}

const BOLTZMANN = 1.380649e-23;
const ELECTRON_CHARGE = 1.602176634e-19;
/** SPICE's nominal temperature TNOM, 27 °C. */
export const NOMINAL_KELVIN = 300.15;
export const THERMAL_VOLTAGE = (BOLTZMANN * NOMINAL_KELVIN) / ELECTRON_CHARGE;

export function diodeModel(type: DiodeType): DiodeModel {
  if (type === "1N914") {
    return { type, is: cardValue("1N914.IS"), n: cardValue("1N914.N"), rs: cardValue("1N914.RS"), isr: 0, nr: 1 };
  }
  return {
    type,
    is: cardValue("SFD108.IS"),
    n: cardValue("SFD108.N"),
    rs: cardValue("SFD108.RS"),
    isr: cardValue("SFD108.ISR"),
    nr: cardValue("SFD108.NR"),
  };
}

/** Current through the junction at junction voltage vj (series resistance excluded). */
export function diodeCurrent(m: DiodeModel, vj: number): number {
  const vt = THERMAL_VOLTAGE;
  return m.is * Math.expm1(vj / (m.n * vt)) + m.isr * Math.expm1(vj / (m.nr * vt));
}

function diodeConductance(m: DiodeModel, vj: number): number {
  const vt = THERMAL_VOLTAGE;
  return (m.is / (m.n * vt)) * Math.exp(vj / (m.n * vt)) + (m.isr / (m.nr * vt)) * Math.exp(vj / (m.nr * vt));
}

/** Junction voltage at current i, by bisection (the current is monotone in vj). */
function junctionVoltage(m: DiodeModel, i: number): number {
  let lo = 0;
  let hi = 2;
  if (diodeCurrent(m, hi) < i) throw new Error(`${m.type}: ${i} A needs a junction voltage above ${hi} V`);
  for (let k = 0; k < 200; k++) {
    const mid = 0.5 * (lo + hi);
    if (diodeCurrent(m, mid) < i) lo = mid;
    else hi = mid;
  }
  return 0.5 * (lo + hi);
}

/** The tangent of the model's forward characteristic at referenceCurrentA. */
export function pwlDiode(type: DiodeType, referenceCurrentA: number): PwlDiode {
  if (!(referenceCurrentA > 0)) throw new Error(`PWL diode needs a positive reference current, got ${referenceCurrentA}`);
  const m = diodeModel(type);
  const vj = junctionVoltage(m, referenceCurrentA);
  const r = 1 / diodeConductance(m, vj) + m.rs;
  const v = vj + m.rs * referenceCurrentA;
  return { type, referenceCurrentA, thresholdV: v - r * referenceCurrentA, onResistanceOhm: r, evidenceClass: "Estimated" };
}

/** Two PWL diodes in series: thresholds and resistances add. */
export function seriesPwl(a: PwlDiode, b: PwlDiode): { thresholdV: number; onResistanceOhm: number } {
  return { thresholdV: a.thresholdV + b.thresholdV, onResistanceOhm: a.onResistanceOhm + b.onResistanceOhm };
}

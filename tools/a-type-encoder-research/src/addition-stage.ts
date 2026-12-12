// The addition stage between the two sums: from the common line to pin 8, and through the
// record-mode link (S1, taken as an ideal closed contact) to pin 7 and the Output 2
// amplifier's record input.
//
// Circuit (summation-and-outputs.ts, SUMMATION and OUTPUT2_AMPLIFIER):
// - Q530 (BC168) follows the common line; its emitter is tp59. Its only DC emitter path is
//   R531 into Q531's base network; C533 blocks DC to the output.
// - Q531 (BC168) is a shunt-feedback inverter: R531 from tp59 to its base, R532 from its
//   collector (tp60) back to the base, R533 from base to ground, R530 the collector load
//   from 18 V. R537 joins tp60 to the clipper node tp58, which C531 and C532 (in series)
//   couple back to the common line. D531 and D532 sit across R537.
// - C533 couples tp59 to the output net, which R534 shunts to ground; R535 runs on to pin 8.
// - In record mode pin 8 is pin 7: R544 to ground, C540 and R542 into Q540's emitter (tp61,
//   R543 to ground), whose input resistance is re' (output-sum.ts).
//
// The common line is the driven node: its own load (C530, Q530's input, the R537 path) is
// carried by G_L in summation.ts, so it does not enter this transfer.
import { complex, mul, type Complex } from "@/analog";
import { cardValue } from "@/card-values";
import { THERMAL_VOLTAGE } from "@/diode";
import { GND, NodalNetwork } from "@/nodal";
import { recordPath } from "@/output-sum";

/** DC node voltages of the addition stage, from a simulated operating point. */
export interface AdditionOperatingPoint {
  tp59Volts: number;
  tp60Volts: number;
  tp58Volts: number;
}

export interface AdditionBias {
  /** Q531's base voltage, solved from KCL at tp60 and at the base. */
  q531BaseVolts: number;
  q531CollectorCurrentA: number;
  q530EmitterCurrentA: number;
  /** Q530's re = VT / Ie. */
  q530ReOhm: number;
  q531GmS: number;
  q531RpiOhm: number;
}

/**
 * Solve Q531's base voltage and collector current from the operating point. Two KCL
 * equations, both linear in (vb, Ic):
 *   at tp60: (18 V - tp60)/R530 = Ic + (tp60 - vb)/R532 + (tp60 - tp58)/R537;
 *   at Q531's base: (tp59 - vb)/R531 + (tp60 - vb)/R532 = vb/R533 + Ic/BF.
 * The DC current in D531/D532 (13 mV across them in the cited run) is neglected.
 */
export function additionBias(op: AdditionOperatingPoint): AdditionBias {
  const r530 = cardValue("R530");
  const r531 = cardValue("R531");
  const r532 = cardValue("R532");
  const r533 = cardValue("R533");
  const r537 = cardValue("R537");
  const rail = cardValue("rail_18v");
  const bf = cardValue("BC168.BF");
  const a = (rail - op.tp60Volts) / r530 - op.tp60Volts / r532 - (op.tp60Volts - op.tp58Volts) / r537;
  const vb =
    (op.tp59Volts / r531 + op.tp60Volts / r532 - a / bf) / (1 / r531 + 1 / r532 + 1 / r533 + 1 / (r532 * bf));
  const ic = a + vb / r532;
  const ie1 = (op.tp59Volts - vb) / r531;
  if (!(ic > 0) || !(ie1 > 0)) throw new Error(`addition stage not conducting: Ic(Q531) ${ic} A, Ie(Q530) ${ie1} A`);
  const gm = ic / THERMAL_VOLTAGE;
  return {
    q531BaseVolts: vb,
    q531CollectorCurrentA: ic,
    q530EmitterCurrentA: ie1,
    q530ReOhm: THERMAL_VOLTAGE / ie1,
    q531GmS: gm,
    q531RpiOhm: bf / gm,
  };
}

export interface AdditionTransfer {
  frequencyHz: number;
  /** tp59 / common line. */
  tp59: Complex;
  /** pin 8 (= pin 7 in record mode) / common line. */
  pin8: Complex;
  /**
   * The correction branch at the Output 2 summing node per volt on the common line, in the
   * units of the direct branch's weight 1: alpha · v(tp61)/re' · R541. It includes C540.
   */
  atSum: Complex;
}

/**
 * Small-signal transfer from the common line to tp59 and to pin 8 / pin 7, in record mode,
 * at frequencyHz. Transistor capacitances and output resistances are neglected; the
 * electrolytics are ideal capacitors.
 */
export function additionTransfer(op: AdditionOperatingPoint, tp61Volts: number, frequencyHz: number): AdditionTransfer {
  const bias = additionBias(op);
  const rec = recordPath(tp61Volts);
  const w = 2 * Math.PI * frequencyHz;
  const cap = (c: number): Complex => complex(0, w * c);
  const c531 = cardValue("C531");
  const c532 = cardValue("C532");
  const net = new NodalNetwork("line")
    .conductance("line", "tp59", 1 / bias.q530ReOhm)
    .conductance("tp59", "q531_base", 1 / cardValue("R531"))
    .conductance("q531_base", "tp60", 1 / cardValue("R532"))
    .conductance("q531_base", GND, 1 / cardValue("R533") + 1 / bias.q531RpiOhm)
    .vccs("tp60", GND, "q531_base", bias.q531GmS)
    .conductance("tp60", GND, 1 / cardValue("R530"))
    .conductance("tp60", "tp58", 1 / cardValue("R537"))
    .admittance("line", "tp58", cap((c531 * c532) / (c531 + c532)))
    .admittance("tp59", "output", cap(cardValue("C533")))
    .conductance("output", GND, 1 / cardValue("R534"))
    .conductance("output", "pin8", 1 / cardValue("R535"))
    .conductance("pin8", GND, 1 / cardValue("R544"))
    .admittance("pin8", "record_coupled", cap(cardValue("C540")))
    .conductance("record_coupled", "tp61", 1 / cardValue("R542"))
    .conductance("tp61", GND, 1 / cardValue("R543") + 1 / rec.emitterInputOhm);
  const v = net.solve();
  const tp59 = v.get("tp59");
  const pin8 = v.get("pin8");
  const tp61 = v.get("tp61");
  if (tp59 === undefined || pin8 === undefined || tp61 === undefined) {
    throw new Error("addition stage solve lost a node");
  }
  const k = (rec.alpha * cardValue("R541")) / rec.emitterInputOhm;
  return { frequencyHz, tp59, pin8, atSum: mul(tp61, complex(k)) };
}

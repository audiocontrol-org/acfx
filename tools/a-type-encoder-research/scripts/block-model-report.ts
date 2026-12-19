// Usage: bun scripts/block-model-report.ts > ../../docs/a-type-encoder/research/data/block-model-report.txt
// The derivations block-model.md quotes: the correction-sum weights and the common-line load,
// the addition stage from the common line to pin 8 / pin 7, the output-sum weights, and the
// limiter knee. Card values come from card-values.json; the Simulated inputs are
// audio-circuits figures at auditCommit, cited beside each constant.
import { abs, toDbDeg } from "@/analog";
import { additionBias, additionTransfer } from "@/addition-stage";
import { cardValue, loadCardValuesFile } from "@/card-values";
import { THERMAL_VOLTAGE } from "@/diode";
import { limiterKnee, limiterNetwork, limiterOutput } from "@/limiter";
import { idealRecordWeight, output2Gain, recordPath } from "@/output-sum";
import {
  BANDS,
  correctionWeight,
  correctionWeightAt,
  impliedLineLoad,
  mixingResistor,
  onConductance,
  riseDb,
  type Band,
} from "@/summation";

// audio-circuits docs/cat22/transcription-simulated.md, "Card model", "Lift at the full
// summing node" (Simulated): line / drive with the other outputs held at 0 V.
const FULL_NODE_TABLE: ReadonlyArray<{ band: Band; hz: number; stock: number; off12: number }> = [
  { band: 3, hz: 1000, stock: 0.25133, off12: 0.41875 },
  { band: 3, hz: 9000, stock: 0.24699, off12: 0.39952 },
  { band: 3, hz: 20000, stock: 0.23166, off12: 0.34287 },
  { band: 4, hz: 1000, stock: 0.23393, off12: 0.38975 },
  { band: 4, hz: 9000, stock: 0.22988, off12: 0.37185 },
  { band: 4, hz: 20000, stock: 0.21561, off12: 0.31913 },
];
// Same section, "Operating point, against the manual" (Simulated, the summing fixture).
const ADDITION_OP = { tp59Volts: 6.173, tp60Volts: 3.807, tp58Volts: 3.82 };
// Same file, "Output 2 amplifier", "Operating point" and "AC transfers to pin 4" (Simulated).
const TP61_VOLTS = 1.174;
const TP33_TO_PIN4_1KHZ = 1.6739;
const PIN7_TO_PIN4_1KHZ = 2.2908;
// Same file, "Encoder composition", routing table, mode record (Simulated, placeholder AOT;
// that network's DC levels are far from the card's: docs/cat22/encoder-bias-diagnostic.md,
// "Readings": common line 3.06 V, tp60 8.90 V).
const ENCODER_PIN8 = 0.06325;
const ENCODER_LINE = 0.06686;
// Operating points recorded in audio-circuits, each with its small-signal routing where one
// is recorded (Simulated):
// - summing fixture: transcription-simulated.md, "Lift at the full summing node";
// - original fit: encoder-bias-diagnostic.md, "Fitted values", "Original fit" (tp59, tp60,
//   tp58; pin 8 1.4450 and common line 1.4867 per volt at pin 10, record, 1 kHz);
// - refit card: encoder-bias-diagnostic.md, "Fitted values", "Refit card" (tp59, tp60, tp58;
//   no common-line routing figure is recorded there).
const OP_ROWS: ReadonlyArray<{
  name: string;
  op: { tp59Volts: number; tp60Volts: number; tp58Volts: number };
  simulated: { pin8: number; line: number } | null;
}> = [
  { name: "summing fixture", op: ADDITION_OP, simulated: null },
  { name: "original fit", op: { tp59Volts: 6.756, tp60Volts: 2.993, tp58Volts: 3.012 }, simulated: { pin8: 1.445, line: 1.4867 } },
  { name: "refit card", op: { tp59Volts: 6.948, tp60Volts: 2.725, tp58Volts: 2.746 }, simulated: null },
];

const ALL: readonly Band[] = BANDS;
const OFF12: readonly Band[] = [3, 4];
const f = (x: number, d = 5): string => x.toFixed(d);
const pct = (a: number, b: number): string => f(((a - b) / b) * 100, 2);

const card = loadCardValuesFile();
console.log(`block-model-report: card values at auditCommit ${card.auditCommit}`);
console.log(`thermal voltage VT = ${f(THERMAL_VOLTAGE * 1000, 3)} mV (300.15 K, Estimated)`);

console.log("\n== Correction sum: common line at Q530's base ==");
for (const b of ALL) console.log(`R${b}09 = ${mixingResistor(b)} ohm, G = ${f((1 / mixingResistor(b)) * 1e6, 3)} uS`);
console.log(`sum G, all bands = ${f(onConductance(ALL) * 1e3)} mS (${f(1 / onConductance(ALL), 1)} ohm)`);
console.log(`sum G, bands 3-4 = ${f(onConductance(OFF12) * 1e3)} mS (${f(1 / onConductance(OFF12), 1)} ohm)`);

console.log("\nResistive weights (line loaded by the Rn09 only; Derived):");
console.log("band | stock | bands 1-2 off | rise dB");
for (const b of ALL) {
  const stock = correctionWeight(b, ALL, 0);
  const off = OFF12.includes(b) ? correctionWeight(b, OFF12, 0) : null;
  console.log(`${b} | ${f(stock)} | ${off === null ? "off" : f(off)} | ${off === null ? "-" : f(riseDb(stock, off), 3)}`);
}

const c530 = cardValue("C530");
console.log("\nLine load G_L, fitted to the Simulated 1 kHz stock figure with C530 in parallel (Y_L = G_L + j w C530):");
const loads: number[] = [];
for (const row of FULL_NODE_TABLE.filter((r) => r.hz === 1000)) {
  const gl = impliedLineLoad(row.band, ALL, row.stock, c530, row.hz);
  loads.push(gl);
  console.log(`band ${row.band}: stock ${row.stock} at 1 kHz -> G_L = ${f(gl * 1e6, 3)} uS (${f(1 / gl / 1000, 3)} kohm)`);
}
const gl = loads.reduce((s, x) => s + x, 0) / loads.length;
console.log(`mean G_L = ${f(gl * 1e6, 3)} uS (${f(1 / gl / 1000, 3)} kohm)`);
for (const hz of [1000, 9000, 20000]) {
  console.log(`C530 reactance at ${hz} Hz = ${f(1 / (2 * Math.PI * hz * c530) / 1000, 2)} kohm`);
}
console.log("\nModel against the Simulated full-node table. The 1 kHz stock cells are fit residuals (G_L was fitted there).");
console.log("band | Hz | model stock | Simulated stock | model off | Simulated off | model rise dB | Simulated rise dB");
for (const row of FULL_NODE_TABLE) {
  const stock = abs(correctionWeightAt(row.band, ALL, gl, c530, row.hz));
  const off = abs(correctionWeightAt(row.band, OFF12, gl, c530, row.hz));
  console.log(
    `${row.band} | ${row.hz} | ${f(stock)} | ${row.stock} | ${f(off)} | ${row.off12} | ` +
      `${f(riseDb(stock, off), 3)} | ${f(riseDb(row.stock, row.off12), 3)}`,
  );
}
console.log("band | stock weight | bands 1-2 off weight (G_L + j w C530, 1 kHz)");
for (const b of ALL) {
  const stock = abs(correctionWeightAt(b, ALL, gl, c530, 1000));
  const off = OFF12.includes(b) ? f(abs(correctionWeightAt(b, OFF12, gl, c530, 1000))) : "off";
  console.log(`${b} | ${f(stock)} | ${off}`);
}

console.log("\n== Output sum: Output 2 amplifier summing node (Q541 base) ==");
console.log(`R541 = ${cardValue("R541")}, R542 = ${cardValue("R542")}, R543 = ${cardValue("R543")}, R544 = ${cardValue("R544")} ohm`);
console.log(`R540 = ${cardValue("R540")}, R545 = ${cardValue("R545")} ohm (Q540 base, no bypass)`);
console.log(`R548 = ${cardValue("R548")}, R547 = ${cardValue("R547")} ohm; gain 1 + R548/R547 = ${f(output2Gain())} (Derived)`);
console.log(`idealised record weight R541/R542 = ${f(idealRecordWeight())} (Derived; re' = 0, alpha = 1)`);
const rp = recordPath(TP61_VOLTS);
console.log(`Q540 Ie = tp61 / R543 = ${f(rp.emitterCurrentA * 1e6, 2)} uA (tp61 ${TP61_VOLTS} V Simulated)`);
console.log(`re = VT / Ie = ${f(rp.reOhm, 1)} ohm`);
console.log(`Rb = R540 || R545 = ${f(rp.baseResistanceOhm, 1)} ohm; Rb/(BF+1) = ${f(rp.emitterInputOhm - rp.reOhm, 2)} ohm`);
console.log(`re' = re + Rb/(BF+1) = ${f(rp.emitterInputOhm, 1)} ohm`);
console.log(`alpha = BF/(1+BF) = ${f(rp.alpha)} (BC169.BF ${cardValue("BC169.BF")}, Estimated)`);
console.log(`Q540 transconductance = ${f(rp.transconductanceS * 1e6, 3)} uS per volt at pin 7`);
console.log(`record weight at the sum (x R541) = ${f(rp.weightAtSum)} (Derived)`);
const simRatio = PIN7_TO_PIN4_1KHZ / TP33_TO_PIN4_1KHZ;
console.log(
  `Simulated ratio (pin7->pin4)/(tp33->pin4) at 1 kHz = ${PIN7_TO_PIN4_1KHZ}/${TP33_TO_PIN4_1KHZ} = ${f(simRatio)}; ` +
    `derived differs by ${pct(rp.weightAtSum, simRatio)}% (${f(20 * Math.log10(rp.weightAtSum / simRatio), 3)} dB)`,
);
console.log(`direct weight to pin 4: Simulated ${TP33_TO_PIN4_1KHZ} vs gain ${f(output2Gain())} (${pct(TP33_TO_PIN4_1KHZ, output2Gain())}%)`);
console.log(`record weight to pin 4 (derived x gain) = ${f(rp.weightAtSum * output2Gain())} vs Simulated ${PIN7_TO_PIN4_1KHZ}`);
console.log(`pin 7 input impedance R544 || (R542 + re'||R543) = ${f(rp.pin7InputOhm, 1)} ohm`);
console.log(`C540 against R542 + re'||R543: corner ${f(rp.c540CornerHz, 3)} Hz`);

console.log("\n== Addition stage: common line to pin 8 / pin 7 (record mode), Derived ==");
console.log(`operating point (Simulated, summing fixture): tp59 ${ADDITION_OP.tp59Volts} V, tp60 ${ADDITION_OP.tp60Volts} V, tp58 ${ADDITION_OP.tp58Volts} V`);
const bias = additionBias(ADDITION_OP);
console.log(`BC168.BF = ${cardValue("BC168.BF")} (Estimated stand-in, Q530 and Q531)`);
console.log(`Q531 base ${f(bias.q531BaseVolts, 4)} V, Ic ${f(bias.q531CollectorCurrentA * 1e3, 4)} mA, gm ${f(bias.q531GmS * 1e3, 2)} mS, rpi ${f(bias.q531RpiOhm, 1)} ohm`);
console.log(`Q530 Ie = (tp59 - Q531 base)/R531 = ${f(bias.q530EmitterCurrentA * 1e3, 4)} mA, re = ${f(bias.q530ReOhm, 2)} ohm`);
console.log("Hz | tp59/line dB | deg | pin8/line | dB | deg | at sum (x R541) | dB | deg");
for (const hz of [20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000]) {
  const t = additionTransfer(ADDITION_OP, TP61_VOLTS, hz);
  const a = toDbDeg(t.tp59);
  const p = toDbDeg(t.pin8);
  const s = toDbDeg(t.atSum);
  console.log(
    `${hz} | ${f(a.magnitudeDb, 4)} | ${f(a.phaseDeg, 3)} | ${f(abs(t.pin8))} | ${f(p.magnitudeDb, 4)} | ${f(p.phaseDeg, 3)} | ` +
      `${f(abs(t.atSum))} | ${f(s.magnitudeDb, 4)} | ${f(s.phaseDeg, 3)}`,
  );
}
console.log("\npin 8 / common line at 1 kHz, record, at each recorded operating point:");
console.log("operating point | tp59 | tp60 | tp58 | Q530 re ohm | Q531 Ic mA | derived | Simulated | derived - Simulated");
for (const row of OP_ROWS) {
  const t = additionTransfer(row.op, TP61_VOLTS, 1000);
  const b = additionBias(row.op);
  const sim = row.simulated === null ? null : row.simulated.pin8 / row.simulated.line;
  console.log(
    `${row.name} | ${row.op.tp59Volts} | ${row.op.tp60Volts} | ${row.op.tp58Volts} | ${f(b.q530ReOhm, 2)} | ` +
      `${f(b.q531CollectorCurrentA * 1e3, 4)} | ${f(abs(t.pin8))} | ${sim === null ? "none recorded" : f(sim)} | ` +
      `${sim === null ? "-" : `${pct(abs(t.pin8), sim)}% (${f(20 * Math.log10(abs(t.pin8) / sim), 3)} dB)`}`,
  );
}
const encoderRatio = ENCODER_PIN8 / ENCODER_LINE;
console.log(
  `placeholder encoder composition (not comparable: tp60 8.90 V, common line 3.06 V DC): ` +
    `${ENCODER_PIN8}/${ENCODER_LINE} = ${f(encoderRatio)} (${f(20 * Math.log10(encoderRatio), 3)} dB)`,
);

console.log("\n== Limiter: static clipper (Estimated 1N914 model) ==");
const ref = limiterNetwork(1);
for (const b of ALL) {
  const n = limiterNetwork(b);
  const caps = [cardValue(`C${b}04`), cardValue(`C${b}05`)];
  const diodes = [`D${b}00`, `D${b}01`].map((d) => card.semiconductors.find((s) => s.designator === d)?.type);
  if (n.rn19 !== ref.rn19 || n.rn20 !== ref.rn20) throw new Error(`band ${b} Rn19/Rn20 differ from band 1`);
  if (caps.some((c) => c !== cardValue("C104"))) throw new Error(`band ${b} Cn04/Cn05 differ from band 1`);
  if (diodes.some((t) => t !== "1N914")) throw new Error(`band ${b} Dn00/Dn01 are not both 1N914`);
}
console.log(`every band: Rn19 = ${ref.rn19}, Rn20 = ${ref.rn20} ohm, Cn04 = Cn05 = ${cardValue("C104")} F, Dn00 = Dn01 = 1N914 (checked)`);
console.log(`divider = ${f(ref.divider)}; Rth = ${f(ref.rthOhm, 1)} ohm`);
console.log(`1N914: IS = ${cardValue("1N914.IS")} A, N = ${cardValue("1N914.N")}, RS = ${cardValue("1N914.RS")} ohm`);
const knee = limiterKnee(1);
console.log(`knee (pair conductance = 1/Rth, incremental gain dv/dVth halved): node ${f(knee.nodeVolts, 4)} V, pair current ${f(knee.pairCurrentA * 1e6, 3)} uA, amp output ${f(knee.ampVolts, 4)} V`);
console.log(`knee as the Thevenin (diodes-absent) output Vth = amp x divider: ${f(knee.ampVolts * ref.divider, 4)} V`);
console.log("amp output V | Vth V | limiter node V | node / Vth");
for (const v of [0.1, 0.2, 0.4, 0.6, 0.8, 1.0, 1.5, 2.0, 3.0, 5.0]) {
  const out = limiterOutput(1, v);
  console.log(`${f(v, 2)} | ${f(v * ref.divider, 4)} | ${f(out, 4)} | ${f(out / (v * ref.divider), 4)}`);
}

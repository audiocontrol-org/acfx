// Usage: bun scripts/block-model-report.ts > ../../docs/a-type-encoder/research/data/block-model-report.txt
// The derivations block-model.md quotes: the correction-sum weights, the line load implied by
// the audio-circuits full-node simulation, the output-sum weights, and the limiter knee. Card
// values come from card-values.json; the Simulated inputs are audio-circuits figures at
// auditCommit, cited beside each constant.
import { cardValue, loadCardValuesFile } from "@/card-values";
import { limiterKnee, limiterNetwork, limiterOutput } from "@/limiter";
import {
  BANDS,
  correctionWeight,
  idealRecordWeight,
  impliedLineLoad,
  mixingResistor,
  output2Gain,
  recordPath,
  riseDb,
  type Band,
} from "@/summation";
import { THERMAL_VOLTAGE } from "@/diode";

// audio-circuits docs/cat22/transcription-simulated.md, "Card model", "Lift at the full
// summing node", 1 kHz rows (Simulated): line / drive with the other outputs held at 0 V.
const FULL_NODE_1KHZ: ReadonlyArray<{ band: Band; stock: number; off12: number }> = [
  { band: 3, stock: 0.25133, off12: 0.41875 },
  { band: 4, stock: 0.23393, off12: 0.38975 },
];
// The whole table of that section (Simulated), every frequency.
const FULL_NODE_TABLE: ReadonlyArray<{ band: Band; hz: number; stock: number; off12: number }> = [
  { band: 3, hz: 1000, stock: 0.25133, off12: 0.41875 },
  { band: 3, hz: 9000, stock: 0.24699, off12: 0.39952 },
  { band: 3, hz: 20000, stock: 0.23166, off12: 0.34287 },
  { band: 4, hz: 1000, stock: 0.23393, off12: 0.38975 },
  { band: 4, hz: 9000, stock: 0.22988, off12: 0.37185 },
  { band: 4, hz: 20000, stock: 0.21561, off12: 0.31913 },
];
// Same file, "Output 2 amplifier", "Operating point" and "AC transfers to pin 4" (Simulated).
const TP61_VOLTS = 1.174;
const TP33_TO_PIN4_1KHZ = 1.6739;
const PIN7_TO_PIN4_1KHZ = 2.2908;

const ALL: readonly Band[] = BANDS;
const OFF12: readonly Band[] = [3, 4];
const f = (x: number, d = 5): string => x.toFixed(d);

const card = loadCardValuesFile();
console.log(`block-model-report: card values at auditCommit ${card.auditCommit}`);
console.log(`thermal voltage VT = ${f(THERMAL_VOLTAGE * 1000, 3)} mV (300.15 K, Estimated)`);

console.log("\n== Correction sum: common line at Q530's base ==");
for (const b of ALL) console.log(`R${b}09 = ${mixingResistor(b)} ohm, G = ${f((1 / mixingResistor(b)) * 1e6, 3)} uS`);
const gAll = ALL.reduce((s, b) => s + 1 / mixingResistor(b), 0);
const gOff = OFF12.reduce((s, b) => s + 1 / mixingResistor(b), 0);
console.log(`sum G, all bands = ${f(gAll * 1e3)} mS (${f(1 / gAll, 1)} ohm)`);
console.log(`sum G, bands 3-4 = ${f(gOff * 1e3)} mS (${f(1 / gOff, 1)} ohm)`);

console.log("\nResistive weights (line loaded by the Rn09 only; Derived):");
console.log("band | stock | bands 1-2 off | rise dB");
for (const b of ALL) {
  const stock = correctionWeight(b, ALL, 0);
  const off = OFF12.includes(b) ? correctionWeight(b, OFF12, 0) : null;
  console.log(`${b} | ${f(stock)} | ${off === null ? "off" : f(off)} | ${off === null ? "-" : f(riseDb(stock, off), 3)}`);
}

console.log("\nLine load implied by the Simulated full-node figures at 1 kHz (Derived from Simulated):");
const loads: number[] = [];
for (const row of FULL_NODE_1KHZ) {
  const gl = impliedLineLoad(row.band, ALL, row.stock);
  loads.push(gl);
  const predictedOff = correctionWeight(row.band, OFF12, gl);
  console.log(
    `band ${row.band}: stock ${row.stock} -> G_L = ${f(gl * 1e6, 2)} uS (${f(1 / gl / 1000, 2)} kohm); ` +
      `predicted off ${f(predictedOff)} vs Simulated ${row.off12} (${f(((predictedOff - row.off12) / row.off12) * 100, 3)}%); ` +
      `rise ${f(riseDb(row.stock, row.off12), 3)} dB`,
  );
}
const gl = loads.reduce((s, x) => s + x, 0) / loads.length;
console.log(`mean G_L = ${f(gl * 1e6, 2)} uS (${f(1 / gl / 1000, 2)} kohm)`);
console.log("band | stock weight | bands 1-2 off weight | rise dB (with mean G_L)");
for (const b of ALL) {
  const stock = correctionWeight(b, ALL, gl);
  const off = OFF12.includes(b) ? correctionWeight(b, OFF12, gl) : null;
  console.log(`${b} | ${f(stock)} | ${off === null ? "off" : f(off)} | ${off === null ? "-" : f(riseDb(stock, off), 3)}`);
}
const c530 = cardValue("C530");
for (const hz of [1000, 9000, 20000]) {
  console.log(`C530 reactance at ${hz} Hz = ${f(1 / (2 * Math.PI * hz * c530) / 1000, 2)} kohm`);
}

console.log("\nLine admittance model Y_L = G_L + j w C530 against the Simulated full-node table (Derived):");
console.log("band | Hz | model stock | Simulated stock | model off | Simulated off | model rise dB | Simulated rise dB");
for (const row of FULL_NODE_TABLE) {
  const b = 1 / mixingResistor(row.band);
  const wc = 2 * Math.PI * row.hz * c530;
  const stock = b / Math.hypot(gAll + gl, wc);
  const off = b / Math.hypot(gOff + gl, wc);
  console.log(
    `${row.band} | ${row.hz} | ${f(stock)} | ${row.stock} | ${f(off)} | ${row.off12} | ` +
      `${f(riseDb(stock, off), 3)} | ${f(riseDb(row.stock, row.off12), 3)}`,
  );
}

console.log("\n== Output sum: Output 2 amplifier summing node (Q541 base) ==");
console.log(`R541 = ${cardValue("R541")}, R542 = ${cardValue("R542")}, R543 = ${cardValue("R543")}, R544 = ${cardValue("R544")} ohm`);
console.log(`R548 = ${cardValue("R548")}, R547 = ${cardValue("R547")} ohm; gain 1 + R548/R547 = ${f(output2Gain())} (Derived)`);
console.log(`idealised record weight R541/R542 = ${f(idealRecordWeight())} (Derived; re = 0, alpha = 1)`);
const rp = recordPath(TP61_VOLTS);
console.log(`Q540 Ie = tp61 / R543 = ${f(rp.emitterCurrentA * 1e6, 2)} uA (tp61 ${TP61_VOLTS} V Simulated)`);
console.log(`re = VT / Ie = ${f(rp.reOhm, 1)} ohm; alpha = BF/(1+BF) = ${f(rp.alpha)} (BC169.BF ${cardValue("BC169.BF")}, Estimated)`);
console.log(`Q540 transconductance = ${f(rp.transconductanceS * 1e6, 3)} uS per volt at pin 7`);
console.log(`record weight at the sum (x R541) = ${f(rp.weightAtSum)} (Derived from card values and the Simulated tp61)`);
const simRatio = PIN7_TO_PIN4_1KHZ / TP33_TO_PIN4_1KHZ;
console.log(
  `Simulated ratio (pin7->pin4)/(tp33->pin4) at 1 kHz = ${PIN7_TO_PIN4_1KHZ}/${TP33_TO_PIN4_1KHZ} = ${f(simRatio)}; ` +
    `derived differs by ${f(((rp.weightAtSum - simRatio) / simRatio) * 100, 2)}%`,
);
console.log(`direct weight to pin 4: Simulated ${TP33_TO_PIN4_1KHZ} vs gain ${f(output2Gain())} (${f(((TP33_TO_PIN4_1KHZ - output2Gain()) / output2Gain()) * 100, 2)}%)`);
console.log(`record weight to pin 4 (derived x gain) = ${f(rp.weightAtSum * output2Gain())} vs Simulated ${PIN7_TO_PIN4_1KHZ}`);
console.log(`pin 7 input impedance R544 || (R542 + re||R543) = ${f(rp.pin7InputOhm, 1)} ohm`);
const c540 = cardValue("C540");
const corner = 1 / (2 * Math.PI * c540 * (cardValue("R542") + rp.reOhm));
console.log(`C540 with R542 + re: corner ${f(corner, 3)} Hz`);

console.log("\n== Limiter: static clipper (Estimated 1N914 model) ==");
const ref = limiterNetwork(1);
for (const b of ALL) {
  const n = limiterNetwork(b);
  if (n.rn19 !== ref.rn19 || n.rn20 !== ref.rn20) throw new Error(`band ${b} limiter values differ from band 1`);
}
console.log(`every band: Rn19 = ${ref.rn19}, Rn20 = ${ref.rn20} ohm; divider = ${f(ref.divider)}; Rth = ${f(ref.rthOhm, 1)} ohm`);
console.log(`1N914: IS = ${cardValue("1N914.IS")} A, N = ${cardValue("1N914.N")}, RS = ${cardValue("1N914.RS")} ohm`);
const knee = limiterKnee(1);
console.log(`knee (pair conductance = 1/Rth): node ${f(knee.nodeVolts, 4)} V, pair current ${f(knee.pairCurrentA * 1e6, 3)} uA, amp output ${f(knee.ampVolts, 4)} V`);
console.log(`knee as the Thevenin (diodes-absent) output Vth = amp x divider: ${f(knee.ampVolts * ref.divider, 4)} V`);
console.log("amp output V | Vth V | limiter node V | node / Vth");
for (const v of [0.1, 0.2, 0.4, 0.6, 0.8, 1.0, 1.5, 2.0, 3.0, 5.0]) {
  const out = limiterOutput(1, v);
  console.log(`${f(v, 2)} | ${f(v * ref.divider, 4)} | ${f(out, 4)} | ${f(out / (v * ref.divider), 4)}`);
}

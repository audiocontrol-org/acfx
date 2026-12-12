// Usage: bun scripts/detector-report.ts > ../../docs/a-type-encoder/research/data/detector-report.txt
// The four DetectorBand records, their time-constant breakdown, the Estimated corrections
// (finite amplifier gain, coupling corners, rectifier rest point, PWL diodes) and the
// loop-resolution error bound as a function of the loop gain T0.
import { bilinear } from "@/bilinear";
import { cardValue, loadCardValuesFile } from "@/card-values";
import {
  BANDS,
  DIODE_REFERENCE_CURRENTS,
  amplifierGain,
  detectorBand,
  detectorChain,
  detectorTimeConstants,
  detectorWeights,
  splitterGains,
  type DetectorState,
} from "@/detector";
import { amplifierOperatingPoint, couplingCorners, finiteAmplifierGain, rectifierRest } from "@/detector-amplifier";
import {
  ITERATION_TOLERANCE,
  SINE_CREST_FACTOR,
  idealLimiterLoopGain,
  loopResolutionBound,
  type LoopCase,
  type LoopMethod,
} from "@/detector-loop";
import { THERMAL_VOLTAGE, pwlDiode } from "@/diode";

const RATES = [44100, 48000, 88200, 96000] as const;
const STATES: readonly DetectorState[] = ["slow", "fast-attack"];
const LOOP_GAINS = [0, 0.01, 0.03, 0.1, 0.3, 1, 2, 3, 10, 30, 100] as const;

const ms = (s: number): string => (s * 1e3).toFixed(3);
const g = (x: number, p = 4): string => x.toPrecision(p);
const db = (x: number): string => (20 * Math.log10(x)).toFixed(3);
const out: string[] = [];
const line = (s = ""): void => {
  out.push(s);
};

line("Detector, rectifier and integrator report (scripts/detector-report.ts)");
line(`card values: audio-circuits auditCommit ${loadCardValuesFile().auditCommit}`);
line(`thermal voltage at 300.15 K: ${(THERMAL_VOLTAGE * 1e3).toFixed(4)} mV`);
line();

line("== DetectorBand records ==");
for (const band of BANDS) line(JSON.stringify(detectorBand(band)));
line();

line("== PWL diodes (Estimated): tangent to the SPICE model at the reference current ==");
line("type    Iref(mA)  threshold(V)  r_on(ohm)");
for (const type of ["1N914", "SFD108"] as const) {
  for (const i of [1e-5, 1e-4, 1e-3, 1e-2]) {
    const d = pwlDiode(type, i);
    line(`${type.padEnd(7)} ${(i * 1e3).toString().padStart(8)}  ${d.thresholdV.toFixed(4).padStart(12)}  ${g(d.onResistanceOhm).padStart(9)}`);
  }
}
line(
  `reference currents used: rectifier ${DIODE_REFERENCE_CURRENTS.rectifier * 1e3} mA, pre-integrator ` +
    `${DIODE_REFERENCE_CURRENTS.preIntegrator * 1e3} mA, integrator ${DIODE_REFERENCE_CURRENTS.integrator * 1e3} mA`,
);
line();

line("== Mix, gain and splitter (Derived) ==");
for (const band of BANDS) {
  const w = detectorWeights(band);
  const s = splitterGains(band);
  line(
    `band ${band}: input ${w.input.toFixed(5)} output ${w.output.toFixed(5)} source ${g(w.sourceOhm, 5)} ohm; ` +
      `gain ${amplifierGain(band).toFixed(4)} (${db(amplifierGain(band))} dB); splitter emitter ${s.emitter} collector ${s.collector}`,
  );
}
line();

line("== Time constants (ms) ==");
line("band  preZero preCharge preFast preRelease intSlow intFastAtk intFastRel  smallSigAtk attack release");
for (const band of BANDS) {
  const t = detectorTimeConstants(band);
  const cols = [
    t.preZeroSeconds,
    t.preChargeSeconds,
    t.preFastChargeSeconds,
    t.preReleaseSeconds,
    t.integratorSlowSeconds,
    t.integratorFastAttackSeconds,
    t.integratorFastReleaseSeconds,
    t.smallSignalAttackSeconds,
    t.attackSeconds,
    t.releaseSeconds,
  ];
  line(`${band}     ${cols.map((x) => ms(x).padStart(9)).join(" ")}`);
}
const t1 = detectorTimeConstants(1);
line(
  `thresholds (V): pre-integrator bypass Dn04+Dn05 ${t1.diodes.preIntegrator.thresholdV.toFixed(4)}, ` +
    `integrator attack Dn06+Dn07 ${t1.diodes.integratorAttack.thresholdV.toFixed(4)}, ` +
    `integrator release Dn08 ${t1.diodes.integratorRelease.thresholdV.toFixed(4)}`,
);
line(`integrator ratio band 1 / band 3: ${(t1.integratorSlowSeconds / detectorTimeConstants(3).integratorSlowSeconds).toFixed(6)} (C106/C306 ${(cardValue("C106") / cardValue("C306")).toFixed(6)})`);
line();

line("== Sensitivity of attack to the integrator diodes' reference current (Estimated) ==");
for (const band of BANDS) {
  const row = [1e-4, 1e-3, 1e-2].map((i) => {
    const t = detectorTimeConstants(band, { ...DIODE_REFERENCE_CURRENTS, integrator: i });
    return `${i * 1e3} mA: intFastAtk ${ms(t.integratorFastAttackSeconds)} attack ${ms(t.attackSeconds)}`;
  });
  line(`band ${band}: ${row.join("; ")}`);
}
line();

line("== Amplifier corrections (Estimated: Vbe, BC169.BF stand-in) ==");
for (const band of BANDS) {
  for (const vbe of [0.6, 0.65, 0.7]) {
    const op = amplifierOperatingPoint(band, vbe);
    const k = couplingCorners(band, vbe);
    const ratio = finiteAmplifierGain(band, vbe) / amplifierGain(band);
    line(
      `band ${band} Vbe ${vbe}: Ic ${(op.collectorCurrentA * 1e3).toFixed(3)} mA, Vc ${op.collectorV.toFixed(3)} V, ` +
        `load ${g(op.loadOhm)} ohm, splitter re ${op.splitterReOhm.toFixed(2)} ohm; finite/ideal gain ${db(ratio)} dB; ` +
        `corners Cn07 ${k.c07Hz.toFixed(2)} Hz, Cn08 ${k.c08Hz.toFixed(2)} Hz, Cn09 ${k.c09Hz.toFixed(2)} Hz`,
    );
  }
}
line();

line("== Finite/ideal amplifier gain against transistor beta (Vbe 0.65; Estimated) ==");
line(
  [100, 200, 400, 800]
    .map((beta) => `beta ${beta}: ${db(finiteAmplifierGain(1, 0.65, beta) / amplifierGain(1))} dB`)
    .join("; ") + " (all bands share the detector values)",
);
line();

line("== Rectifier rest point (PWL Dn02/Dn03; Estimated) ==");
for (const band of BANDS) {
  const row = [1e-5, 1e-4, 1e-3, 1e-2].map((i) => {
    const r = rectifierRest(band, i);
    return `${i * 1e3} mA: Vth ${r.thresholdV.toFixed(3)} dead zone ${r.deadZoneV.toFixed(3)} V rest ${r.restCathodeV.toFixed(3)} V`;
  });
  line(`band ${band}: ${row.join("; ")}`);
}
line();

line("== Loop gain T0 for an ideal limiter: (Rn26/Rn25)·G, G the compressor gain ==");
for (const band of BANDS) {
  const k = idealLimiterLoopGain(band, 1);
  const span = [0, 10, 20, 30].map((a) => `${a} dB atten: ${g(k * Math.pow(10, -a / 20))}·G0`).join(", ");
  line(`band ${band}: Rn26/Rn25 = ${k.toFixed(5)}; ${span}`);
}
line();

function caseFor(band: number, state: DetectorState, rate: number, t0: number): LoopCase {
  return { loopGain: t0, chain: detectorChain(band, state), sampleRateHz: rate, crestFactor: SINE_CREST_FACTOR };
}

function cell(method: LoopMethod, c: LoopCase): string {
  try {
    const b = loopResolutionBound(method, c);
    const it = b.iterations === null ? "" : ` it ${b.iterations}`;
    return (
      `total ${b.errorDb.toExponential(3)} dB @ ${g(b.worstFrequencyHz, 5)} Hz, resolution ${b.resolutionErrorDb.toExponential(3)} dB, ` +
      `rho ${b.contraction.toExponential(2)}${it}`
    );
  } catch (e) {
    return `THROWS (${e instanceof Error ? e.message : String(e)})`;
  }
}

function firstFailure(method: LoopMethod, band: number, state: DetectorState, rate: number): number {
  const fails = (t0: number): boolean => {
    try {
      loopResolutionBound(method, caseFor(band, state, rate, t0));
      return false;
    } catch {
      return true;
    }
  };
  let lo = 0;
  let hi = 1e5;
  if (!fails(hi)) throw new Error(`${method} band ${band} ${state} ${rate}: no failure up to T0 ${hi}`);
  for (let k = 0; k < 60; k++) {
    const mid = Math.sqrt(Math.max(lo, 1e-6) * hi);
    if (fails(mid)) hi = mid;
    else lo = mid;
  }
  return hi;
}

line("== Loop resolution: limits in T0 (sine crest factor pi/2) ==");
line("band state        rate   h0          inst. stops contracting at T0   delay fails at T0");
for (const band of BANDS) {
  for (const state of STATES) {
    for (const rate of RATES) {
      const h0 = bilinear(detectorChain(band, state), rate).b[0] ?? Number.NaN;
      line(
        `${band}    ${state.padEnd(12)} ${String(rate).padStart(5)}  ${h0.toExponential(3)}  ` +
          `${g(firstFailure("instantaneous", band, state, rate)).padStart(12)}                  ` +
          `${g(firstFailure("one-sample-delay", band, state, rate)).padStart(10)}`,
      );
    }
  }
}
line();

line(`== Loop resolution error bound against the continuous loop (iteration tolerance ${ITERATION_TOLERANCE}) ==`);
line("total: max over 0 < f < fs/2 of |C_d - C|/|C(0)| as -20log10(1 - e); resolution: the part due to the method alone");
for (const band of BANDS) {
  for (const state of STATES) {
    for (const rate of RATES) {
      line(`-- band ${band}, ${state}, ${rate} Hz`);
      for (const t0 of LOOP_GAINS) {
        const c = caseFor(band, state, rate, t0);
        line(`T0 ${String(t0).padStart(5)} | instantaneous: ${cell("instantaneous", c)}`);
        line(`         | one-sample-delay: ${cell("one-sample-delay", c)}`);
      }
    }
  }
}

console.log(out.join("\n"));

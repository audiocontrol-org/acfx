// Benchmark: the mean cost of one exponentialPreIntegratorStep (with the exponential
// pre-network) plus one exponentialIntegratorStep, the per-sample detector cost of the
// exponential-diode sensitivity. Per band, over a drive sweep: small-signal, 0.5 V attack from
// rest, a large attack, and a release to zero drive after a large attack.
//
// Usage: bun scripts/bench-detector-exp.ts [samplesPerScenario]
import type { Band } from "@/detector";
import { detectorCircuit, type DetectorCircuit, type DetectorState } from "@/detector-step";
import { exponentialCircuit, exponentialPreIntegratorStep, exponentialRectifier, exponentialRestState, type ExponentialRectifier } from "@/detector-exp";
import { diodePair, exponentialIntegratorStep, exponentialPreNetwork, integratorDiodes, type PreNetwork } from "@/detector-exp-network";

const FS = 48000;
const H = 1 / FS;
const arg = process.argv[2];
const SAMPLES = arg === undefined ? 4800 : Number(arg);
if (!(Number.isInteger(SAMPLES) && SAMPLES > 0)) throw new Error(`samples per scenario must be a positive integer, got ${arg}`);

interface Scenario {
  name: string;
  /** Drive amplitude (V) of a 1 kHz rectified sine, before and during the timed run. */
  primeAmplitude: number;
  amplitude: number;
}

const SCENARIOS: readonly Scenario[] = [
  { name: "small-signal 0.02 V", primeAmplitude: 0, amplitude: 0.02 },
  { name: "attack 0.5 V", primeAmplitude: 0, amplitude: 0.5 },
  { name: "attack 3 V", primeAmplitude: 0, amplitude: 3 },
  { name: "release after 3 V", primeAmplitude: 3, amplitude: 0 },
];

interface Setup {
  c: DetectorCircuit;
  r: ExponentialRectifier;
  pre: PreNetwork;
}

const diodes = integratorDiodes();

function run(setup: Setup, start: DetectorState, amplitude: number, n: number): DetectorState {
  let state = start;
  for (let j = 0; j < n; j++) {
    const s = Math.abs(amplitude * Math.sin((2 * Math.PI * 1000 * j) / FS));
    const pre = exponentialPreIntegratorStep(setup.c, setup.r, state, s, H, setup.pre);
    const out = exponentialIntegratorStep(setup.c, diodes, state, pre.tp66, H);
    state = { v10: pre.v10, i10: pre.i10, line: out.line, i06: out.i06, tp66: pre.tp66 };
  }
  return state;
}

const bands: readonly Band[] = [1, 2, 3, 4];
const setups = bands.map((band): Setup => {
  const r = exponentialRectifier(band);
  return { c: exponentialCircuit(detectorCircuit(band, band <= 2 ? 2.981 : 2.954), r), r, pre: exponentialPreNetwork(diodePair("1N914", "1N914")) };
});
// Warm-up for the JIT, not timed.
for (const setup of setups) run(setup, exponentialRestState(), 1, Math.min(SAMPLES, 960));

console.log(`samples per scenario: ${SAMPLES}; mean µs per sample (pre step + integrator step)`);
console.log(["scenario", ...bands.map((b) => `band ${b}`)].join(" | "));
let total = 0;
let count = 0;
let worst = 0;
for (const sc of SCENARIOS) {
  const cells: string[] = [];
  for (const setup of setups) {
    const primed = sc.primeAmplitude > 0 ? run(setup, exponentialRestState(), sc.primeAmplitude, SAMPLES) : exponentialRestState();
    const t0 = performance.now();
    const end = run(setup, primed, sc.amplitude, SAMPLES);
    const us = ((performance.now() - t0) * 1000) / SAMPLES;
    total += us * SAMPLES;
    count += SAMPLES;
    worst = Math.max(worst, us);
    cells.push(`${us.toFixed(2)} (line ${end.line.toFixed(4)} V)`);
  }
  console.log([sc.name, ...cells].join(" | "));
}
console.log(`overall mean: ${(total / count).toFixed(2)} µs per sample; worst scenario mean: ${worst.toFixed(2)} µs`);

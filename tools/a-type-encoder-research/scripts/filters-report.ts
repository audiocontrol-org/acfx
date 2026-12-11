// Usage: bun scripts/filters-report.ts > ../../docs/a-type-encoder/research/data/filters-report.txt
// Each block's analog transfer function and response (from card values), band 2's weights,
// and for each sample rate the chosen realisation's error, band limits and coefficients.
import {
  complex,
  div,
  evaluate,
  mul,
  response,
  secondOrderParameters,
  sub,
  toDbDeg,
  type Complex,
  type TransferFunction,
} from "@/analog";
import { rootFeatures, type RootFeature } from "@/filter-features";
import {
  band1,
  band2,
  band2CouplingResistance,
  band2Weights,
  band3,
  band4,
  inputLowPass,
  rcLadderLowPass,
  sallenKeyLowPass,
} from "@/band-filters";
import { cardValue, loadCardValuesFile } from "@/card-values";
import {
  ABOVE_BAND_LIMIT_DB,
  BLOCK_ALLOWANCE,
  checkGrid,
  denseAudioGrid,
  ERROR_BUDGET,
  filterError,
  realise,
} from "@/realisation";

const BLOCKS: readonly [string, string, TransferFunction][] = [
  ["input low-pass", "tp35 to tp34", inputLowPass()],
  ["band 1", "tp33 to tp78", band1()],
  ["band 2", "tp33 to pin J / tp51", band2()],
  ["band 3", "tp33 to tp32", band3()],
  ["band 4", "tp33 to tp14", band4()],
];
const RATES = [44100, 48000, 88200, 96000] as const;
const FREQS = [20, 50, 100, 200, 500, 1000, 2000, 3000, 5000, 7000, 10000, 15000, 20000] as const;

const fmt = (x: number): string => x.toPrecision(10);
const khz = (f: number): string => (f >= 20000 ? "20 kHz (whole band)" : f === 0 ? "none (fails at 20 Hz)" : `${(f / 1000).toFixed(2)} kHz`);

console.log("CAT22 band filters: analog transfer functions and zero-latency realisation");
console.log("Script: tools/a-type-encoder-research/scripts/filters-report.ts");
console.log(`Card values: docs/a-type-encoder/research/data/card-values.json, audio-circuits ${loadCardValuesFile().auditCommit}`);
console.log("Coefficients in ascending powers (s for analog, z^-1 for digital). Buffers ideal; see filters.md.");

console.log("\nANALOG TRANSFER FUNCTIONS");
for (const [name, path, tf] of BLOCKS) {
  console.log(`\n${name} (${path})`);
  console.log(`  num: ${tf.num.map(fmt).join(", ")}`);
  console.log(`  den: ${tf.den.map(fmt).join(", ")}`);
  if (tf.den.length === 3) {
    const p = secondOrderParameters(tf.den);
    console.log(`  f0 ${p.f0Hz.toFixed(3)} Hz, Q ${p.q.toFixed(4)}`);
  }
  for (const f of FREQS) {
    const e = evaluate(tf, f);
    console.log(`  ${String(f).padStart(6)} Hz  ${e.magnitudeDb.toFixed(4).padStart(10)} dB  ${e.phaseDeg.toFixed(3).padStart(9)} deg`);
  }
}
const skParams = secondOrderParameters(
  sallenKeyLowPass(cardValue("R510"), cardValue("R511"), cardValue("C505"), cardValue("C506")).den,
);
console.log(`\ninput low-pass Sallen-Key stage alone: f0 ${skParams.f0Hz.toFixed(1)} Hz, Q ${skParams.q.toFixed(4)}`);
const ladderDen = rcLadderLowPass(cardValue("R506"), cardValue("C503"), cardValue("R507"), cardValue("C504")).den;
const ladderParams = secondOrderParameters(ladderDen);
console.log(`input low-pass ladder alone: f0 ${ladderParams.f0Hz.toFixed(1)} Hz, Q ${ladderParams.q.toFixed(4)} (two real poles)`);
const w = band2Weights();
console.log(`band 2 weights: w1 (band 1) ${w.band1.toFixed(6)}, w3 (band 3) ${w.band3.toFixed(6)}`);
console.log(`band 2 floor below band 1: 1 - w1 = ${(1 - w.band1).toFixed(6)} (${(20 * Math.log10(Math.abs(1 - w.band1))).toFixed(2)} dB, inverted)`);
const rc = band2CouplingResistance();
console.log(
  `band 2 C281 coupling: R284 || R285 = ${rc.toFixed(0)} ohm, corner ${(1 / (2 * Math.PI * cardValue("C281") * rc)).toFixed(4)} Hz`,
);
console.log("band 2 against the model (C281 into R284 || R285), at 20 / 30 / 50 / 100 Hz:");
const ideal = (f: number): Complex =>
  sub(sub(complex(1), mul(complex(w.band1), response(band1(), f))), mul(complex(w.band3), response(band3(), f)));
const deltaLine = (label: string, other: (f: number) => Complex): string =>
  `  ${label}: ` +
  [20, 30, 50, 100]
    .map((f) => {
      const e = toDbDeg(div(other(f), response(band2(), f)));
      return `${f} Hz ${e.magnitudeDb.toFixed(3)} dB ${e.phaseDeg.toFixed(2)} deg`;
    })
    .join("; ");
console.log(deltaLine("C281 as a short (ideal coupling)", ideal));
for (const beta of [100, 400]) {
  const zb = beta * cardValue("R282");
  console.log(deltaLine(`Q281 base impedance beta·R282, beta ${beta} (${(zb / 1000).toFixed(0)}K, Estimated)`, (f) => response(band2(zb), f)));
}

console.log("\nREALISATION");
console.log(`Filter share: ${ERROR_BUDGET.maxMagDb} dB / ${ERROR_BUDGET.maxPhaseDeg} deg. Block allowance (conservative): ${BLOCK_ALLOWANCE.maxMagDb} dB / ${BLOCK_ALLOWANCE.maxPhaseDeg} deg.`);
console.log(`Above-band limit on the chosen design: |H|/|T| <= +${ABOVE_BAND_LIMIT_DB} dB from 20 kHz to Nyquist.`);
console.log("Band limit: highest f with the error inside the allowance everywhere from 20 Hz to f; 'worst above' is the worst error from f to 20 kHz.");
for (const fs of RATES) {
  console.log(`\n${fs} Hz`);
  for (const [name, , tf] of BLOCKS) {
    const r = realise(tf, fs);
    const c = filterError(tf, r.filter, fs, checkGrid());
    const d = filterError(tf, r.filter, fs, denseAudioGrid());
    console.log(
      `  ${name}: fit top ${(r.fitTopHz / 1000).toFixed(1)} kHz, above-band weight ${r.looseMagnitudeDb} dB, ` +
        `${r.extraSections} extra sections, order ${r.filter.a.length - 1} (numerator ${r.filter.b.length - 1})`,
    );
    const feats = rootFeatures(r.filter, fs);
    const inBand = feats.filter((x) => x.frequencyHz >= 20 && x.frequencyHz <= 20000);
    const sharpest = inBand.reduce<RootFeature | undefined>((m, x) => (m === undefined || x.q > m.q ? x : m), undefined);
    const above = feats.filter((x) => x.kind === "pole" && x.frequencyHz > 20000);
    const narrowest = above.reduce<RootFeature | undefined>((m, x) => (m === undefined || x.widthHz < m.widthHz ? x : m), undefined);
    console.log(
      `    sharpest in-band root: ${sharpest === undefined ? "none" : `${sharpest.kind} ${sharpest.frequencyHz.toFixed(0)} Hz, r ${sharpest.radius.toFixed(5)}, Q ${sharpest.q.toFixed(2)}`}; ` +
        `narrowest above-band pole: ${narrowest === undefined ? "none" : `${narrowest.frequencyHz.toFixed(0)} Hz, width ${narrowest.widthHz.toFixed(0)} Hz`}`,
    );
    console.log(`    check grid (200)  ${c.maxMagDb.toFixed(4)} dB  ${c.maxPhaseDeg.toFixed(3)} deg`);
    console.log(`    dense grid (800)  ${d.maxMagDb.toFixed(4)} dB  ${d.maxPhaseDeg.toFixed(3)} deg`);
    console.log(`    peak |H|/|T| above 20 kHz  ${r.aboveBandExcessDb.toFixed(2)} dB`);
    const fsh = r.filterShare;
    const al = r.allowance;
    console.log(
      `    band limit, filter share: ${khz(fsh.limitHz)}; worst above ${fsh.worstAbove.magDb.toFixed(3)} dB ${fsh.worstAbove.phaseDeg.toFixed(2)} deg`,
    );
    console.log(
      `    band limit, allowance:    ${khz(al.limitHz)}; worst above ${al.worstAbove.magDb.toFixed(3)} dB ${al.worstAbove.phaseDeg.toFixed(2)} deg`,
    );
  }
}

console.log("\nCOEFFICIENTS (b then a, ascending z^-1)");
for (const fs of RATES) {
  for (const [name, , tf] of BLOCKS) {
    const r = realise(tf, fs);
    console.log(`${name} at ${fs} Hz`);
    console.log(`  b: ${r.filter.b.map((x) => x.toPrecision(17)).join(", ")}`);
    console.log(`  a: ${r.filter.a.map((x) => x.toPrecision(17)).join(", ")}`);
  }
}

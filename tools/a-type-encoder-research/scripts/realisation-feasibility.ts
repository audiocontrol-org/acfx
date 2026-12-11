// Usage: bun scripts/realisation-feasibility.ts > ../../docs/a-type-encoder/research/data/realisation-feasibility.txt
// For each block and sample rate: the convex lower bound on in-band error against gain above
// 20 kHz (src/feasibility.ts), the bilinear transform's error, and the optimised
// second-order-section design's error (src/realisation.ts), on the 200-point check grid and
// on the dense 800-point grid.
import { abs, response, type TransferFunction } from "@/analog";
import { band1, band2, band3, band4, inputLowPass } from "@/band-filters";
import { bilinear } from "@/bilinear";
import { digitalResponse, type DigitalFilter } from "@/digital";
import { BUDGET_RELATIVE, denseAudioGrid, feasibilityCurve } from "@/feasibility";
import { checkGrid, designRealisation, ERROR_BUDGET, filterError } from "@/realisation";

const BLOCKS: readonly [string, TransferFunction][] = [
  ["input low-pass", inputLowPass()],
  ["band 1", band1()],
  ["band 2", band2()],
  ["band 3", band3()],
  ["band 4", band4()],
];
const RATES = [44100, 48000, 88200, 96000] as const;
const MUS = [1e-8, 1e-6, 1e-4, 1e-2, 1] as const;
const TAPS = [64, 128] as const;

function peakAboveDb(tf: TransferFunction, filter: DigitalFilter, fs: number): number {
  const ref = abs(response(tf, 20000));
  let peak = 0;
  for (let i = 0; i <= 400; i++) {
    const f = 20000 + ((fs / 2 - 20000) * i) / 400;
    peak = Math.max(peak, abs(digitalResponse(filter, Math.min(f, fs / 2 - 1e-6), fs)));
  }
  return 20 * Math.log10(peak / ref);
}

function errLine(label: string, tf: TransferFunction, filter: DigitalFilter, fs: number): string {
  const c = filterError(tf, filter, fs, checkGrid());
  const d = filterError(tf, filter, fs, denseAudioGrid());
  return (
    `  ${label.padEnd(10)} check grid ${c.maxMagDb.toFixed(4)} dB ${c.maxPhaseDeg.toFixed(3)} deg; ` +
    `dense grid ${d.maxMagDb.toFixed(4)} dB ${d.maxPhaseDeg.toFixed(3)} deg; ` +
    `peak above 20 kHz ${peakAboveDb(tf, filter, fs).toFixed(1)} dB re |T(20 kHz)|`
  );
}

console.log("Realisation feasibility: CAT22 input low-pass and band filters, no oversampling");
console.log("Script: tools/a-type-encoder-research/scripts/realisation-feasibility.ts");
console.log(`Budget: ${ERROR_BUDGET.maxMagDb} dB and ${ERROR_BUDGET.maxPhaseDeg} deg, 20 Hz-20 kHz.`);
console.log(`Necessary condition: in-band RMS of |H/T - 1| <= ${BUDGET_RELATIVE.toFixed(4)}.`);
console.log("Bound columns: mu, taps, in-band RMS |H/T - 1| (dense grid), above-band RMS gain dB re |T(20 kHz)|.");
for (const fs of RATES) {
  for (const [name, tf] of BLOCKS) {
    console.log(`\n${name} at ${fs} Hz`);
    for (const taps of TAPS) {
      const curve = feasibilityCurve(tf, fs, { taps, inBandFrequenciesHz: denseAudioGrid(), abovePoints: 100, mus: MUS });
      for (const p of curve) {
        console.log(
          `  bound mu ${p.mu.toExponential(0)} taps ${taps}: rms ${p.inBandRms.toFixed(4)}, above ${p.aboveBandRmsDb.toFixed(1)} dB`,
        );
      }
    }
    console.log(errLine("bilinear", tf, bilinear(tf, fs), fs));
    console.log(errLine("optimised", tf, designRealisation(tf, fs), fs));
  }
}

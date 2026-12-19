// The line network's frequency response for every band combination, a small check fixture beside the
// adopted-model reference (core effect plan docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md,
// Task 2; review, 2026-12-17: the nine new line configurations checked at frequency against the
// TypeScript block model, not only at DC in C++).
//
// Models: for each generated line configuration (LINE_CONFIGURATIONS, all 16, in table order), at 48
//   and 176.4 kHz, at each of LINE_RESPONSE_FREQUENCIES_HZ, and for each band input y_n: the line
//   node's phasor for a unit phasor on y_n and 0 on the others, from the block model's own netlist
//   (summing-network.ts lineNetlist, the band-off rule) through mna.ts acSolve, the continuous AC
//   solve. It is evaluated at the bilinear-warped frequency f' = (fs/π)·tan(π·f/fs), where the
//   trapezoidal stepper's steady-state response at f equals the continuous response exactly, so
//   the C++ check compares the generated tables' time stepping with a solve that never discretises.
// Omits: the addition network (unchanged by the band set); the transient stepper (the tables' own
//   path, which this is checked against).
import { complex } from "@/analog";
import { acSolve } from "@/mna";
import { lineNetlist } from "@/summing-network";
import { LINE_CONFIGURATIONS } from "./cpp-reference-summing";
import { type FixtureStamps, jsonText } from "./cpp-reference-fixture";

export const LINE_RESPONSE_FORMAT = "acfx a-type-encoder line-network response";
export const LINE_RESPONSE_RATES_HZ: readonly number[] = [48000, 176400];
export const LINE_RESPONSE_FREQUENCIES_HZ: readonly number[] = [20, 200, 1000, 5000, 15000];

/** The bilinear transform's warped frequency for f at fs. */
export const warpedHz = (f: number, fs: number): number => (fs / Math.PI) * Math.tan((Math.PI * f) / fs);

/** The line phasor (re, im) for a unit phasor on band input `band` (0-3), the others 0. */
function lineResponse(bandsOn: readonly boolean[], fs: number, f: number, band: number): [number, number] {
  const inputs = [0, 1, 2, 3].map((i) => complex(i === band ? 1 : 0));
  const line = acSolve(lineNetlist(bandsOn), warpedHz(f, fs), inputs).get("line");
  if (line === undefined) throw new Error("line response: the line netlist has no node named line");
  return [line.re, line.im];
}

/** The fixture's JSON text. */
export function lineResponseJson(stamps: FixtureStamps): string {
  const rates = LINE_RESPONSE_RATES_HZ.map((fs) => ({
    sampleRateHz: fs,
    configurations: LINE_CONFIGURATIONS.map((c) => ({
      id: c.id,
      bandsOn: [...c.bandsOn],
      // responses[k][n]: [re, im] at frequenciesHz[k] for a unit input on band n + 1.
      responses: LINE_RESPONSE_FREQUENCIES_HZ.map((f) => [0, 1, 2, 3].map((n) => lineResponse(c.bandsOn, fs, f, n))),
    })),
  }));
  return `${jsonText({ format: LINE_RESPONSE_FORMAT, stamps: { ...stamps }, frequenciesHz: [...LINE_RESPONSE_FREQUENCIES_HZ], rates })}\n`;
}

// The elements detector against its frozen copy at b99b7f8, taken before the speed-up the
// operator chose at the Task 7 run-time gate (the elements plan, decision 13): side by side on the
// running machine, an implementation-only change keeps every value bit-identical.
//   - The compressor's trial loop: each of the six "-with-elements" variants is run through
//     createCompressor, its trial and accept sequence recorded through the test-only observer, and
//     the sequence replayed into the current and the frozen elementsDetector: every trial's line,
//     every committed line and every accepted sample, toBe.
//   - The elements step: every field of every result (the state to commit included), toEqual.
//   - The rest solve and the rest-only control's eb (decision 4(b)), per band and law, toBe.
import { describe, expect, test } from "bun:test";
import { spawnSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { createCompressor, detectorElementsOf, type CompressorOptions, type DiodeLaw } from "@/compressor-sim";
import type { Band } from "@/detector";
import { CARD_ELEMENTS } from "@/detector-elements-circuit";
import { checkElementsTrial, elementsRestState, elementsStep, elementsTrial, elementsTrialNext, elementsTrialResult } from "@/detector-elements-step";
import { elementsDetector, solvedRestEb, type DetectorModel } from "@/detector-model";
import { detectorRestFor } from "@/detector-rest";
import { DETECTOR_VARIANTS } from "@/detector-variants";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { testSineVolts } from "@/settled-run";
import { BANDS } from "@/summation";
import { elementsRestState as frozenRestState, elementsStep as frozenStep } from "./frozen/detector-elements-step-b99b7f8";
import { elementsDetector as frozenDetector, solvedRestEb as frozenSolvedRestEb } from "./frozen/detector-model-b99b7f8";
import { detectorRestFor as frozenRestFor } from "./frozen/detector-rest-b99b7f8";
import { LAWS, baseline } from "./detector-elements-helpers";
import { bench } from "./detector-elements-step-helpers";

const FS = 48000;
const FREEZE = "b99b7f8";
const FROZEN = ["detector-model", "detector-elements-step", "detector-elements-solve", "detector-rest"];

function bodyAfterImports(text: string): string {
  const lines = text.split("\n");
  let last = -1;
  lines.forEach((l, i) => {
    if (l.startsWith("import ") || l.startsWith("} from ")) last = i;
  });
  return lines.slice(last + 1).join("\n");
}

/** The compressor's events: a trial's signed drive, or NaN for an accept. */
function recordedEvents(options: Parameters<typeof createCompressor>[2], band: Band, levelDbv: number, hz: number, samples: number): number[] {
  const events: number[] = [];
  const comp = createCompressor(lawFor(loadGainLaws(), band), FS, options, { trial: (d) => events.push(d), elements: () => events.push(NaN) });
  const x = testSineVolts(levelDbv, hz, FS, 0, samples);
  for (let i = 0; i < samples; i++) comp.step(x[i] ?? NaN);
  return events;
}

function replaySideBySide(events: readonly number[], now: DetectorModel, before: DetectorModel, observed: { now: unknown[]; before: unknown[] }): number {
  let accepts = 0;
  for (const e of events) {
    if (Number.isNaN(e)) {
      now.accept();
      before.accept();
      accepts++;
      expect(now.line()).toBe(before.line());
      const a = now.sample();
      const b = before.sample();
      expect([a.tp67, a.tp66, a.tp65, a.line]).toEqual([b.tp67, b.tp66, b.tp65, b.line]);
      // Each detector's observer saw this accept's full result; they are equal, field by field.
      expect(observed.now.length).toBe(accepts);
      expect(observed.before.length).toBe(accepts);
      expect(observed.now[accepts - 1]).toEqual(observed.before[accepts - 1]);
      continue;
    }
    expect(now.trial(e)).toBe(before.trial(e));
  }
  return accepts;
}

describe("the elements detector against its frozen copy (b99b7f8)", () => {
  test(`the frozen copies are verbatim below their imports (git show ${FREEZE})`, () => {
    for (const name of FROZEN) {
      const shown = spawnSync("git", ["show", `${FREEZE}:tools/a-type-encoder-research/src/${name}.ts`], { encoding: "utf8" });
      expect(shown.status).toBe(0);
      const frozen = readFileSync(join(import.meta.dir, "frozen", `${name}-${FREEZE}.ts`), "utf8");
      expect(bodyAfterImports(frozen)).toBe(bodyAfterImports(shown.stdout));
    }
  });

  test("the compressor's trial loop: the six new variants, every band, 1 and 5 kHz at -40, -20 and 0 dBV, 0.05 s; and +10 dBV, band 2, exponential-all", () => {
    const laws = loadGainLaws();
    const variants = DETECTOR_VARIANTS.filter((v) => detectorElementsOf(v.options) === "card");
    expect(variants.length).toBe(6);
    const n = Math.round(0.05 * FS);
    const cell = (options: CompressorOptions, band: Band, hz: number, level: number): void => {
      const diodeLaw: DiodeLaw = options.diodeLaw ?? "pwl";
      const baselineControlV = lawFor(laws, band).context.baselineControlV;
      const events = recordedEvents(options, band, level, hz, n);
      const observed: { now: unknown[]; before: unknown[] } = { now: [], before: [] };
      const accepts = replaySideBySide(
        events,
        elementsDetector(band, baselineControlV, 1 / FS, diodeLaw, (r) => observed.now.push(r)),
        frozenDetector(band, baselineControlV, 1 / FS, diodeLaw, (r) => observed.before.push(r)),
        observed,
      );
      expect(accepts).toBe(n);
    };
    for (const v of variants) {
      for (const band of BANDS) {
        for (const hz of [1000, 5000]) {
          for (const level of [-40, -20, 0]) cell(v.options, band, hz, level);
        }
      }
    }
    // The +10 dBV direct drive that needed the residual limits' rounding floor (b99b7f8).
    const expAll = variants.find((v) => v.id === "exponential-all-with-elements");
    if (expAll === undefined) throw new Error("no exponential-all-with-elements variant");
    cell(expAll.options, 2, 1000, 10);
  }, 1_200_000);

  test("the elements step: every field of every result, per law, bands 2 and 3, a 1 V and a 5 V 1 kHz sine, 0.05 s", () => {
    for (const law of LAWS) {
      for (const band of [2, 3]) {
        for (const peak of [1, 5]) {
          const b = bench(law, CARD_ELEMENTS, band);
          const fb = frozenRestFor(band, law, CARD_ELEMENTS, baseline(band));
          let state = elementsRestState(b.rest);
          let fstate = frozenRestState(fb);
          for (let k = 1; k <= 2400; k++) {
            const a = peak * Math.sin((2 * Math.PI * 1000 * k) / FS);
            const r = elementsStep(b.c, b.rest, state, { node: "splitter", a }, 1 / FS);
            const f = frozenStep(b.c, fb, fstate, { node: "splitter", a }, 1 / FS);
            expect(r).toEqual(f);
            state = r.next;
            fstate = f.next;
          }
        }
      }
    }
  }, 600_000);

  test("the rest solve and the rest-only control's eb, per band and law", () => {
    for (const band of BANDS) {
      for (const law of LAWS) {
        expect(detectorRestFor(band, law, CARD_ELEMENTS, baseline(band))).toEqual(frozenRestFor(band, law, CARD_ELEMENTS, baseline(band)));
        expect(solvedRestEb(band, baseline(band), law)).toBe(frozenSolvedRestEb(band, baseline(band), law));
      }
    }
  });

  test("an unchecked trial is the step's own, and its deferred check still throws on a wrong solution, naming the committed state", () => {
    for (const law of LAWS) {
      const b = bench(law, CARD_ELEMENTS, 2);
      const state = elementsRestState(b.rest);
      const drive = { node: "splitter" as const, a: 0.7 };
      const t = elementsTrial(b.c, b.rest, state, drive, 1 / FS);
      checkElementsTrial(t);
      expect(elementsTrialResult(t)).toEqual(elementsStep(b.c, b.rest, state, drive, 1 / FS));
      expect(elementsTrialNext(t)).toEqual(elementsStep(b.c, b.rest, state, drive, 1 / FS).next);
      const wrong = { ...t, solved: { ...t.solved, x: Float64Array.from(t.solved.x, (v, i) => (i === 0 ? v + 1e-6 : v)) } };
      expect(() => checkElementsTrial(wrong)).toThrow(/residuals exceed their limits[\s\S]*committed state/);
    }
  });
});

import { describe, expect, test } from "bun:test";
import type { TransferFunction } from "@/analog";
import { band1, band2, band3, band4, inputLowPass } from "@/band-filters";
import { bilinear } from "@/bilinear";
import { isStable } from "@/digital";
import { BUDGET_RELATIVE, denseAudioGrid, feasibilityCurve } from "@/feasibility";
import { checkGrid, discretise, ERROR_BUDGET, filterError, realisationError } from "@/realisation";

const SLOW = 60_000;

function expectWithinBudget(e: { maxMagDb: number; maxPhaseDeg: number }): void {
  expect(e.maxMagDb).toBeLessThan(ERROR_BUDGET.maxMagDb);
  expect(e.maxPhaseDeg).toBeLessThan(ERROR_BUDGET.maxPhaseDeg);
}

describe("realisation error, band 4 (Review Focus 5)", () => {
  // The brief's requirement at 44.1 and 48 kHz cannot be met without oversampling: see the
  // feasibility tests below and docs/a-type-encoder/research/data/realisation-feasibility.txt.
  // These stay as test.failing so the suite records the unmet requirement; if either ever
  // passes, bun reports it and the BLOCKED finding must be revisited.
  test.failing(
    "realisation error for band4 at 44.1 kHz stays under 1 deg and 0.1 dB from 20 Hz to 20 kHz",
    () => expectWithinBudget(realisationError(band4(), 44100, checkGrid())),
    SLOW,
  );

  test.failing(
    "realisation error for band4 at 48 kHz stays under 1 deg and 0.1 dB from 20 Hz to 20 kHz",
    () => expectWithinBudget(realisationError(band4(), 48000, checkGrid())),
    SLOW,
  );

  test(
    "realisation error for band4 at 96 kHz stays under 1 deg and 0.1 dB from 20 Hz to 20 kHz",
    () => expectWithinBudget(realisationError(band4(), 96000, checkGrid())),
    SLOW,
  );
});

describe("realisation at 96 kHz, every block", () => {
  const blocks: [string, TransferFunction][] = [
    ["input low-pass", inputLowPass()],
    ["band 1", band1()],
    ["band 2", band2()],
    ["band 3", band3()],
  ];
  for (const [name, tf] of blocks) {
    test(
      `${name}: stable, and within budget on the check grid and the dense grid`,
      () => {
        const filter = discretise(tf, 96000);
        expect(isStable(filter.a)).toBe(true);
        expectWithinBudget(filterError(tf, filter, 96000, checkGrid()));
        expectWithinBudget(filterError(tf, filter, 96000, denseAudioGrid()));
      },
      SLOW,
    );
  }
});

describe("feasibility bound", () => {
  test("band4 at 44.1 kHz: no realisation reaches the necessary in-band RMS, even with +40 dB above 20 kHz", () => {
    for (const taps of [64, 128]) {
      const [p] = feasibilityCurve(band4(), 44100, {
        taps,
        inBandFrequenciesHz: denseAudioGrid(),
        abovePoints: 100,
        mus: [1e-8],
      });
      if (p === undefined) throw new Error("no feasibility point");
      expect(p.aboveBandRmsDb).toBeGreaterThan(40);
      expect(p.inBandRms).toBeGreaterThan(BUDGET_RELATIVE);
    }
  });

  test("band4 at 96 kHz: the bound is far inside the budget with no gain above 20 kHz", () => {
    const [p] = feasibilityCurve(band4(), 96000, {
      taps: 64,
      inBandFrequenciesHz: denseAudioGrid(),
      abovePoints: 100,
      mus: [1e-4],
    });
    if (p === undefined) throw new Error("no feasibility point");
    expect(p.inBandRms).toBeLessThan(BUDGET_RELATIVE / 5);
  });

  test("the bilinear transform alone misses the budget for band4 even at 96 kHz", () => {
    const e = filterError(band4(), bilinear(band4(), 96000), 96000, checkGrid());
    expect(e.maxPhaseDeg).toBeGreaterThan(ERROR_BUDGET.maxPhaseDeg);
  });
});

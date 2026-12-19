import { describe, expect, test } from "bun:test";
import type { TransferFunction } from "@/analog";
import { band1, band2, band3, band4, inputLowPass } from "@/band-filters";
import { pointError } from "@/band-limit";
import { bilinear } from "@/bilinear";
import { isStable } from "@/digital";
import { BUDGET_RELATIVE, feasibilityCurve } from "@/feasibility";
import {
  ABOVE_BAND_LIMIT_DB,
  bandLimitHz,
  BLOCK_ALLOWANCE,
  checkGrid,
  denseAudioGrid,
  discretise,
  ERROR_BUDGET,
  filterError,
  realisationError,
  realise,
} from "@/realisation";

const SLOW = 300_000;

const BLOCKS: readonly [string, TransferFunction][] = [
  ["input low-pass", inputLowPass()],
  ["band 1", band1()],
  ["band 2", band2()],
  ["band 3", band3()],
  ["band 4", band4()],
];

function expectWithinBudget(e: { maxMagDb: number; maxPhaseDeg: number }): void {
  expect(e.maxMagDb).toBeLessThan(ERROR_BUDGET.maxMagDb);
  expect(e.maxPhaseDeg).toBeLessThan(ERROR_BUDGET.maxPhaseDeg);
}

describe("realisation at 88.2 and 96 kHz meets the filter budget (Review Focus 5)", () => {
  for (const fs of [88200, 96000]) {
    for (const [name, tf] of BLOCKS) {
      test(
        `${name} at ${fs} Hz: stable, under 1 deg and 0.1 dB from 20 Hz to 20 kHz on the 200- and 800-point grids`,
        () => {
          const filter = discretise(tf, fs);
          expect(isStable(filter.a)).toBe(true);
          expectWithinBudget(realisationError(tf, fs, checkGrid()));
          expectWithinBudget(filterError(tf, filter, fs, denseAudioGrid()));
          const chosen = realise(tf, fs);
          expect(chosen.aboveBandExcessDb).toBeLessThanOrEqual(ABOVE_BAND_LIMIT_DB);
          expect(chosen.sharpFeatures).toEqual([]);
        },
        SLOW,
      );
    }
  }
});

describe("band limits at 44.1 and 48 kHz (zero latency, no oversampling)", () => {
  for (const fs of [44100, 48000]) {
    for (const [name, tf] of BLOCKS) {
      test(
        `${name} at ${fs} Hz: band limits are consistent, and the error is inside each allowance up to its limit`,
        () => {
          const r = realise(tf, fs);
          expect(isStable(r.filter.a)).toBe(true);
          expect(r.aboveBandExcessDb).toBeLessThanOrEqual(ABOVE_BAND_LIMIT_DB);
          expect(r.sharpFeatures).toEqual([]);
          // The filter share cannot be met over the whole band at these rates.
          expect(r.filterShare.limitHz).toBeLessThan(20000);
          expect(r.filterShare.limitHz).toBeGreaterThan(10000);
          expect(r.allowance.limitHz).toBeGreaterThanOrEqual(r.filterShare.limitHz);
          expect(bandLimitHz(tf, fs, ERROR_BUDGET.maxMagDb, ERROR_BUDGET.maxPhaseDeg)).toBe(r.filterShare.limitHz);
          const upTo = denseAudioGrid().filter((f) => f <= r.filterShare.limitHz);
          expectWithinBudget(filterError(tf, r.filter, fs, upTo));
          const past = pointError(tf, r.filter, fs, r.filterShare.limitHz + 0.05);
          expect(past.magDb > ERROR_BUDGET.maxMagDb || past.phaseDeg > ERROR_BUDGET.maxPhaseDeg).toBe(true);
          const worst = r.filterShare.worstAbove;
          expect(worst.magDb > ERROR_BUDGET.maxMagDb || worst.phaseDeg > ERROR_BUDGET.maxPhaseDeg).toBe(true);
          if (r.allowance.limitHz < 20000) {
            const pastA = pointError(tf, r.filter, fs, r.allowance.limitHz + 0.05);
            expect(pastA.magDb > BLOCK_ALLOWANCE.maxMagDb || pastA.phaseDeg > BLOCK_ALLOWANCE.maxPhaseDeg).toBe(true);
          }
        },
        SLOW,
      );
    }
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

  test("band4 at 96 kHz: the bound is far inside the budget", () => {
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

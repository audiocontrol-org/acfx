// The detector elements' residuals: KCL from the node voltages alone, against KCL written out in
// the test (detector-elements-helpers.ts: PWL written out, junction strings through the base
// model's DiodePair.current, Qn09's law written out), at random points and at every accepted step.
// Never against the card.
import { describe, expect, test } from "bun:test";
import { CARD_ELEMENTS } from "@/detector-elements-circuit";
import { ELEMENTS_MAX_ITERATIONS, solveElements } from "@/detector-elements-solve";
import { ELEMENTS_NODES, capacitorResidualsV, kclResidualsA, layoutFor, type Drive, type ElementsNode } from "@/detector-elements-system";
import {
  H, LAWS, TOPOLOGIES, branchCurrent, circuitFor, get, independentKcl, independentTrapezoid, stepMode, maxAbs, randomCase, rng, runDrive, sineDrive,
} from "./detector-elements-helpers";

/** A 1 kHz splitter drive of 5 V peak for 10 ms (480 samples), then silence. */
const burst = (n: number): Drive => ({ node: "splitter", a: n <= 480 ? 5 * Math.sin(2 * Math.PI * 1000 * n * H) : 0 });

describe("the detector elements' KCL residuals", () => {
  test("kclResidualsA is KCL from the node voltages alone: it equals KCL written out in the test at random points", () => {
    const rand = rng(1214);
    const u = (lo: number, hi: number): number => lo + (hi - lo) * rand();
    let checked = 0;
    for (const law of LAWS) {
      for (const topology of TOPOLOGIES) {
        const c = circuitFor(law, topology);
        const layout = layoutFor(c);
        for (const modeKind of ["rest", "step"] as const) {
          for (let n = 0; n < 20; n++) {
            // Junction unknowns are random too, independent of the node voltages: the residuals
            // must not read them.
            const { x, drive, mode } = randomCase(c, layout, u, modeKind);
            const want = independentKcl(c, layout, mode, drive, x);
            const got = kclResidualsA(c, layout, mode, drive, x);
            expect(Object.keys(got).sort()).toEqual(Object.keys(want).sort());
            for (const name of ELEMENTS_NODES) {
              const w = want[name];
              const g = got[name];
              if (w === undefined) continue;
              if (g === undefined) throw new Error(`no KCL at ${name}`);
              expect(Math.abs(g - w)).toBeLessThanOrEqual(1e-12 + 1e-9 * Math.abs(w));
              checked++;
            }
          }
        }
      }
    }
    expect(checked).toBeGreaterThan(1000);
  });

  test("a converged step's KCL residuals are under 1e-12 A at every node and each capacitor's trapezoidal residual is under 1e-12 V (1 V sine; 5 V burst then silence)", () => {
    for (const law of LAWS) {
      const c = circuitFor(law, CARD_ELEMENTS);
      const layout = layoutFor(c);
      const peak = { pre: 0, attack: 0, release: 0 };
      for (const [driveAt, samples] of [[sineDrive(c, 1), 2000], [burst, 2000]] as const) {
        let steps = 0;
        runDrive(c, layout, samples, driveAt, samples, (mode, drive, s, committed) => {
          const ind = independentKcl(c, layout, mode, drive, s.x);
          expect(Object.keys(ind).sort()).toEqual(["anode1", "anode2", "line", "tp65", "tp66", "tp67"]);
          expect(maxAbs(ind)).toBeLessThan(1e-12);
          expect(maxAbs(kclResidualsA(c, layout, mode, drive, s.x))).toBeLessThan(1e-12);
          const cap = capacitorResidualsV(c, layout, mode, drive, s.x);
          expect(Object.keys(cap).sort()).toEqual(["c06", "c08", "c09", "c10"]);
          expect(maxAbs(cap)).toBeLessThan(1e-12);
          const trap = independentTrapezoid(c, layout, committed, drive, s.x, H);
          expect(Object.keys(trap).sort()).toEqual(["c06", "c08", "c09", "c10"]);
          // The test's reference current for a junction string (DiodePair.current, solved to
          // 1e-13 V in the string voltage) resolves the current to 1e-13·g A, at most 1e-13 A
          // (g <= 1/RS); the identity carries that times k (104 ohm for Cn10).
          for (const [name, cap] of [["c09", c.c09], ["c08", c.c08], ["c10", c.c10], ["c06", c.c06]] as const) {
            expect(Math.abs(trap[name] ?? NaN)).toBeLessThan(1e-12 + (H / (2 * cap)) * 1e-13);
          }
          const v = (n: ElementsNode): number => get(s.x, layout.node[n], n);
          peak.pre = Math.max(peak.pre, branchCurrent(c.pre, "pre", v("tp67") - v("tp66")));
          peak.attack = Math.max(peak.attack, branchCurrent(c.attack, "attack", v("tp65") - v("line")));
          peak.release = Math.max(peak.release, branchCurrent(c.release, "release", v("line") - v("tp65")));
          steps++;
        });
        expect(steps).toBe(samples);
      }
      // Premise under exponential-all: each junction string carries enough current for its RS
      // to move KCL far above 1e-12 A somewhere in the runs.
      if (law === "exponential-all") {
        expect(peak.pre).toBeGreaterThan(1e-6);
        expect(peak.attack).toBeGreaterThan(1e-6);
        expect(peak.release).toBeGreaterThan(1e-6);
      }
    }
  });

  test("capacitorResidualsV is each capacitor's trapezoidal identity against its committed state: a step solved with base v − k·i gives −2k·i", () => {
    for (const law of LAWS) {
      const c = circuitFor(law, CARD_ELEMENTS);
      const layout = layoutFor(c);
      // A committed state with every capacitor carrying current, from a 1 V sine.
      const snaps = runDrive(c, layout, 30, sineDrive(c, 1), 30);
      const snap = snaps[snaps.length - 1];
      if (snap === undefined) throw new Error("no committed state");
      const drive = sineDrive(c, 1)(31);
      const mode = stepMode(c, snap.caps, H);
      if (mode.kind !== "step" || mode.c09 === null || mode.c08 === null || mode.c06 === null) throw new Error("step mode with every capacitor");
      // The wrong base v − k·i, as committed current −i.
      const wrong = {
        ...mode,
        c09: { ...mode.c09, i: -mode.c09.i }, c08: { ...mode.c08, i: -mode.c08.i }, c10: { ...mode.c10, i: -mode.c10.i }, c06: { ...mode.c06, i: -mode.c06.i },
      };
      const s = solveElements(c, wrong, drive, snap.start, "test wrong base", ELEMENTS_MAX_ITERATIONS);
      const got = capacitorResidualsV(c, layout, mode, drive, s.x);
      for (const [name, comp] of [["c09", mode.c09], ["c08", mode.c08], ["c10", mode.c10], ["c06", mode.c06]] as const) {
        expect(Math.abs(comp.i)).toBeGreaterThan(1e-9);
        const r = got[name];
        if (r === undefined) throw new Error(`no residual for ${name}`);
        expect(Math.abs(r - -2 * comp.k * comp.i)).toBeLessThan(1e-12);
        expect(Math.abs(r)).toBeGreaterThan(1e-10);
      }
      const right = solveElements(c, mode, drive, snap.start, "test right base", ELEMENTS_MAX_ITERATIONS);
      expect(maxAbs(capacitorResidualsV(c, layout, mode, drive, right.x))).toBeLessThan(1e-12);
    }
  });

  test("every law and topology: each accepted step's KCL, from node voltages alone, is under 1e-12 A", () => {
    for (const law of LAWS) {
      for (const topology of TOPOLOGIES) {
        const c = circuitFor(law, topology);
        const layout = layoutFor(c);
        const drive = topology.drive === "splitter" ? sineDrive(c, 1) : sineDrive(c, 0.3);
        let steps = 0;
        runDrive(c, layout, 200, drive, 200, (mode, d, s, committed) => {
          expect(maxAbs(independentKcl(c, layout, mode, d, s.x))).toBeLessThan(1e-12);
          expect(maxAbs(independentTrapezoid(c, layout, committed, d, s.x, H))).toBeLessThan(1e-12);
          expect(maxAbs(capacitorResidualsV(c, layout, mode, d, s.x))).toBeLessThan(1e-12);
          steps++;
        });
        expect(steps).toBe(200);
      }
    }
  });
});

// The detector elements' joint Newton system and its region search (the elements plan, Task 4).
// The Jacobian is checked against central differences of the residuals, and the region search by
// exhaustive search. The converged solutions' residuals are checked in detector-elements-kcl.test.ts.
import { describe, expect, test } from "bun:test";
import type { DiodeLaw } from "@/compressor-sim";
import { diodePair, integratorDiodes, singleDiode } from "@/detector-exp-network";
import { diodeCurrent, diodeModel } from "@/diode";
import { CARD_ELEMENTS, RECTIFIER_CONFIGS, type ElementsTopology } from "@/detector-elements-circuit";
import { ELEMENTS_MAX_ITERATIONS, limitJunction, regionConsistent, reverseLimitCounts, solveElements, solveRegion } from "@/detector-elements-solve";
import { junctionLimit, pnjlim } from "@/junction-newton";
import { branchLawCurrent, layoutFor, residuals, type Drive } from "@/detector-elements-system";
import { H, LAWS, TOPOLOGIES, capsAtRest, circuitFor, railStart, randomCase, restSolve, rng, runDrive, sineDrive, stepMode } from "./detector-elements-helpers";

function maxDiff(a: Float64Array, b: Float64Array): number {
  let m = 0;
  for (let i = 0; i < a.length; i++) m = Math.max(m, Math.abs((a[i] ?? NaN) - (b[i] ?? NaN)));
  return m;
}

describe("the detector elements' joint system", () => {
  test("branchLawCurrent is each branch's law: the PWL line, the junction law, and a string's series current", () => {
    const dio = integratorDiodes();
    const pre = diodePair("1N914", "1N914");
    const one = singleDiode("1N914");
    const pwl = { kind: "pwl", thresholdV: 0.45, onOhm: 250 } as const;
    const m = diodeModel("1N914");
    for (let v = -1.2; v <= 1.2 + 1e-9; v += 0.01) {
      expect(branchLawCurrent(pwl, v)).toBe(Math.max(0, (v - 0.45) / 250));
      expect(branchLawCurrent({ kind: "junction", model: m }, v)).toBe(diodeCurrent(m, v));
      for (const pair of [pre, dio.attack, dio.release, one]) {
        const want = pair.current(v);
        const got = branchLawCurrent({ kind: "junctions", models: pair.junctions }, v);
        expect(Math.abs(got - want)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(want));
      }
    }
  });

  test("the Jacobian matches central differences of the residuals within 1e-6 relative", () => {
    const rand = rng(20261214);
    const u = (lo: number, hi: number): number => lo + (hi - lo) * rand();
    let checked = 0;
    for (const law of LAWS) {
      for (const topology of TOPOLOGIES) {
        const c = circuitFor(law, topology);
        const layout = layoutFor(c);
        for (const modeKind of ["rest", "step"] as const) {
          for (let region = 0; region < 2 ** layout.bits; region++) {
            const { x, drive, mode } = randomCase(c, layout, u, modeKind);
            const { jac } = residuals(c, layout, mode, drive, region, x);
            // Central differences at steps 2e-4 and 1e-4 V, Richardson-extrapolated (error of
            // order step^4), so the differences' rounding stays far below the tolerance.
            const central = (col: number, hd: number): number[] => {
              const xp = Float64Array.from(x);
              const xm = Float64Array.from(x);
              xp[col] = (xp[col] ?? NaN) + hd;
              xm[col] = (xm[col] ?? NaN) - hd;
              const fp = residuals(c, layout, mode, drive, region, xp).f;
              const fm = residuals(c, layout, mode, drive, region, xm).f;
              return fp.map((v, i) => (v - (fm[i] ?? NaN)) / (2 * hd));
            };
            for (let col = 0; col < layout.size; col++) {
              const d1 = central(col, 2e-4);
              const d2 = central(col, 1e-4);
              for (let row = 0; row < layout.size; row++) {
                const jr = jac[row] ?? [];
                const an = jr[col] ?? NaN;
                const fd = (4 * (d2[row] ?? NaN) - (d1[row] ?? NaN)) / 3;
                // Relative to the entry, with a floor at 1e-9 of the row's largest entry for
                // entries at or near zero (the differences' rounding).
                const rowMax = Math.max(...jr.map(Math.abs));
                const tol = 1e-6 * Math.abs(an) + 1e-9 * rowMax;
                if (!(Math.abs(fd - an) <= tol)) {
                  throw new Error(`${law} ${JSON.stringify(topology)} ${modeKind} region ${region}: J[${row}][${col}] = ${an}, differences give ${fd}`);
                }
                checked++;
              }
            }
          }
        }
      }
    }
    expect(checked).toBeGreaterThan(1000);
  });
});

const PWL_CASES: readonly { law: DiodeLaw; topology: ElementsTopology }[] = (["pwl", "exponential-rectifier"] as const).flatMap((law) =>
  RECTIFIER_CONFIGS.map((rectifier) => ({ law, topology: { rectifier, downstream: "elements", drive: "splitter" } as const })),
);
const GRID_DRIVES: readonly number[] = [-1.5, -0.5, -0.05, -1e-4, 0, 1e-4, 0.05, 0.5, 1.5];

describe("the PWL region search", () => {
  test("exactly one region is consistent, or every consistent region gives the same solution within 1e-12 V", () => {
    let grids = 0;
    for (const { law, topology } of PWL_CASES) {
      const c = circuitFor(law, topology);
      const layout = layoutFor(c);
      for (const snap of runDrive(c, layout, 240, sineDrive(c, 1), 40)) {
        for (const a of GRID_DRIVES) {
          const drive: Drive = { node: "splitter", a };
          const mode = stepMode(c, snap.caps, H);
          const consistent: Float64Array[] = [];
          for (let region = 0; region < 2 ** layout.bits; region++) {
            const out = solveRegion(c, layout, mode, drive, region, snap.start.x, ELEMENTS_MAX_ITERATIONS);
            if (out.kind === "converged" && regionConsistent(c, layout, drive, region, out.x)) consistent.push(out.x);
          }
          expect(consistent.length).toBeGreaterThanOrEqual(1);
          const first = consistent[0];
          if (first === undefined) throw new Error("no consistent region");
          for (const x of consistent) expect(maxDiff(x, first)).toBeLessThanOrEqual(1e-12);
          grids++;
        }
      }
    }
    expect(grids).toBe(PWL_CASES.length * 7 * GRID_DRIVES.length);
  });

  test("the solution does not depend on start.region", () => {
    for (const { law, topology } of PWL_CASES) {
      const c = circuitFor(law, topology);
      const layout = layoutFor(c);
      const snaps = runDrive(c, layout, 120, sineDrive(c, 1), 60);
      for (const snap of snaps) {
        for (const a of [-0.5, 0, 0.05]) {
          const drive: Drive = { node: "splitter", a };
          const mode = stepMode(c, snap.caps, H);
          const ref = solveElements(c, mode, drive, { x: snap.start.x, region: 0 }, "test reference", ELEMENTS_MAX_ITERATIONS);
          for (let region = 0; region < 2 ** layout.bits; region++) {
            const s = solveElements(c, mode, drive, { x: snap.start.x, region }, `test from region ${region}`, ELEMENTS_MAX_ITERATIONS);
            expect(maxDiff(s.x, ref.x)).toBeLessThanOrEqual(1e-12);
          }
        }
      }
    }
  });

  test("non-convergence in every region throws, naming band, law, topology and drive and listing each region's outcome", () => {
    const c = circuitFor("pwl", CARD_ELEMENTS);
    const layout = layoutFor(c);
    const drive: Drive = { node: "splitter", a: 0.3 };
    let message = "";
    try {
      solveElements(c, { kind: "rest" }, drive, { x: railStart(c, layout, drive), region: 0 }, "forced cap", 1);
    } catch (e) {
      message = e instanceof Error ? e.message : String(e);
    }
    expect(message).toContain("forced cap");
    expect(message).toContain("band 2");
    expect(message).toContain("law pwl");
    expect(message).toContain("two-diodes-bias-path/elements/splitter");
    expect(message).toContain("drive splitter a = 0.3 V");
    expect(message).toContain("start region 0");
    for (let region = 0; region < 2 ** layout.bits; region++) expect(message).toContain(`region ${region}: not converged after 1 iteration`);
  });

  test("a region that does not converge is skipped, not fatal", () => {
    let cases = 0;
    for (const { law, topology } of PWL_CASES) {
      const c = circuitFor(law, topology);
      const layout = layoutFor(c);
      for (const snap of runDrive(c, layout, 120, sineDrive(c, 1), 40)) {
        for (const a of GRID_DRIVES) {
          const drive: Drive = { node: "splitter", a };
          const mode = stepMode(c, snap.caps, H);
          const full = solveElements(c, mode, drive, { x: snap.start.x, region: snap.start.region }, "test full cap", ELEMENTS_MAX_ITERATIONS);
          const cap = full.iterations;
          for (let region = 0; region < 2 ** layout.bits; region++) {
            if (region === full.region) continue;
            // Premise: this region, searched first, does not converge within the cap.
            if (solveRegion(c, layout, mode, drive, region, snap.start.x, cap).kind === "converged") continue;
            const s = solveElements(c, mode, drive, { x: snap.start.x, region }, "test skip", cap);
            expect(s.region).toBe(full.region);
            expect(maxDiff(s.x, full.x)).toBe(0);
            cases++;
          }
        }
      }
    }
    expect(cases).toBeGreaterThan(0);
  });

  test("a non-finite Jacobian ends the region as a singular Jacobian, not as a throw", () => {
    const c = circuitFor("pwl", CARD_ELEMENTS);
    const layout = layoutFor(c);
    const drive: Drive = { node: "splitter", a: 0 };
    const x = railStart(c, layout, drive);
    // Qn09's exponential overflows at a 50 V junction voltage: the rows and Jacobian are infinite.
    const vbe = layout.junction.vbe;
    if (vbe === null) throw new Error("no vbe");
    x[vbe] = 50;
    const out = solveRegion(c, layout, { kind: "rest" }, drive, 0, x, ELEMENTS_MAX_ITERATIONS);
    expect(out.kind).toBe("singular");
    expect(out.iterations).toBe(1);
    expect(() => solveElements(c, { kind: "rest" }, drive, { x, region: 0 }, "overflow", ELEMENTS_MAX_ITERATIONS)).toThrow(/region 0: singular Jacobian at column \d+ in iteration 1/);
  });

  test("a non-finite iterate ends the region as such, with its last iterate", () => {
    const c = circuitFor("pwl", CARD_ELEMENTS);
    const layout = layoutFor(c);
    const drive: Drive = { node: "splitter", a: 0 };
    const x = railStart(c, layout, drive);
    // A NaN at tp65: the Jacobian stays finite (tp65 enters it only through constants), so the
    // linear solve succeeds and the step, and with it the iterate, is NaN.
    const t = layout.node.tp65;
    if (t === null) throw new Error("no tp65");
    x[t] = NaN;
    const out = solveRegion(c, layout, { kind: "rest" }, drive, 0, x, ELEMENTS_MAX_ITERATIONS);
    expect(out.kind).toBe("non-finite");
    expect(out.iterations).toBe(1);
    expect(() => solveElements(c, { kind: "rest" }, drive, { x, region: 0 }, "nan", ELEMENTS_MAX_ITERATIONS)).toThrow(/region 0: non-finite iterate in iteration 1, last iterate \[.*NaN/);
  });

  test("the reverse junction limit fires in an accepted region on a large step: exponential-rectifier, 3 V from rest", () => {
    const c = circuitFor("exponential-rectifier", CARD_ELEMENTS);
    const layout = layoutFor(c);
    const r = restSolve(c, layout);
    const before = reverseLimitCounts(c).accepted;
    // Dn02's junction goes from about +0.23 V to about −5.5 V in one step; from a forward vold the
    // limit stops each step at −vold − 1 V.
    const s = solveElements(c, stepMode(c, capsAtRest(layout, r.x), H), { node: "splitter", a: 3 }, { x: r.x, region: r.region }, "large step", ELEMENTS_MAX_ITERATIONS);
    expect(reverseLimitCounts(c).accepted).toBeGreaterThan(before);
    const d2 = layout.junction.d2;
    if (d2 === null) throw new Error("no d2");
    expect(s.x[d2] ?? NaN).toBeLessThan(-1.5);
  });
  test("a converged region whose residuals cannot meet their limits throws, naming them", () => {
    const c = circuitFor("pwl", CARD_ELEMENTS);
    const layout = layoutFor(c);
    const r = restSolve(c, layout);
    const caps = capsAtRest(layout, r.x);
    if (caps.c06 === null) throw new Error("no Cn06");
    // Cn06's companion k = 1e-30 ohm pins the line to its history 10 mV above rest; the line's
    // network current (about 1e-5 A) is then below one ulp of the companion's, so Newton's step
    // vanishes while KCL at the line stays far above 1e-12 A.
    const mode = stepMode(c, { ...caps, c06: { v: caps.c06.v + 0.01, i: 0 } }, H);
    if (mode.kind !== "step" || mode.c06 === null) throw new Error("step mode");
    const pinned = { ...mode, c06: { ...mode.c06, k: 1e-30 } };
    const drive: Drive = { node: "splitter", a: 0 };
    let message = "";
    try {
      solveElements(c, pinned, drive, { x: r.x, region: r.region }, "pinned line", ELEMENTS_MAX_ITERATIONS);
    } catch (e) {
      message = e instanceof Error ? e.message : String(e);
    }
    expect(message).toContain("pinned line");
    expect(message).toContain("band 2, law pwl");
    expect(message).toContain("residuals exceed their limits");
    expect(message).toContain('"line"');
  });
});

describe("the junction step limit", () => {
  test("forward steps are pnjlim's; a reverse step is limited as ngspice's DEVpnjlim does", () => {
    const lim = junctionLimit(diodeModel("1N914"));
    for (const [vnew, vold] of [[0.9, 0.3], [2, 0.1], [0.7, -0.4], [0.5, 0.45], [0.2, 0.1]] as const) {
      expect(limitJunction(vnew, vold, lim)).toBe(pnjlim(vnew, vold, lim));
    }
    // vnew < 0: the floor is −vold − 1 from a forward vold, 2·vold − 1 from a reverse one.
    expect(limitJunction(-5, 0.3, lim)).toBe(-0.3 - 1);
    expect(limitJunction(-5, -0.2, lim)).toBe(2 * -0.2 - 1);
    expect(limitJunction(-1, 0.3, lim)).toBe(-1);
    expect(limitJunction(-0.5, 0, lim)).toBe(-0.5);
    expect(limitJunction(-3, 0, lim)).toBe(-1);
  });
});

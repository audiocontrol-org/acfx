// The detector elements' joint Newton system and its region search (the elements plan, Task 4).
// The Jacobian is checked against central differences of the residuals; converged solutions
// against KCL written out in the test from node voltages alone (detector-elements-helpers.ts),
// never against the card.
import { describe, expect, test } from "bun:test";
import type { DiodeLaw } from "@/compressor-sim";
import { diodePair, integratorDiodes, singleDiode } from "@/detector-exp-network";
import { diodeCurrent, diodeModel } from "@/diode";
import { CARD_ELEMENTS, RECTIFIER_CONFIGS, elementsCircuit, type ElementsCircuit, type ElementsTopology } from "@/detector-elements-circuit";
import { ELEMENTS_MAX_ITERATIONS, regionConsistent, solveElements, solveRegion, type Solution } from "@/detector-elements-solve";
import { branchLawCurrent, capacitorResidualsV, kclResidualsA, layoutFor, residuals, type Drive, type Layout, type Mode } from "@/detector-elements-system";
import {
  H, LAWS, TOPOLOGIES, advanceCaps, baseline, capsAtRest, independentKcl, maxAbs, railStart, rng, stepMode, type CapState,
} from "./detector-elements-helpers";

const BAND = 2;

function circuitFor(law: DiodeLaw, topology: ElementsTopology): ElementsCircuit {
  return elementsCircuit(BAND, law, topology, baseline(BAND));
}

function zeroDrive(c: ElementsCircuit): Drive {
  return c.topology.drive === "splitter" ? { node: "splitter", a: 0 } : { node: "tp66", volts: 3.3 };
}

/** The zero-drive rest of the circuit, solved from the rail start and region 0. */
function rest(c: ElementsCircuit, layout: Layout): Solution {
  const drive = zeroDrive(c);
  return solveElements(c, { kind: "rest" }, drive, { x: railStart(c, layout, drive), region: 0 }, "test rest", ELEMENTS_MAX_ITERATIONS);
}

interface Snapshot {
  caps: CapState;
  start: { x: Float64Array; region: number };
}

/** A 1 kHz sine splitter drive of the given peak from rest, keeping every `every`-th committed state. */
function sineRun(c: ElementsCircuit, layout: Layout, samples: number, peak: number, every: number, check?: (mode: Mode, drive: Drive, s: Solution) => void): Snapshot[] {
  const r = rest(c, layout);
  let caps = capsAtRest(layout, r.x);
  let start = { x: r.x, region: r.region };
  const out: Snapshot[] = [{ caps, start }];
  for (let n = 1; n <= samples; n++) {
    const drive: Drive = { node: "splitter", a: peak * Math.sin(2 * Math.PI * 1000 * n * H) };
    const mode = stepMode(c, caps, H);
    const s = solveElements(c, mode, drive, start, `test sine sample ${n}`, ELEMENTS_MAX_ITERATIONS);
    check?.(mode, drive, s);
    caps = advanceCaps(c, layout, mode, drive, s.x);
    start = { x: s.x, region: s.region };
    if (n % every === 0) out.push({ caps, start });
  }
  return out;
}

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
            const x = new Float64Array(layout.size);
            const { node, junction } = layout;
            for (const [i, lo, hi] of [
              [node.anode1, 3.0, 4.0], [node.anode2, 3.0, 4.0], [node.tp67, 3.0, 4.0], [node.tp66, 2.0, 4.0], [node.tp65, 2.0, 3.5], [node.line, 2.0, 3.5],
              ...Object.values(junction).map((j) => [j, -1, 0.8] as const),
            ] as const) {
              if (i !== null) x[i] = u(lo, hi);
            }
            const drive: Drive = topology.drive === "splitter" ? { node: "splitter", a: u(-2, 2) } : { node: "tp66", volts: u(2.0, 4.0) };
            const comp = (cap: number, lo: number, hi: number): { k: number; base: number } => ({ k: H / (2 * cap), base: u(lo, hi) });
            const mode: Mode = modeKind === "rest" ? { kind: "rest" } : {
              kind: "step", c09: comp(c.c09, -6, -1), c08: comp(c.c08, -6, -1), c10: comp(c.c10, 2, 4), c06: comp(c.c06, 2, 3.5),
            };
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

  test("a converged step's KCL residuals are under 1e-12 A at every node and each capacitor's trapezoidal residual is under 1e-12 V", () => {
    for (const law of LAWS) {
      const c = circuitFor(law, CARD_ELEMENTS);
      const layout = layoutFor(c);
      let steps = 0;
      sineRun(c, layout, 2000, 1, 2000, (mode, drive, s) => {
        const ind = independentKcl(c, layout, mode, drive, s.x);
        expect(Object.keys(ind).sort()).toEqual(["anode1", "anode2", "line", "tp65", "tp66", "tp67"]);
        expect(maxAbs(ind)).toBeLessThan(1e-12);
        expect(maxAbs(kclResidualsA(c, layout, mode, drive, s.x))).toBeLessThan(1e-12);
        const cap = capacitorResidualsV(c, layout, mode, drive, s.x);
        expect(Object.keys(cap).sort()).toEqual(["c06", "c08", "c09", "c10"]);
        expect(maxAbs(cap)).toBeLessThan(1e-12);
        steps++;
      });
      expect(steps).toBe(2000);
    }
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
      for (const snap of sineRun(c, layout, 240, 1, 40)) {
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
      const snaps = sineRun(c, layout, 120, 1, 60);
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
      for (const snap of sineRun(c, layout, 120, 1, 40)) {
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
});

// The detector elements' step (the elements plan, Task 6): one sample of the elements circuit by
// the trapezoidal rule, each node relative to its own solved rest (decision 3). Checked against
// circuit identities written out in the test: d₀'s place in the PWL diode conditions (design
// §3.1, §8 risk 3), the exponential integrator diodes' own laws at d₀ + Δ, Qn09's cut-off
// (decision 5), KCL and each capacitor's trapezoidal identity, and drive reversal. Never against
// the card.
import { describe, expect, test } from "bun:test";
import type { DiodeLaw } from "@/compressor-sim";
import { CARD_ELEMENTS, type BranchLaw, type ElementsTopology } from "@/detector-elements-circuit";
import { ELEMENTS_NODES, layoutFor, type Drive } from "@/detector-elements-system";
import { elementsRestState, elementsStep, type ElementsResult, type ElementsState } from "@/detector-elements-step";
import { diodePair, singleDiode } from "@/detector-exp-network";
import { detectorCircuit, integratorStep, restLevel } from "@/detector-step";
import { H, LAWS, TOPOLOGIES, baseline, branchCurrent, independentKcl, independentTrapezoid, maxAbs, stepMode } from "./detector-elements-helpers";
import { TP66_DRIVEN, absolute, bench, num, ramp, run, sine1k, splitter, tp66, type Bench } from "./detector-elements-step-helpers";
import { bisect } from "./detector-rest-hand";

const PWL_INTEGRATOR_LAWS: readonly DiodeLaw[] = ["pwl", "exponential-rectifier"];
const RAMP = 96; // 2 ms at 48 kHz

function pwlThreshold(law: BranchLaw): number {
  if (law.kind !== "pwl") throw new Error(`test: expected a PWL branch, got ${law.kind}`);
  return law.thresholdV;
}

/** The integrator's departure: ΔV₆₅ − ΔV_line. */
const diffOf = (r: ElementsResult): number => num(r.tp65, "tp65") - num(r.line, "line");

/**
 * From one committed state, trial steps whose imposed tp66 is swept so that the branch's
 * departure `along` passes `boundary` within ±2 µV. Every trial must give no current below
 * boundary − 1e-9 V and a positive one above boundary + 1e-9 V; and the sweep must reach both
 * sides within 1 µV (else it proves nothing). sign is +1 when `along` rises with tp66.
 */
function sweepBoundary(
  b: Bench, from: ElementsState, qNear: number, sign: 1 | -1, along: (r: ElementsResult) => number, current: (r: ElementsResult) => number, boundary: number,
): void {
  const trial = (q: number): ElementsResult => elementsStep(b.c, b.rest, from, tp66(q), H);
  const u0 = sign * qNear;
  const uStar = bisect((u) => along(trial(sign * u)) - boundary, u0 - 0.05, u0, "the boundary's tp66");
  let below = 0;
  let above = 0;
  for (let j = -400; j <= 400; j++) {
    const r = trial(sign * (uStar + j * 5e-9));
    const d = along(r);
    const i = current(r);
    if (d < boundary - 1e-9) expect(i).toBe(0);
    if (d > boundary + 1e-9) expect(i).toBeGreaterThan(0);
    if (d < boundary - 1e-9 && d > boundary - 1e-6) below++;
    if (d > boundary + 1e-9 && d < boundary + 1e-6) above++;
  }
  expect(below).toBeGreaterThan(10);
  expect(above).toBeGreaterThan(10);
}

describe("the detector elements' step", () => {
  test("zero drive from rest stays at rest within 1e-12 V for 1000 steps, per law and topology", () => {
    for (const law of LAWS) {
      for (const topology of TOPOLOGIES) {
        const b = bench(law, topology);
        const zero: Drive = topology.drive === "splitter" ? splitter(0) : tp66(0);
        run(b, 1000, () => zero, (_n, r) => {
          for (const node of ["tp67", "tp66", "tp65", "line", "anode1", "anode2"] as const) {
            const v = r[node];
            if (v !== null) expect(Math.abs(v)).toBeLessThan(1e-12);
          }
          if (r.iE !== null) expect(Math.abs(r.iE - num(b.rest.iE0, "iE0"))).toBeLessThan(1e-15);
        });
      }
    }
  }, 60_000);

  test("d₀ in the PWL conditions: attack begins at ΔV₆₅ − ΔV_line = V_attack − d₀, where the existing integratorStep does not conduct", () => {
    for (const law of PWL_INTEGRATOR_LAWS) {
      const b = bench(law, TP66_DRIVEN);
      const d0 = num(b.rest.d0, "d0");
      const vAttack = pwlThreshold(b.c.attack);
      const boundary = vAttack - d0;
      expect(d0).toBeGreaterThan(0);
      // tp66 rises 1 V over 2 ms: tp65 follows and the line lags behind Cn06.
      const q = ramp(1, RAMP);
      const found: { crossing: { from: ElementsState; q: number } | null } = { crossing: null };
      let sides = { below: 0, above: 0 };
      run(b, 2 * RAMP, (n) => tp66(q(n)), (n, r, from) => {
        const d = diffOf(r);
        if (d < boundary - 1e-9) {
          expect(r.currents.attack).toBe(0);
          sides = { ...sides, below: sides.below + 1 };
        }
        if (d > boundary + 1e-9) {
          expect(r.currents.attack).toBeGreaterThan(0);
          sides = { ...sides, above: sides.above + 1 };
        }
        if (found.crossing === null && d > boundary) found.crossing = { from, q: q(n) };
      });
      expect(sides.below).toBeGreaterThan(0);
      expect(sides.above).toBeGreaterThan(0);
      const at = found.crossing;
      if (at === null) throw new Error("test: the ramp never reached the attack boundary");
      sweepBoundary(b, at.from, at.q, 1, diffOf, (r) => r.currents.attack, boundary);

      // Between V_attack − d₀ and V_attack the elements conduct attack. The existing integratorStep,
      // given the same ΔV₆₅ (plus restLevel) as its tp66 and the same committed line (plus restLevel),
      // stays in its no-bypass region: the difference is d₀ alone.
      const trial = (qq: number): ElementsResult => elementsStep(b.c, b.rest, at.from, tp66(qq), H);
      const mid = vAttack - d0 / 2;
      const qMid = bisect((qq) => diffOf(trial(qq)) - mid, at.q - 0.05, at.q + 0.1, "the mid-window tp66");
      const r = trial(qMid);
      expect(diffOf(r)).toBeGreaterThan(boundary + 1e-3);
      expect(diffOf(r)).toBeLessThan(vAttack - 1e-3);
      expect(r.currents.attack).toBeGreaterThan(0);
      const dc = detectorCircuit(2, baseline(2));
      const r0 = restLevel(dc);
      const c06 = at.from.c06;
      if (c06 === null) throw new Error("test: no Cn06 state");
      const prev = { v10: 0, i10: 0, tp66: 0, line: c06.v - num(b.rest.volts.line, "line") + r0, i06: c06.i };
      const t = num(r.tp65, "tp65") + r0;
      const classic = integratorStep(dc, prev, t, H);
      const k = H / (2 * dc.c06);
      const noBypass = (prev.line + k * prev.i06 + k * (t / dc.r40)) / (1 + k / dc.r40);
      expect(Math.abs(classic.line - noBypass)).toBeLessThan(1e-14);
      expect(t - classic.line).toBeLessThan(dc.attackThreshold);
    }
  }, 60_000);

  test("d₀ in the PWL conditions: release begins at ΔV_line − ΔV₆₅ = V_release + d₀", () => {
    for (const law of PWL_INTEGRATOR_LAWS) {
      const b = bench(law, TP66_DRIVEN);
      const d0 = num(b.rest.d0, "d0");
      const boundary = pwlThreshold(b.c.release) + d0;
      const along = (r: ElementsResult): number => -diffOf(r);
      // tp66 up 1 V, held 0.25 s so the line follows, then down 1.6 V over 2 ms: the line is left above tp65.
      const hold = 12_000;
      const up = ramp(1, RAMP);
      const down = (n: number): number => (n <= RAMP + hold ? up(n) : ramp(-1.6, RAMP, 1)(n - RAMP - hold));
      const found: { crossing: { from: ElementsState; q: number } | null } = { crossing: null };
      let sides = { below: 0, above: 0 };
      run(b, 2 * RAMP + hold + 480, (n) => tp66(down(n)), (n, r, from) => {
        const d = along(r);
        if (d < boundary - 1e-9) {
          expect(r.currents.release).toBe(0);
          sides = { ...sides, below: sides.below + 1 };
        }
        if (d > boundary + 1e-9) {
          expect(r.currents.release).toBeGreaterThan(0);
          sides = { ...sides, above: sides.above + 1 };
        }
        if (found.crossing === null && d > boundary) found.crossing = { from, q: down(n) };
      });
      expect(sides.below).toBeGreaterThan(0);
      expect(sides.above).toBeGreaterThan(0);
      const at = found.crossing;
      if (at === null) throw new Error("test: the fall never reached the release boundary");
      sweepBoundary(b, at.from, at.q, -1, along, (r) => r.currents.release, boundary);
    }
  }, 60_000);

  test("exponential integrator diodes carry their law at d₀ + Δ (exponential-all)", () => {
    const b = bench("exponential-all", TP66_DRIVEN);
    const d0 = num(b.rest.d0, "d0");
    const attackPair = diodePair("1N914", "SFD108");
    const releaseDiode = singleDiode("1N914");
    const hold = 2400;
    const up = ramp(1, RAMP);
    const drive = (n: number): number => (n <= RAMP + hold ? up(n) : ramp(-1.6, RAMP, 1)(n - RAMP - hold));
    let maxAttack = 0;
    let maxRelease = 0;
    run(b, 2 * RAMP + hold + 480, (n) => tp66(drive(n)), (_n, r) => {
      const v = d0 + diffOf(r);
      const ia = attackPair.current(v);
      const ir = releaseDiode.current(-v);
      expect(Math.abs(r.currents.attack - ia)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(ia));
      expect(Math.abs(r.currents.release - ir)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(ir));
      maxAttack = Math.max(maxAttack, ia);
      maxRelease = Math.max(maxRelease, ir);
    });
    // Both diodes conduct strongly somewhere in the run, so the law is checked where it matters.
    expect(maxAttack).toBeGreaterThan(1e-6);
    expect(maxRelease).toBeGreaterThan(1e-6);
  }, 60_000);

  test("a falling tp66 takes I_E smoothly to 0 (tp66 down 1.5 V over 2 ms, then held 0.1 s)", () => {
    for (const law of LAWS) {
      const b = bench(law, TP66_DRIVEN);
      const q = ramp(-1.5, RAMP);
      const samples = RAMP + 4800;
      const T = new Float64Array(samples + 1);
      const L = new Float64Array(samples + 1);
      const iE = new Float64Array(samples + 1);
      const active: boolean[] = [true];
      T[0] = num(b.rest.volts.tp65, "tp65");
      L[0] = num(b.rest.volts.line, "line");
      iE[0] = num(b.rest.iE0, "iE0");
      let minVbe = Infinity;
      run(b, samples, (n) => tp66(q(n)), (n, r) => {
        T[n] = absolute(b.rest, r, "tp65");
        L[n] = absolute(b.rest, r, "line");
        iE[n] = num(r.iE, "iE");
        if (r.qn09Active === null) throw new Error("test: no qn09Active");
        active.push(r.qn09Active);
        minVbe = Math.min(minVbe, absolute(b.rest, r, "tp66") - (T[n] ?? NaN));
      });
      // Premise: Qn09 reaches cut-off, and at least one sample flips qn09Active.
      expect(minVbe).toBeLessThanOrEqual(0);
      const flips = active.flatMap((a, n) => (n > 0 && active[n - 1] === true && !a ? [n] : []));
      const reactivations = active.filter((a, n) => n > 0 && active[n - 1] === false && a).length;
      expect(flips.length).toBe(1);
      expect(reactivations).toBe(0);
      for (let n = 1; n <= samples; n++) expect(iE[n] ?? NaN).toBeLessThanOrEqual(iE[n - 1] ?? NaN);
      expect(iE[samples]).toBe(0);
      // The line's trapezoidal identity, with Cn06's current from the branch laws written out here.
      const k = H / (2 * b.c.c06);
      const i06 = (t: number, l: number): number =>
        (t - l) / b.c.r40 + branchCurrent(b.c.attack, "attack", t - l) - branchCurrent(b.c.release, "release", l - t) - l / b.c.leakOhm;
      for (let n = 1; n <= samples; n++) {
        const t0 = T[n - 1] ?? NaN;
        const l0 = L[n - 1] ?? NaN;
        const t1 = T[n] ?? NaN;
        const l1 = L[n] ?? NaN;
        expect(Math.abs(l1 - l0 - k * (i06(t0, l0) + i06(t1, l1)))).toBeLessThan(1e-12);
      }
      // No jump at the flip: no larger than twice the largest of the five samples on each side.
      const f = flips[0] ?? NaN;
      for (const x of [T, L]) {
        const step = (n: number): number => Math.abs((x[n] ?? NaN) - (x[n - 1] ?? NaN));
        const neighbours = [1, 2, 3, 4, 5].flatMap((d) => [step(f - d), step(f + d)]);
        expect(step(f)).toBeLessThanOrEqual(2 * Math.max(...neighbours));
      }
    }
  }, 60_000);

  test("the step's KCL and capacitor residuals are under their limits in every accepted step (1 kHz, 1 V, 0.1 s), Cn10's against its committed state", () => {
    for (const law of LAWS) {
      const b = bench(law, CARD_ELEMENTS);
      const layout = layoutFor(b.c);
      const drive = sine1k(1);
      run(b, 4800, drive, (n, r, from) => {
        expect(Object.keys(r.kclResidualsA).sort()).toEqual([...ELEMENTS_NODES].sort());
        expect(Object.keys(r.capacitorResidualsV).sort()).toEqual(["c06", "c08", "c09", "c10"]);
        expect(maxAbs(r.kclResidualsA)).toBeLessThan(1e-12);
        expect(maxAbs(r.capacitorResidualsV)).toBeLessThan(1e-12);
        // Written out in the test, from the absolute solution and the committed state.
        const x = r.next.start.x;
        expect(maxAbs(independentKcl(b.c, layout, stepMode(b.c, from, H), drive(n), x))).toBeLessThan(1e-12);
        expect(maxAbs(independentTrapezoid(b.c, layout, from, drive(n), x, H))).toBeLessThan(1e-12);
        // Cn10 is in series with Rn37 under tp66: v' = tp66 − Rn37·i', and v' − v = k·(i + i').
        const k10 = H / (2 * b.c.c10);
        const c10 = r.next.c10;
        expect(Math.abs(c10.v - (absolute(b.rest, r, "tp66") - b.c.r37 * c10.i))).toBeLessThan(1e-12);
        expect(Math.abs(c10.v - from.c10.v - k10 * (from.c10.i + c10.i))).toBeLessThan(1e-12);
      });
    }
  }, 60_000);

  test("reversing the drive gives the same outputs, with the anodes swapped", () => {
    for (const law of LAWS) {
      const b = bench(law, CARD_ELEMENTS);
      // The reversal is a symmetry only of a symmetric pair.
      expect(b.c.r33).toBe(b.c.r34);
      expect(b.c.c08).toBe(b.c.c09);
      let plus = elementsRestState(b.rest);
      let minus = elementsRestState(b.rest);
      for (let n = 1; n <= 4800; n++) {
        const a = Math.sin(2 * Math.PI * 1000 * n * H);
        const rp = elementsStep(b.c, b.rest, plus, splitter(a), H);
        const rm = elementsStep(b.c, b.rest, minus, splitter(-a), H);
        for (const node of ["tp67", "tp66", "tp65", "line"] as const) expect(Math.abs(num(rp[node], node) - num(rm[node], node))).toBeLessThan(1e-12);
        expect(Math.abs(num(rp.anode1, "anode1") - num(rm.anode2, "anode2"))).toBeLessThan(1e-12);
        expect(Math.abs(num(rp.anode2, "anode2") - num(rm.anode1, "anode1"))).toBeLessThan(1e-12);
        expect(Math.abs(rp.currents.rectifier1 - rm.currents.rectifier2)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(rp.currents.rectifier1));
        expect(Math.abs(rp.currents.rectifier2 - rm.currents.rectifier1)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(rp.currents.rectifier2));
        // Each diode's current is its own law at its own anode (absolute), written out in the helpers.
        for (const r of [rp, rm]) {
          const p = absolute(b.rest, r, "tp67");
          const i1 = branchCurrent(b.c.rectifierDiode, "rectifier", absolute(b.rest, r, "anode1") - p);
          const i2 = branchCurrent(b.c.rectifierDiode, "rectifier", absolute(b.rest, r, "anode2") - p);
          expect(Math.abs(r.currents.rectifier1 - i1)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(i1));
          expect(Math.abs(r.currents.rectifier2 - i2)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(i2));
        }
        plus = rp.next;
        minus = rm.next;
      }
    }
  }, 60_000);

  test("configuration 2's anodes are the ideal sources' departures, +a and −a, and each diode carries its law from its own source", () => {
    for (const law of LAWS) {
      for (const downstream of ["none", "elements"] as const) {
        const b = bench(law, { rectifier: "two-diodes", downstream, drive: "splitter" });
        let conducted = 0;
        run(b, 480, sine1k(1), (n, r) => {
          const a = Math.sin(2 * Math.PI * 1000 * n * H);
          expect(r.anode1).toBe(a);
          expect(r.anode2).toBe(-a);
          const p = absolute(b.rest, r, "tp67");
          const i1 = branchCurrent(b.c.rectifierDiode, "rectifier", b.c.rail38 + a - p);
          const i2 = branchCurrent(b.c.rectifierDiode, "rectifier", b.c.rail38 - a - p);
          expect(Math.abs(r.currents.rectifier1 - i1)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(i1));
          expect(Math.abs(r.currents.rectifier2 - i2)).toBeLessThanOrEqual(1e-15 + 1e-9 * Math.abs(i2));
          if (Math.abs(i1 - i2) > 1e-6) conducted++;
        });
        // The two diodes' currents differ strongly, so a swapped pair would show.
        expect(conducted).toBeGreaterThan(100);
      }
    }
  });

  test("with both drives at zero both rectifier diodes carry their rest currents", () => {
    for (const law of LAWS) {
      for (const rectifier of ["two-diodes", "two-diodes-bias-path"] as const) {
        for (const downstream of ["none", "elements"] as const) {
          const topology: ElementsTopology = { rectifier, downstream, drive: "splitter" };
          const b = bench(law, topology);
          const r = elementsStep(b.c, b.rest, elementsRestState(b.rest), splitter(0), H);
          expect(b.rest.currents.rectifier1).toBeGreaterThan(0);
          expect(Math.abs(r.currents.rectifier1 - b.rest.currents.rectifier1)).toBeLessThan(1e-15);
          expect(Math.abs(r.currents.rectifier2 - b.rest.currents.rectifier2)).toBeLessThan(1e-15);
          expect(r.currents.rectifier1).toBe(r.currents.rectifier2);
        }
      }
    }
  });

  test("the step never mutates its state, and the same state and drive give the same result", () => {
    for (const law of LAWS) {
      const b = bench(law, CARD_ELEMENTS);
      const state = run(b, 50, sine1k(1));
      const copy = structuredClone(state);
      const one = elementsStep(b.c, b.rest, state, splitter(0.7), H);
      expect(state).toEqual(copy);
      const two = elementsStep(b.c, b.rest, state, splitter(0.7), H);
      expect(two).toEqual(one);
    }
  });

  test("the rest state holds each capacitor at its rest voltage with zero current", () => {
    const b = bench("pwl", CARD_ELEMENTS);
    const s = elementsRestState(b.rest);
    expect(s.c09).toEqual({ v: -num(b.rest.volts.anode1, "anode1"), i: 0 });
    expect(s.c08).toEqual({ v: -num(b.rest.volts.anode2, "anode2"), i: 0 });
    expect(s.c10).toEqual({ v: b.rest.volts.tp66, i: 0 });
    expect(s.c06).toEqual({ v: num(b.rest.volts.line, "line"), i: 0 });
    expect(s.start.x).toEqual(b.rest.x);
    expect(s.start.region).toBe(b.rest.region);
    const none = bench("pwl", { rectifier: "two-diodes", downstream: "none", drive: "splitter" });
    const sn = elementsRestState(none.rest);
    expect(sn.c08).toBeNull();
    expect(sn.c09).toBeNull();
    expect(sn.c06).toBeNull();
  });

  test("a mismatched rest, state, drive or step size throws, naming it", () => {
    const b = bench("pwl", CARD_ELEMENTS);
    const other = bench("exponential-rectifier", CARD_ELEMENTS);
    const s = elementsRestState(b.rest);
    expect(() => elementsStep(b.c, other.rest, s, splitter(0), H)).toThrow(/rest/);
    expect(() => elementsStep(b.c, b.rest, s, splitter(0), 0)).toThrow(/step size/);
    expect(() => elementsStep(b.c, b.rest, s, tp66(0), H)).toThrow(/drive/);
    expect(() => elementsStep(b.c, b.rest, { ...s, c06: null }, splitter(0), H)).toThrow(/Cn06/);
  });
});

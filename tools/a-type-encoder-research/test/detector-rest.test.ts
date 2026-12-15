// The detector's own rest (the elements plan, Task 5): the DC operating point of the elements
// circuit with every capacitor open, per band, diode law and topology. Checked against hand
// solves by nested bisection (detector-rest-hand.ts), the base model's own rest points
// (restLevel, rectifierRest, exponentialRectifier), KCL written out in the test, and identities
// of the circuit. Never against the card.
import { describe, expect, test } from "bun:test";
import { cardValue } from "@/card-values";
import type { DiodeLaw } from "@/compressor-sim";
import { isBand } from "@/detector";
import { rectifierRest } from "@/detector-amplifier";
import { CARD_ELEMENTS, elementsCircuit, type ElementsTopology } from "@/detector-elements-circuit";
import { layoutFor } from "@/detector-elements-system";
import { exponentialRectifier } from "@/detector-exp";
import { diodePair, singleDiode } from "@/detector-exp-network";
import { detectorRest, detectorRestFor, type DetectorRest } from "@/detector-rest";
import { detectorCircuit, restLevel } from "@/detector-step";
import { LAWS, TOPOLOGIES, baseline, independentKcl, maxAbs } from "./detector-elements-helpers";
import { handRest, handValues, type HandRest } from "./detector-rest-hand";

const BANDS = [1, 2, 3, 4] as const;

function num(v: number | null, name: string): number {
  if (v === null) throw new Error(`test: ${name} is null`);
  return v;
}

function restOf(band: number, law: DiodeLaw, topology: ElementsTopology): DetectorRest {
  return detectorRestFor(band, law, topology, baseline(band));
}

const topo = (rectifier: ElementsTopology["rectifier"], downstream: ElementsTopology["downstream"]): ElementsTopology => ({ rectifier, downstream, drive: "splitter" });

/** The module's CARD_ELEMENTS rest against the hand solve: every node within 1e-9 V, I_E0 within 1e-15 A. */
function expectHand(rest: DetectorRest, hand: HandRest): void {
  expect(Math.abs(num(rest.volts.anode1, "anode1") - hand.anode)).toBeLessThan(1e-9);
  expect(Math.abs(num(rest.volts.anode2, "anode2") - hand.anode)).toBeLessThan(1e-9);
  expect(Math.abs(num(rest.volts.tp67, "tp67") - hand.tp67)).toBeLessThan(1e-9);
  expect(Math.abs(rest.volts.tp66 - hand.tp66)).toBeLessThan(1e-9);
  expect(Math.abs(num(rest.volts.tp65, "tp65") - hand.tp65)).toBeLessThan(1e-9);
  expect(Math.abs(num(rest.volts.line, "line") - hand.line)).toBeLessThan(1e-9);
  expect(Math.abs(num(rest.vbe0, "vbe0") - hand.vbe)).toBeLessThan(1e-9);
  expect(Math.abs(num(rest.d0, "d0") - hand.d0)).toBeLessThan(1e-9);
  expect(Math.abs(num(rest.iE0, "iE0") - hand.iE)).toBeLessThan(1e-15);
  expect(Math.abs(num(rest.iB0, "iB0") - hand.iB)).toBeLessThan(1e-15);
  expect(Math.abs(rest.currents.rectifier1 - hand.ik)).toBeLessThan(1e-15);
  expect(Math.abs(rest.currents.rectifier2 - hand.ik)).toBeLessThan(1e-15);
}

describe("the detector's own rest", () => {
  test("the rest's KCL residual is under 1e-12 A at every node, per band, law and topology", () => {
    let checked = 0;
    for (const band of BANDS) {
      for (const law of LAWS) {
        for (const topology of TOPOLOGIES) {
          const rest = restOf(band, law, topology);
          const c = elementsCircuit(band, law, topology, baseline(band));
          const layout = layoutFor(c);
          const drive = topology.drive === "splitter" ? { node: "splitter" as const, a: 0 } : { node: "tp66" as const, volts: rest.volts.tp66 };
          // The module's own residuals, and KCL written out in the test (detector-elements-helpers.ts).
          const want = independentKcl(c, layout, { kind: "rest" }, drive, rest.x);
          expect(Object.keys(rest.kclResidualsA).sort()).toEqual(Object.keys(want).sort());
          expect(rest.maxResidualA).toBeLessThan(1e-12);
          expect(rest.maxResidualA).toBe(maxAbs(rest.kclResidualsA));
          expect(maxAbs(want)).toBeLessThan(1e-12);
          if (topology.downstream === "elements") {
            // The reported line currents: the leak is the line over Rn10 + Rn11 ∥ Rn12, and it is
            // what Rn40 and the integrator diodes carry from tp65.
            const v = handValues(band, baseline(band));
            const t = num(rest.volts.tp65, "tp65");
            const l = num(rest.volts.line, "line");
            const cur = rest.currents;
            expect(Math.abs(cur.leak - l / v.leak)).toBeLessThan(1e-18);
            expect(Math.abs((t - l) / v.r40 + cur.attack - cur.release - cur.leak)).toBeLessThan(1e-15);
          }
          checked++;
        }
      }
    }
    expect(checked).toBe(4 * 3 * TOPOLOGIES.length);
  }, 60_000);

  test("PWL CARD_ELEMENTS rest equals a hand solve", () => {
    for (const band of BANDS) {
      const v = handValues(band, baseline(band));
      const hand = handRest(band, "pwl", baseline(band));
      // Premises: the integrator diodes and the Dn04-Dn05 pair are off at rest.
      expect(hand.d0).toBeLessThan(v.attackThreshold);
      expect(-hand.d0).toBeLessThan(v.releaseThreshold);
      expect(v.r36 * hand.iB).toBeLessThan(v.preThreshold);
      const rest = restOf(band, "pwl", CARD_ELEMENTS);
      expectHand(rest, hand);
      const t = num(rest.volts.tp65, "tp65");
      expect(Math.abs(num(rest.d0, "d0") - (t * v.r40) / (v.leak + v.r40))).toBeLessThan(1e-12);
      expect(rest.currents.pre).toBe(0);
      expect(rest.currents.attack).toBe(0);
      expect(rest.currents.release).toBe(0);
    }
  });

  test("exponential-rectifier CARD_ELEMENTS rest equals a hand solve", () => {
    for (const band of BANDS) {
      const v = handValues(band, baseline(band));
      const hand = handRest(band, "exponential-rectifier", baseline(band));
      // Premises: the PWL pair and integrator diodes are off at rest.
      expect(hand.d0).toBeLessThan(v.attackThreshold);
      expect(-hand.d0).toBeLessThan(v.releaseThreshold);
      expect(v.r36 * hand.iB).toBeLessThan(v.preThreshold);
      const rest = restOf(band, "exponential-rectifier", CARD_ELEMENTS);
      expectHand(rest, hand);
      expect(rest.currents.pre).toBe(0);
      expect(rest.currents.attack).toBe(0);
      expect(rest.currents.release).toBe(0);
    }
  });

  test("exponential-all CARD_ELEMENTS rest equals a hand solve", () => {
    for (const band of BANDS) {
      const hand = handRest(band, "exponential-all", baseline(band));
      const rest = restOf(band, "exponential-all", CARD_ELEMENTS);
      expectHand(rest, hand);
      // The pair is in parallel with Rn36, so its drop is below Rn36·I_B0 and it carries the rest.
      const v = handValues(band, baseline(band));
      expect(hand.preV).toBeLessThan(v.r36 * hand.iB);
      expect(Math.abs(rest.currents.pre - diodePair("1N914", "1N914").current(hand.preV))).toBeLessThan(1e-15);
      // The integrator diodes carry their own laws at d₀ (attack) and −d₀ (release).
      const attack = diodePair("1N914", "SFD108").current(hand.d0);
      const release = singleDiode("1N914").current(-hand.d0);
      expect(attack).toBeGreaterThan(0);
      expect(release).toBeLessThan(0);
      expect(Math.abs(rest.currents.attack - attack)).toBeLessThanOrEqual(1e-18 + 1e-9 * Math.abs(attack));
      expect(Math.abs(rest.currents.release - release)).toBeLessThanOrEqual(1e-18 + 1e-9 * Math.abs(release));
    }
 }, 60_000);

  test("the single-source PWL rest is restLevel's rest, and its source carries Rn35's current and Qn09's base current", () => {
    for (const band of BANDS) {
      if (!isBand(band)) throw new Error(`test: band ${band}`);
      const v = handValues(band, baseline(band));
      const want = rectifierRest(band, 1e-4).restCathodeV + restLevel(detectorCircuit(band, baseline(band)));
      for (const downstream of ["none", "elements"] as const) {
        const rest = restOf(band, "pwl", topo("single-source", downstream));
        const p = num(rest.volts.tp67, "tp67");
        if (downstream === "none") expect(Math.abs(p - want)).toBeLessThan(1e-12);
        // KCL at tp67 at rest: Cn10 blocks DC, so the pre-integrator carries only I_B0 (0 under "none").
        const iB0 = downstream === "none" ? 0 : num(rest.iB0, "iB0");
        expect(rest.currents.rectifier1).toBeGreaterThan(0);
        expect(Math.abs(rest.currents.rectifier1 - ((p - v.rail32) / v.r35 + iB0))).toBeLessThan(1e-15);
        expect(rest.currents.rectifier2).toBe(0);
        expect(rest.volts.anode1).toBeNull();
        expect(rest.volts.anode2).toBeNull();
        expect(rest.anodeDrops).toBeNull();
      }
    }
  });

  test("the rectifier-only rests are the base model's own: rectifierRest for PWL with the bias path, exponentialRectifier on ideal anodes", () => {
    for (const band of BANDS) {
      if (!isBand(band)) throw new Error(`test: band ${band}`);
      // rectifierRest takes both diodes on through Rn33 ∥ Rn34 and half the on-resistance: the
      // PWL bias-path circuit at rest with tp66 unloaded.
      const pwl = restOf(band, "pwl", topo("two-diodes-bias-path", "none"));
      expect(Math.abs(num(pwl.volts.tp67, "tp67") - rectifierRest(band, 1e-4).restCathodeV)).toBeLessThan(1e-12);
      // exponentialRectifier solves 2·I(3.8 − p) = (p − 3.2)/Rn35, the two diodes on ideal anodes.
      for (const law of ["exponential-rectifier", "exponential-all"] as const) {
        const exp = restOf(band, law, topo("two-diodes", "none"));
        expect(Math.abs(num(exp.volts.tp67, "tp67") - exponentialRectifier(band).restCathodeV)).toBeLessThan(1e-12);
      }
    }
  });

  test("under an exponential law configurations 1 and 2 give the same rest within 1e-12 V", () => {
    for (const band of BANDS) {
      for (const law of ["exponential-rectifier", "exponential-all"] as const) {
        for (const downstream of ["none", "elements"] as const) {
          const one = restOf(band, law, topo("single-source", downstream));
          const two = restOf(band, law, topo("two-diodes", downstream));
          for (const node of ["tp67", "tp66", "tp65", "line"] as const) {
            const a = one.volts[node];
            const b = two.volts[node];
            if (a === null || b === null) {
              expect(a).toBe(b);
              continue;
            }
            expect(Math.abs(a - b)).toBeLessThan(1e-12);
          }
        }
      }
    }
  });

  test("configuration 3's anodes sit at 3.8 V less Rn33 times their diode's rest current, both equal at zero drive", () => {
    const rail = cardValue("rail_3v8");
    for (const band of BANDS) {
      const r33 = cardValue(`R${band}33`);
      const r34 = cardValue(`R${band}34`);
      for (const law of LAWS) {
        for (const downstream of ["none", "elements"] as const) {
          const rest = restOf(band, law, topo("two-diodes-bias-path", downstream));
          const a1 = num(rest.volts.anode1, "anode1");
          const a2 = num(rest.volts.anode2, "anode2");
          expect(rest.currents.rectifier1).toBeGreaterThan(0);
          expect(Math.abs(a1 - (rail - r34 * rest.currents.rectifier1))).toBeLessThan(1e-12);
          expect(Math.abs(a2 - (rail - r33 * rest.currents.rectifier2))).toBeLessThan(1e-12);
          // The two anodes are equal only for a symmetric pair.
          expect(r33).toBe(r34);
          expect(Math.abs(a1 - a2)).toBeLessThan(1e-12);
          if (rest.anodeDrops === null) throw new Error("test: no anode drops under the bias path");
          expect(Math.abs(rest.anodeDrops.anode1 - (rail - a1))).toBeLessThan(1e-12);
          expect(Math.abs(rest.anodeDrops.anode2 - (rail - a2))).toBeLessThan(1e-12);
        }
      }
    }
  });

  test('with downstream "none", tp66 equals tp67 and there is no Qn09 rest', () => {
    for (const band of BANDS) {
      for (const law of LAWS) {
        for (const rectifier of ["single-source", "two-diodes", "two-diodes-bias-path"] as const) {
          const rest = restOf(band, law, topo(rectifier, "none"));
          expect(Math.abs(rest.volts.tp66 - num(rest.volts.tp67, "tp67"))).toBeLessThan(1e-12);
          expect(rest.volts.tp65).toBeNull();
          expect(rest.volts.line).toBeNull();
          expect(rest.d0).toBeNull();
          expect(rest.iE0).toBeNull();
          expect(rest.iB0).toBeNull();
          expect(rest.vbe0).toBeNull();
          expect(rest.currents.attack).toBe(0);
          expect(rest.currents.release).toBe(0);
          expect(rest.currents.leak).toBe(0);
        }
      }
    }
  });

  test('drive "tp66" takes its tp66 from the CARD_ELEMENTS rest, and reproduces that rest downstream', () => {
    const tp66Topology: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" };
    for (const band of BANDS) {
      for (const law of LAWS) {
        const card = restOf(band, law, CARD_ELEMENTS);
        const rest = restOf(band, law, tp66Topology);
        expect(rest.volts.tp66).toBe(card.volts.tp66);
        expect(rest.volts.tp67).toBeNull();
        expect(rest.anodeDrops).toBeNull();
        expect(rest.currents.rectifier1).toBe(0);
        expect(rest.currents.rectifier2).toBe(0);
        expect(rest.currents.pre).toBe(0);
        for (const k of ["tp65", "line"] as const) expect(Math.abs(num(rest.volts[k], k) - num(card.volts[k], k))).toBeLessThan(1e-12);
        expect(Math.abs(num(rest.iE0, "iE0") - num(card.iE0, "iE0"))).toBeLessThan(1e-15);
      }
    }
  });

  test("tp66RestVolts is required for drive \"tp66\" and refused otherwise", () => {
    const b = baseline(2);
    const splitter = elementsCircuit(2, "pwl", CARD_ELEMENTS, b);
    const tp66 = elementsCircuit(2, "pwl", { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" }, b);
    expect(() => detectorRest(splitter, 3.3)).toThrow(/tp66RestVolts/);
    expect(() => detectorRest(tp66, null)).toThrow(/tp66RestVolts/);
    expect(() => detectorRest(tp66, NaN)).toThrow(/tp66RestVolts/);
  });
});

// The elements solve's residual limits: 1e-12 A and 1e-12 V plus the rounding floor of each sum
// (detector-elements-system.ts, solutionResidualsInto; the elements plan, Task 7 review). A
// +10 dBV direct drive, which put Cn10's identity at 1.007e-12 V with the nodes at 6-17 V and
// threw under the absolute 1e-12 V limit alone, now runs; a perturbed solution still fails.
import { describe, expect, test } from "bun:test";
import { createCompressor } from "@/compressor-sim";
import { CARD_ELEMENTS } from "@/detector-elements-circuit";
import { elementsRestState, elementsStep, type ElementsResult, type ElementsState } from "@/detector-elements-step";
import { CAPACITORS, ELEMENTS_NODES, baseOf, layoutFor, solutionResidualsInto, workspaceFor, type Mode } from "@/detector-elements-system";
import { DETECTOR_VARIANTS } from "@/detector-variants";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { testSineVolts } from "@/settled-run";
import { H, LAWS } from "./detector-elements-helpers";
import { bench, run, sine1k } from "./detector-elements-step-helpers";

const FS = 48000;

describe("the elements solve's residual limits", () => {
  test("a +10 dBV 1 kHz burst into band 2 (exponential-all with elements) runs, and some of its trials have a residual above the old absolute limits", () => {
    const variant = DETECTOR_VARIANTS.find((v) => v.id === "exponential-all-with-elements");
    if (variant === undefined) throw new Error("no exponential-all-with-elements variant");
    const burst = Math.round(0.05 * FS);
    const n = burst + Math.round(0.2 * FS);
    const x = testSineVolts(10, 1000, FS, 0, burst);
    // The compressor's trial and accept sequence, recorded through the test-only observer.
    const events: number[] = [];
    const comp = createCompressor(lawFor(loadGainLaws(), 2), FS, variant.options, {
      trial: (d) => events.push(d),
      elements: () => events.push(NaN),
    });
    for (let i = 0; i < n; i++) comp.step(i < burst ? (x[i] ?? NaN) : 0);
    expect(events.filter(Number.isNaN).length).toBe(n);
    // The same sequence replayed through elementsStep: every trial's residuals, rejected trials included.
    const b = bench("exponential-all", CARD_ELEMENTS, 2);
    let state = elementsRestState(b.rest);
    let last: ElementsResult | null = null;
    let aboveOld = 0;
    for (const e of events) {
      if (Number.isNaN(e)) {
        if (last === null) throw new Error("accept before a trial");
        state = last.next;
        continue;
      }
      last = elementsStep(b.c, b.rest, state, { node: "splitter", a: e }, 1 / FS);
      const all = [...Object.values(last.kclResidualsA).map((v) => (v ?? NaN) / 1e-12), ...Object.values(last.capacitorResidualsV).map((v) => (v ?? NaN) / 1e-12)];
      if (all.some((v) => Math.abs(v) >= 1)) aboveOld++;
    }
    expect(aboveOld).toBeGreaterThan(0);
  }, 300_000);

  test("an accepted solution is within every limit, and the same solution perturbed by 1 µV at tp65 or the line is not", () => {
    for (const law of LAWS) {
      const b = bench(law, CARD_ELEMENTS);
      const layout = layoutFor(b.c);
      const ws = workspaceFor(layout);
      const last: { from: ElementsState | null; x: Float64Array | null } = { from: null, x: null };
      const from = run(b, 480, sine1k(1), (_n, r, s) => {
        last.from = s;
        last.x = r.next.start.x;
      });
      expect(from.start.x).toBe(last.x ?? new Float64Array(0));
      const state = last.from;
      const x = last.x;
      if (state === null || x === null || state.c06 === null || state.c08 === null || state.c09 === null) throw new Error("no step recorded");
      const mode: Mode = {
        kind: "step",
        c08: { k: H / (2 * b.c.c08), v: state.c08.v, i: state.c08.i },
        c09: { k: H / (2 * b.c.c09), v: state.c09.v, i: state.c09.i },
        c10: { k: H / (2 * b.c.c10), v: state.c10.v, i: state.c10.i },
        c06: { k: H / (2 * b.c.c06), v: state.c06.v, i: state.c06.i },
      };
      expect(baseOf(mode.c10)).toBeGreaterThan(0);
      const a = Math.sin(2 * Math.PI * 1000 * 480 * H);
      // The accepted solution of sample 480, re-checked from the state it stepped from.
      expect(elementsStep(b.c, b.rest, state, { node: "splitter", a }, H).next.start.x).toEqual(x);
      const within = (y: Float64Array): boolean => {
        solutionResidualsInto(ws, b.c, layout, mode, { node: "splitter", a }, y);
        const kclOk = ELEMENTS_NODES.every((_, k) => Number.isNaN(ws.kcl[k] ?? NaN) || Math.abs(ws.kcl[k] ?? NaN) < (ws.kclLimit[k] ?? NaN));
        const capOk = CAPACITORS.every((_, k) => Number.isNaN(ws.cap[k] ?? NaN) || Math.abs(ws.cap[k] ?? NaN) < (ws.capLimit[k] ?? NaN));
        return kclOk && capOk;
      };
      expect(within(x)).toBe(true);
      for (const nodeIndex of [layout.node.tp65, layout.node.line]) {
        if (nodeIndex === null) throw new Error("no node");
        const y = Float64Array.from(x);
        y[nodeIndex] = (y[nodeIndex] ?? NaN) + 1e-6;
        expect(within(y)).toBe(false);
      }
      // The limits stay of the order of the absolute parts here (nodes of a few volts).
      for (const v of ws.kclLimit) if (!Number.isNaN(v)) expect(v).toBeLessThan(2e-12);
      for (const v of ws.capLimit) if (!Number.isNaN(v)) expect(v).toBeLessThan(2e-12);
    }
  });
});

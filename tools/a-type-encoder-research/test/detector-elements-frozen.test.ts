// The detector elements' solve against its frozen copy at 90071a4 (test/frozen), side by side on
// the running machine: every law and topology, a 1 V sine and a 5 V burst followed by silence,
// each solved sample by sample by both. Implementation-only changes to the solve keep every
// solution bit-identical: the same floating-point operations in the same order.
import { describe, expect, test } from "bun:test";
import { spawnSync } from "node:child_process";
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { elementsCircuit, type ElementsCircuit } from "@/detector-elements-circuit";
import { ELEMENTS_MAX_ITERATIONS, reverseLimitCounts, solveElements } from "@/detector-elements-solve";
import { layoutFor, type Drive, type Layout } from "@/detector-elements-system";
import { solveElements as frozenSolveElements } from "./frozen/detector-elements-solve-90071a4";
import type { Mode as FrozenMode } from "./frozen/detector-elements-system-90071a4";
import { H, LAWS, TOPOLOGIES, advanceCaps, baseline, capsAtRest, railStart, stepMode, type CapState } from "./detector-elements-helpers";

const BAND = 2;
const FREEZE = "90071a4";

function bodyAfterImports(text: string): string {
  const lines = text.split("\n");
  let last = -1;
  lines.forEach((l, i) => {
    if (l.startsWith("import ") || l.startsWith("} from ")) last = i;
  });
  return lines.slice(last + 1).join("\n");
}

function frozenMode(c: ElementsCircuit, s: CapState): FrozenMode {
  const comp = (st: { v: number; i: number }, cap: number): { k: number; base: number } => {
    const k = H / (2 * cap);
    return { k, base: st.v + k * st.i };
  };
  return {
    kind: "step",
    c09: s.c09 === null ? null : comp(s.c09, c.c09),
    c08: s.c08 === null ? null : comp(s.c08, c.c08),
    c10: comp(s.c10, c.c10),
    c06: s.c06 === null ? null : comp(s.c06, c.c06),
  };
}

/** The drive at sample n: a 1 V sine, or 5 V for 10 ms then silence; under drive tp66, tp66 about its rest. */
function driveAt(c: ElementsCircuit, form: "sine" | "burst", n: number, tp66Rest: number): Drive {
  const s = Math.sin(2 * Math.PI * 1000 * n * H);
  const peak = form === "sine" ? 1 : n <= 480 ? 5 : 0;
  if (c.topology.drive === "splitter") return { node: "splitter", a: peak * s };
  return { node: "tp66", volts: tp66Rest + (form === "sine" ? 0.2 * s : n <= 480 ? -1 * (n / 480) : -1) };
}

function sideBySide(c: ElementsCircuit, layout: Layout, form: "sine" | "burst", samples: number): number {
  const tp66Rest = 3.3;
  const d0: Drive = c.topology.drive === "splitter" ? { node: "splitter", a: 0 } : { node: "tp66", volts: tp66Rest };
  const x0 = railStart(c, layout, d0);
  const rest = solveElements(c, { kind: "rest" }, d0, { x: x0, region: 0 }, "current rest", ELEMENTS_MAX_ITERATIONS);
  const frozenRest = frozenSolveElements(c, { kind: "rest" }, d0, { x: x0, region: 0 }, "frozen rest", ELEMENTS_MAX_ITERATIONS);
  expect(Array.from(rest.x)).toEqual(Array.from(frozenRest.x));
  let caps = capsAtRest(layout, rest.x);
  let start = { x: rest.x, region: rest.region };
  let frozenCaps = caps;
  let frozenStart = { x: frozenRest.x, region: frozenRest.region };
  let worst = 0;
  for (let n = 1; n <= samples; n++) {
    const drive = driveAt(c, form, n, tp66Rest);
    const mode = stepMode(c, caps, H);
    const s = solveElements(c, mode, drive, start, `current ${form} ${n}`, ELEMENTS_MAX_ITERATIONS);
    const fmode = frozenMode(c, frozenCaps);
    const f = frozenSolveElements(c, fmode, drive, frozenStart, `frozen ${form} ${n}`, ELEMENTS_MAX_ITERATIONS);
    expect(s.region).toBe(f.region);
    for (let i = 0; i < s.x.length; i++) worst = Math.max(worst, Math.abs((s.x[i] ?? NaN) - (f.x[i] ?? NaN)));
    caps = advanceCaps(c, layout, mode, drive, s.x);
    frozenCaps = advanceCaps(c, layout, mode, drive, f.x);
    start = { x: s.x, region: s.region };
    frozenStart = { x: f.x, region: f.region };
  }
  return worst;
}

describe("the detector elements' solve against its frozen copy", () => {
  test(`the frozen copies are verbatim below their imports (git show ${FREEZE})`, () => {
    for (const name of ["detector-elements-system", "detector-elements-solve"]) {
      const git = spawnSync("git", ["show", `${FREEZE}:tools/a-type-encoder-research/src/${name}.ts`], { encoding: "utf8", cwd: import.meta.dir });
      expect(git.status).toBe(0);
      const frozen = readFileSync(join(import.meta.dir, "frozen", `${name}-${FREEZE}.ts`), "utf8");
      expect(bodyAfterImports(frozen)).toBe(bodyAfterImports(git.stdout));
    }
  });

  for (const law of LAWS) {
    test(`${law}: every topology's sine and burst solutions are bit-identical`, () => {
      for (const topology of TOPOLOGIES) {
        const c = elementsCircuit(BAND, law, topology, baseline(BAND));
        const layout = layoutFor(c);
        for (const form of ["sine", "burst"] as const) expect(sideBySide(c, layout, form, 960)).toBe(0);
        // Bit-identity with the frozen plain-pnjlim solve holds because the reverse junction
        // limit never fires in a Newton whose region is accepted (it does fire in rejected ones).
        expect(reverseLimitCounts(c).accepted).toBe(0);
      }
    }, 60000);
  }
});

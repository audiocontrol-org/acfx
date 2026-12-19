// Sensitivity only: not scored, not adopted, not used to tune. Each detector elements branch's
// current at a solution's node voltages, on the branch's own law (branchLawCurrent), for the rest
// solve (detector-rest.ts) and the elements step (detector-elements-step.ts).
//
// rectifier1 is Dn03's (anode 1: its own node under the bias path, the ideal source 3.8 V + a in
// configuration 2) and rectifier2 Dn02's (anode 2, or 3.8 V − a); under the single source its one
// branch is rectifier1, at restCathodeV + |a| behind r02. pre is the Dn04-Dn05 pair alone (not
// Rn36); attack is Dn06-Dn07 at tp65 − line, release Dn08 at line − tp65, leak the line over
// leakOhm. An absent branch's current is 0: the rectifier and pre-integrator under drive "tp66";
// the attack, release and leak under downstream "none"; rectifier2 under the single source.
//
// Omitted: as detector-elements-circuit.ts states.
import type { ElementsCircuit } from "@/detector-elements-circuit";
import { pwlLawCurrent } from "@/detector-elements-branch";
import { branchLawCurrent, type Drive, type Layout } from "@/detector-elements-system";

export interface ElementsCurrents {
  rectifier1: number;
  rectifier2: number;
  pre: number;
  attack: number;
  release: number;
  leak: number;
}

function at(x: Float64Array, i: number | null): number | null {
  if (i === null) return null;
  const v = x[i];
  if (v === undefined) throw new Error(`detector elements: no unknown ${i}`);
  return v;
}

/** Each branch's current at the solution x (absolute volts) under this drive (header). */
export function elementsCurrents(c: ElementsCircuit, layout: Layout, drive: Drive, x: Float64Array): ElementsCurrents {
  const { node } = layout;
  const out: ElementsCurrents = { rectifier1: 0, rectifier2: 0, pre: 0, attack: 0, release: 0, leak: 0 };
  if (drive.node === "splitter") {
    const p = at(x, node.tp67);
    const q = at(x, node.tp66);
    if (p === null || q === null) throw new Error(`detector elements: a splitter-driven circuit without tp67 and tp66 (band ${c.band}, law ${c.law})`);
    const a = drive.a;
    if (c.topology.rectifier === "single-source") {
      out.rectifier1 = pwlLawCurrent(0, c.singleSource.r02, c.singleSource.restCathodeV + Math.abs(a) - p);
    } else {
      const v1 = at(x, node.anode1) ?? c.rail38 + a;
      const v2 = at(x, node.anode2) ?? c.rail38 - a;
      out.rectifier1 = branchLawCurrent(c.rectifierDiode, v1 - p);
      out.rectifier2 = branchLawCurrent(c.rectifierDiode, v2 - p);
    }
    out.pre = branchLawCurrent(c.pre, p - q);
  }
  const t = at(x, node.tp65);
  const l = at(x, node.line);
  if (t !== null && l !== null) {
    out.attack = branchLawCurrent(c.attack, t - l);
    out.release = branchLawCurrent(c.release, l - t);
    out.leak = l / c.leakOhm;
  }
  return out;
}

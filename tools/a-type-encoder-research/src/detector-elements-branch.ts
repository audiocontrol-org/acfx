// Sensitivity only: not scored, not adopted, not used to tune. A detector elements branch's
// current at its branch voltage, on the branch's own law (detector-elements-circuit.ts's
// BranchLaw), with no region: the function the elements' KCL check (detector-elements-system.ts,
// solutionResiduals) and the counterpart-law tests evaluate. Omitted: as
// detector-elements-circuit.ts states.
import type { BranchLaw } from "@/detector-elements-circuit";
import { THERMAL_VOLTAGE, diodeConductance, diodeCurrent, type DiodeModel } from "@/diode";
import { solveIncreasing, type Point } from "@/junction-newton";

/**
 * A branch's current at branch voltage v: PWL max(0, (v − threshold)/on-resistance); one
 * junction's law (no RS); or a string of junctions, each with its RS, solved for the common
 * current (rtsafe in one junction voltage).
 */
export function branchLawCurrent(law: BranchLaw, v: number): number {
  if (!Number.isFinite(v)) throw new Error(`branch law (${law.kind}): non-finite voltage ${v}`);
  if (law.kind === "pwl") return Math.max(0, (v - law.thresholdV) / law.onOhm);
  if (law.kind === "junction") return diodeCurrent(law.model, v);
  return seriesCurrent(law.models, v);
}

/**
 * The common current of junctions in series, each with its RS, at voltage v. At most one junction
 * may carry a recombination term (ISR); it is the reference (else the first junction). The
 * string is solved in the reference's junction voltage u, of which the current I_ref(u) is
 * explicit and every other junction's voltage is closed form (n·V_T·log1p(i/IS)):
 * F(u) = u + Σ others + RS·I_ref(u) − v rises with u, and lies in [0, v] for v > 0 and [v, 0]
 * for v < 0. Where I_ref(u) is at or below another junction's −IS the string cannot carry it,
 * and F is −∞. rtsafe, to 1e-16 V in F.
 */
function seriesCurrent(models: readonly DiodeModel[], v: number): number {
  const withIsr = models.filter((m) => m.isr > 0);
  if (models.length === 0 || withIsr.length > 1) throw new Error(`branch law: a string of ${models.length} junctions, ${withIsr.length} with ISR, is not modelled`);
  if (v === 0) return 0;
  const ref = withIsr[0] ?? models[0];
  if (ref === undefined) throw new Error(`branch law: a string with no junctions`);
  const others = models.filter((m) => m !== ref);
  const floor = Math.min(Infinity, ...others.map((m) => m.is));
  const rs = models.reduce((s, m) => s + m.rs, 0);
  const vt = THERMAL_VOLTAGE;
  const f = (u: number): Point => {
    const i = diodeCurrent(ref, u);
    if (!(i > -floor)) return { v: -Infinity, d: Infinity };
    const g = diodeConductance(ref, u);
    let sum = u + rs * i - v;
    let slope = rs;
    for (const m of others) {
      sum += m.n * vt * Math.log1p(i / m.is);
      slope += (m.n * vt) / (m.is + i);
    }
    const d = 1 + slope * g;
    return { v: sum, d, scale: d };
  };
  const lo = Math.min(0, v);
  const hi = Math.max(0, v);
  return diodeCurrent(ref, solveIncreasing(f, lo, hi, 0.5 * (lo + hi), 1e-16, 0, `branch law: string current at ${v} V`));
}

// Sensitivity only: not scored, not adopted, not used to tune. A detector elements branch's
// current at its branch voltage, on the branch's own law (detector-elements-circuit.ts's
// BranchLaw), with no region: the function the elements' KCL check (detector-elements-system.ts,
// solutionResiduals) and the counterpart-law tests evaluate. Omitted: as
// detector-elements-circuit.ts states.
import type { BranchLaw } from "@/detector-elements-circuit";
import { THERMAL_VOLTAGE, diodeConductance, diodeCurrent, type DiodeModel } from "@/diode";

/** A PWL branch's own law: max(0, (v − threshold)/on-resistance). */
export function pwlLawCurrent(thresholdV: number, onOhm: number, v: number): number {
  return Math.max(0, (v - thresholdV) / onOhm);
}

/**
 * A branch's current at branch voltage v: PWL max(0, (v − threshold)/on-resistance); one
 * junction's law (no RS); or a string of junctions, each with its RS, solved for the common
 * current (rtsafe in one junction voltage). No allocation after a string's first call.
 */
export function branchLawCurrent(law: BranchLaw, v: number): number {
  if (!Number.isFinite(v)) throw new Error(`branch law (${law.kind}): non-finite voltage ${v}`);
  if (law.kind === "pwl") return pwlLawCurrent(law.thresholdV, law.onOhm, v);
  if (law.kind === "junction") return diodeCurrent(law.model, v);
  return seriesCurrent(stringOf(law.models), v);
}

/** A string's reference junction, the others, the lowest −IS the others can carry, and the summed RS. */
interface StringLaw {
  ref: DiodeModel;
  others: readonly DiodeModel[];
  floor: number;
  rs: number;
}

const strings = new WeakMap<readonly DiodeModel[], StringLaw>();

function stringOf(models: readonly DiodeModel[]): StringLaw {
  const known = strings.get(models);
  if (known !== undefined) return known;
  const withIsr = models.filter((m) => m.isr > 0);
  if (models.length === 0 || withIsr.length > 1) throw new Error(`branch law: a string of ${models.length} junctions, ${withIsr.length} with ISR, is not modelled`);
  const ref = withIsr[0] ?? models[0];
  if (ref === undefined) throw new Error(`branch law: a string with no junctions`);
  const others = models.filter((m) => m !== ref);
  const st = { ref, others, floor: Math.min(Infinity, ...others.map((m) => m.is)), rs: models.reduce((sum, m) => sum + m.rs, 0) };
  strings.set(models, st);
  return st;
}

/**
 * The common current of junctions in series, each with its RS, at voltage v. At most one junction
 * may carry a recombination term (ISR); it is the reference (else the first junction). The
 * string is solved in the reference's junction voltage u, of which the current I_ref(u) is
 * explicit and every other junction's voltage is closed form (n·V_T·log1p(i/IS)):
 * F(u) = u + Σ others + RS·I_ref(u) − v rises with u, and lies in [0, v] for v > 0 and [v, 0]
 * for v < 0. Where I_ref(u) is at or below another junction's −IS the string cannot carry it,
 * and F is −∞. Newton safeguarded by the bracket (rtsafe, as junction-newton.ts's
 * solveIncreasing), to 1e-16 V in F, written out here so that it allocates nothing.
 */
function seriesCurrent(st: StringLaw, v: number): number {
  if (v === 0) return 0;
  const { ref, others, floor, rs } = st;
  const vt = THERMAL_VOLTAGE;
  let lo = Math.min(0, v);
  let hi = Math.max(0, v);
  let u = 0.5 * (lo + hi);
  let dxOld = hi - lo;
  let dx = dxOld;
  for (let it = 0; it < 500; it++) {
    const i = diodeCurrent(ref, u);
    let f = -Infinity;
    let d = Infinity;
    if (i > -floor) {
      let sum = u + rs * i - v;
      let slope = rs;
      for (let k = 0; k < others.length; k++) {
        const m = others[k];
        if (m === undefined) throw new Error(`branch law: no junction ${k}`);
        sum += m.n * vt * Math.log1p(i / m.is);
        slope += (m.n * vt) / (m.is + i);
      }
      f = sum;
      d = 1 + slope * diodeConductance(ref, u);
    }
    if (Number.isNaN(f)) throw new Error(`branch law: string current at ${v} V: NaN residual at ${u} V`);
    if (f === 0) return i;
    if (f < 0) lo = u;
    else hi = u;
    const newton = u - f / d;
    const usable = Number.isFinite(newton) && newton > lo && newton < hi && Math.abs(2 * f) <= Math.abs(dxOld * d);
    dxOld = dx;
    const next = usable ? newton : 0.5 * (lo + hi);
    if (next === lo || next === hi || next === u) return diodeCurrent(ref, u);
    dx = next - u;
    u = next;
    if (Math.abs(dx) * d < 1e-16) return diodeCurrent(ref, u);
  }
  throw new Error(`branch law: string current at ${v} V did not converge (bracket ${lo}..${hi} V)`);
}

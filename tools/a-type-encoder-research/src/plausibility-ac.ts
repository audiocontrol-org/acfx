// C1, C2 and C5 on the block model's small-signal analysis (smallSignal, linearised at the
// zero-signal bias), as each fixture defines its quantity (validation-method.md). These are in
// the analog domain, so the 44.1/48 kHz band-limit rule does not arise; the realisation's own
// error is bounded in filters.md.
import { abs, arg, div, sub, type Complex } from "@/analog";
import { smallSignal } from "@/block-sim";
import { BANDS_ON } from "@/c3-measure";
import { FIXTURE_DIR, loadFixture, type Fixture, type FixtureSeries } from "@/fixtures";
import { numbers, plusMinus, wrapDegrees, type CellCheck, type CurveCheck } from "@/plausibility-check";

const C1_CONFIGS: Readonly<Record<string, readonly boolean[]>> = {
  stock: BANDS_ON.stock,
  "studio-trick": BANDS_ON["studio-trick"],
  "direct-path": BANDS_ON["all-off"],
  "band-1": [true, false, false, false],
  "band-2": [false, true, false, false],
  "band-3": [false, false, true, false],
  "band-4": [false, false, false, true],
};

function configOf(variant: string): readonly boolean[] {
  const c = C1_CONFIGS[variant];
  if (c === undefined) throw new Error(`no block-model configuration for variant ${variant}`);
  return c;
}

const db = (z: Complex): number => 20 * Math.log10(abs(z));
const deg = (z: Complex): number => (arg(z) * 180) / Math.PI;

export function fixture(curve: string): Fixture {
  return loadFixture(`${FIXTURE_DIR}/${curve}.json`);
}

function cell(id: string, acfx: number, fixtureValue: number, tolerance: number | null, phase: boolean, note = ""): CellCheck {
  const e = acfx - fixtureValue;
  return { id, acfx, fixture: fixtureValue, error: phase ? wrapDegrees(e) : e, tolerance, aboveBandLimit: false, note };
}

function seriesOf(f: Fixture, variant: string): FixtureSeries {
  const s = f.series.find((x) => x.variant === variant);
  if (s === undefined) throw new Error(`${f.curve} has no ${variant} series`);
  return s;
}

/** C1: pin 4 / pin 10 magnitude (judged for stock, studio trick, direct path) and phase (reported). */
export function checkC1(): CurveCheck[] {
  const f = fixture("C1");
  const tol = plusMinus(f.tolerances.find((t) => t.unit === "dB"), "C1 magnitude");
  const judgedVariants = new Set(["stock", "studio-trick", "direct-path"]);
  const mag: CellCheck[] = [];
  const phase: CellCheck[] = [];
  for (const s of f.series) {
    const hz = numbers(s, "hz");
    const ac = smallSignal({ bandsOn: configOf(s.variant) }, hz).pin4;
    const m = numbers(s, "magnitudeDb");
    const p = numbers(s, "phaseDeg");
    hz.forEach((h, i) => {
      const z = ac[i];
      if (z === undefined) throw new Error("C1: missing small-signal point");
      const judged = judgedVariants.has(s.variant);
      mag.push(cell(`${s.variant} ${h.toFixed(1)} Hz`, db(z), m[i] ?? NaN, judged ? tol : null, false,
        judged ? "" : "internal correctness only; the fixture gives no tolerance for band-n series"));
      phase.push(cell(`${s.variant} ${h.toFixed(1)} Hz`, deg(z), p[i] ?? NaN, null, true, "no tolerance (fixture)"));
    });
  }
  return [
    { curve: "C1", quantity: "pin 4 / pin 10 magnitude", unit: "dB", cells: mag },
    { curve: "C1", quantity: "pin 4 / pin 10 phase (reported only)", unit: "deg", cells: phase },
  ];
}

/** C2: relDeg = arg(tp33 / pin 8), argNOverDDeg = arg(N / D) at pin 4; nOverTDb reported. */
export function checkC2(): CurveCheck[] {
  const f = fixture("C2");
  const stockTol = plusMinus(f.tolerances.find((t) => t.appliesTo.startsWith("stock")), "C2 stock");
  const studio = f.tolerances.find((t) => t.appliesTo.startsWith("studio trick"));
  const studioTol = plusMinus(studio, "C2 studio trick");
  if (studio === undefined || !studio.appliesTo.includes("251.785 Hz")) throw new Error("C2 studio-trick tolerance no longer starts at 251.785 Hz");
  const studioFromHz = 251.785;
  const rel: CellCheck[] = [];
  const nd: CellCheck[] = [];
  const nt: CellCheck[] = [];
  for (const variant of ["stock", "studio-trick"] as const) {
    const s = seriesOf(f, variant);
    const hz = numbers(s, "hz");
    const t = smallSignal({ bandsOn: configOf(variant) }, hz);
    const d = smallSignal({ bandsOn: BANDS_ON["all-off"] }, hz).pin4;
    const relF = numbers(s, "relDeg");
    const ndF = numbers(s, "argNOverDDeg");
    const ntF = numbers(s, "nOverTDb");
    hz.forEach((h, i) => {
      const t33 = t.tp33[i];
      const p8 = t.pin8[i];
      const p4 = t.pin4[i];
      const di = d[i];
      if (t33 === undefined || p8 === undefined || p4 === undefined || di === undefined) throw new Error("C2: missing point");
      const n = sub(p4, di);
      const tol = variant === "stock" ? stockTol : h >= studioFromHz - 1e-6 ? studioTol : null;
      const note = tol === null ? "no tolerance at or below 200 Hz (studio trick)" : "";
      const id = `${variant} ${h.toFixed(1)} Hz`;
      rel.push(cell(id, deg(div(t33, p8)), relF[i] ?? NaN, tol, true, note));
      nd.push(cell(id, deg(div(n, di)), ndF[i] ?? NaN, tol, true, note));
      nt.push(cell(id, 20 * Math.log10(abs(n) / abs(p4)), ntF[i] ?? NaN, null, false, "context, no tolerance"));
    });
  }
  return [
    { curve: "C2", quantity: "relDeg = arg(tp33 / pin 8)", unit: "deg", cells: rel },
    { curve: "C2", quantity: "argNOverDDeg = arg(N / D) at pin 4", unit: "deg", cells: nd },
    { curve: "C2", quantity: "nOverTDb (reported only)", unit: "dB", cells: nt },
  ];
}

/** C5: boost = |pin 4 of the variant| − |pin 4 all bands off|, dB. */
export function checkC5(): CurveCheck[] {
  const f = fixture("C5");
  const tol = plusMinus(f.tolerances[0], "C5");
  const cells: CellCheck[] = [];
  for (const variant of ["stock", "studio-trick"] as const) {
    const s = seriesOf(f, variant);
    const hz = numbers(s, "hz");
    const v = smallSignal({ bandsOn: configOf(variant) }, hz).pin4;
    const d = smallSignal({ bandsOn: BANDS_ON["all-off"] }, hz).pin4;
    const b = numbers(s, "boostDb");
    hz.forEach((h, i) => {
      const vi = v[i];
      const di = d[i];
      if (vi === undefined || di === undefined) throw new Error("C5: missing point");
      cells.push(cell(`${variant} ${h.toFixed(1)} Hz`, db(vi) - db(di), b[i] ?? NaN, tol, false));
    });
  }
  return [{ curve: "C5", quantity: "boost (variant − direct path), small signal", unit: "dB", cells }];
}

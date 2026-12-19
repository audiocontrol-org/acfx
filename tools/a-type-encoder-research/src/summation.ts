// The correction sum of the CAT22 block model: the common line at Q530's base.
//
// The four mixing resistors Rn09 run from the compressor outputs (taken as ideal voltage
// sources) to the common line. With a line admittance Y_L = G_L + jωC530, band n's weight is
// G_n / (sum of G_k over bands on + Y_L). The band-off rule removes Rn09, so the remaining
// weights rise. The output sum is in output-sum.ts, the stage between them in
// addition-stage.ts.
import { complex, div, type Complex } from "@/analog";
import { cardValue } from "@/card-values";

export type Band = 1 | 2 | 3 | 4;
export const BANDS: readonly Band[] = [1, 2, 3, 4];

export function mixingResistor(band: Band): number {
  return cardValue(`R${band}09`);
}

export function onConductance(bandsOn: readonly Band[]): number {
  return bandsOn.reduce((sum, b) => sum + 1 / mixingResistor(b), 0);
}

function requireOn(band: Band, bandsOn: readonly Band[]): void {
  if (!bandsOn.includes(band)) throw new Error(`band ${band} is off: it has no weight at the common line`);
}

/** Weight of band `band` at the common line, with the line loaded by a conductance only. */
export function correctionWeight(band: Band, bandsOn: readonly Band[], loadSiemens: number): number {
  requireOn(band, bandsOn);
  return 1 / mixingResistor(band) / (onConductance(bandsOn) + loadSiemens);
}

/** Complex weight of band `band` with Y_L = loadSiemens + jωC, at frequencyHz. */
export function correctionWeightAt(
  band: Band,
  bandsOn: readonly Band[],
  loadSiemens: number,
  capacitanceF: number,
  frequencyHz: number,
): Complex {
  requireOn(band, bandsOn);
  const y = complex(onConductance(bandsOn) + loadSiemens, 2 * Math.PI * frequencyHz * capacitanceF);
  return div(complex(1 / mixingResistor(band)), y);
}

/**
 * The load conductance G_L on the common line implied by a line/drive magnitude for one
 * band, every other band on the line held at 0 V, with C in parallel at frequencyHz
 * (C = 0 for a purely resistive load).
 */
export function impliedLineLoad(
  band: Band,
  bandsOn: readonly Band[],
  lineOverDrive: number,
  capacitanceF: number = 0,
  frequencyHz: number = 0,
): number {
  if (!(lineOverDrive > 0 && lineOverDrive < 1)) throw new Error(`line/drive ratio must lie in (0, 1): ${lineOverDrive}`);
  requireOn(band, bandsOn);
  const total = 1 / mixingResistor(band) / lineOverDrive;
  const wc = 2 * Math.PI * frequencyHz * capacitanceF;
  if (!(total > wc)) throw new Error(`no real conductance gives ratio ${lineOverDrive} with ωC ${wc}`);
  const gl = Math.sqrt(total * total - wc * wc) - onConductance(bandsOn);
  if (!(gl >= 0)) throw new Error(`implied line load is negative (${gl} S)`);
  return gl;
}

export function riseDb(before: number, after: number): number {
  return 20 * Math.log10(after / before);
}

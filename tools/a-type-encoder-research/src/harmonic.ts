// A numeric helper for the detector-stages comparison's ripple (plan decision 3, R3, operator
// 2026-12-14): the amplitude of one harmonic of a periodic window, by the DFT at that frequency.

/**
 * The peak amplitude of harmonic k of x, a window of whole fundamental cycles of pointsPerCycle
 * samples each: (2/N)·|Σ x[n]·e^(−j2πkn/pointsPerCycle)|. k is a whole number from 1 to below
 * pointsPerCycle/2 (Nyquist).
 */
export function harmonicAmplitude(x: Float64Array, k: number, pointsPerCycle: number): number {
  const n = x.length;
  if (!Number.isInteger(pointsPerCycle) || pointsPerCycle < 2 || n === 0 || n % pointsPerCycle !== 0) {
    throw new Error(`harmonicAmplitude: the window has ${n} samples; it must be whole cycles of ${pointsPerCycle} points`);
  }
  if (!Number.isInteger(k) || k < 1 || 2 * k >= pointsPerCycle) {
    throw new Error(`harmonicAmplitude: harmonic ${k} must be a whole number from 1 to below ${pointsPerCycle / 2} (Nyquist)`);
  }
  let re = 0;
  let im = 0;
  for (let i = 0; i < n; i++) {
    const v = x[i];
    if (v === undefined || !Number.isFinite(v)) throw new Error(`harmonicAmplitude: sample ${i} is not finite`);
    const phase = (2 * Math.PI * k * (i % pointsPerCycle)) / pointsPerCycle;
    re += v * Math.cos(phase);
    im -= v * Math.sin(phase);
  }
  return (2 / n) * Math.hypot(re, im);
}

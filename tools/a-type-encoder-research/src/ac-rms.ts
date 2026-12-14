// A numeric helper shared by the detector probes and the card side of the detector-stages
// comparison.

/** AC RMS about the mean, in two passes: the mean, then the mean squared deviation. */
export function acRms(x: Float64Array): number {
  let sum = 0;
  for (const v of x) sum += v;
  const mean = sum / x.length;
  let squares = 0;
  for (const v of x) squares += (v - mean) * (v - mean);
  return Math.sqrt(squares / x.length);
}

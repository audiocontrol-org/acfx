// Usage: bun scripts/oversampling-latency.ts
// Kaiser's length estimate for the linear-phase half-band filter of a 2x up/down resampler,
// N ≈ (A − 7.95) / (14.36 · Δf / fs2) + 1, at the doubled rate fs2: passband to 20 kHz,
// stopband from fs − 20 kHz (so images and aliases land above 20 kHz), A dB attenuation.
// The group delay per stage is (N − 1)/2 samples at fs2; up and down together give N − 1
// samples at fs2, or (N − 1)/2 samples at the base rate. An estimate, not a designed filter.
for (const fs of [44100, 48000]) {
  const fs2 = 2 * fs;
  const transition = fs - 20000 - 20000;
  for (const attenuationDb of [80, 100]) {
    const n = Math.ceil((attenuationDb - 7.95) / ((14.36 * transition) / fs2) + 1);
    const totalBase = (n - 1) / 2;
    console.log(
      `${fs} Hz: transition 20-${(fs - 20000) / 1000} kHz at ${fs2} Hz, ${attenuationDb} dB: ` +
        `N ≈ ${n}, round trip ${totalBase.toFixed(1)} samples at ${fs} Hz = ${((1000 * totalBase) / fs).toFixed(2)} ms`,
    );
  }
}

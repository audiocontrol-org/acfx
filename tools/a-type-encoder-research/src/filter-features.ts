// Poles and zeros of a digital filter as frequency features: each root r = |r|·e^{jθ} sits at
// f = θ·fs/(2π) with a -3 dB width of about |1 - |r||·fs/π Hz, and a sharpness
// Q = f / width. Used to scan finely enough around narrow features (band-limit.ts) and to
// reject designs with sharp features the analog model does not have (realisation.ts).
import { abs, type Complex } from "@/analog";
import type { DigitalFilter } from "@/digital";
import { roots } from "@/poly-roots";

export interface RootFeature {
  kind: "pole" | "zero";
  radius: number;
  frequencyHz: number;
  widthHz: number;
  q: number;
}

/** Roots in z of a polynomial in ascending z^-1, ignoring leading zero coefficients (pure delays). */
function zRoots(p: readonly number[]): Complex[] {
  const first = p.findIndex((c) => c !== 0);
  if (first === -1) throw new Error("zRoots: polynomial is identically zero");
  const trimmed = p.slice(first);
  return trimmed.length < 2 ? [] : roots(trimmed);
}

function feature(kind: "pole" | "zero", r: Complex, sampleRateHz: number): RootFeature {
  const radius = abs(r);
  const frequencyHz = (Math.abs(Math.atan2(r.im, r.re)) * sampleRateHz) / (2 * Math.PI);
  const widthHz = (Math.abs(1 - radius) * sampleRateHz) / Math.PI;
  return { kind, radius, frequencyHz, widthHz, q: widthHz === 0 ? Infinity : frequencyHz / widthHz };
}

export function rootFeatures(filter: DigitalFilter, sampleRateHz: number): RootFeature[] {
  return [
    ...zRoots(filter.a).map((r) => feature("pole", r, sampleRateHz)),
    ...zRoots(filter.b).map((r) => feature("zero", r, sampleRateHz)),
  ];
}

/**
 * In band (20 Hz-20 kHz), the sharpest pole or zero the selection accepts. The analog
 * blocks' sharpest in-band-relevant feature is the input low-pass pole pair, feature Q 1.21
 * (Sallen-Key Q 1.31); 5 is about four times that, so a sharper pole or zero in band is an
 * artefact of the optimiser (for example a notch beside a resonance at the radius bound),
 * not part of the card's response.
 */
export const MAX_IN_BAND_Q = 5;

/**
 * Above the band (20 kHz-Nyquist), the narrowest pole the selection accepts: 500 Hz, a
 * decay time constant 1/(π·width) of 0.64 ms or less. The optimiser uses broad poles there to
 * shape the phase near 20 kHz; a narrow one rings for long after a transient. Zeros above
 * the band do not ring and are not screened (the above-band gain is capped separately).
 */
export const MIN_ABOVE_BAND_POLE_WIDTH_HZ = 500;

/** Features the analog model cannot account for, by the two rules above. */
export function sharpFeatures(filter: DigitalFilter, sampleRateHz: number): RootFeature[] {
  return rootFeatures(filter, sampleRateHz).filter((f) => {
    if (f.frequencyHz < 20) return false;
    if (f.frequencyHz <= 20000) return f.q > MAX_IN_BAND_Q;
    return f.kind === "pole" && f.widthHz < MIN_ABOVE_BAND_POLE_WIDTH_HZ;
  });
}

/**
 * Extra frequencies around every root within [loHz, hiHz]: ±50 steps of a twentieth of the
 * root's width (at least 0.001 Hz), so a scan resolves the narrowest notch or peak.
 */
export function refinementFrequencies(filter: DigitalFilter, sampleRateHz: number, loHz: number, hiHz: number): number[] {
  const out: number[] = [];
  for (const f of rootFeatures(filter, sampleRateHz)) {
    if (f.frequencyHz < loHz || f.frequencyHz > hiHz) continue;
    const step = Math.max(f.widthHz / 20, 0.001);
    for (let k = -50; k <= 50; k++) {
      const x = f.frequencyHz + k * step;
      if (x >= loHz && x <= hiHz) out.push(x);
    }
  }
  return out;
}

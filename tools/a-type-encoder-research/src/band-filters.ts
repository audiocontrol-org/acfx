// Analog transfer functions of the CAT22 input low-pass and band filters, from card values.
// Every buffer (emitter follower, JFET follower, base-stopper resistor) is taken as an ideal
// unity-gain buffer with infinite input and zero output impedance. The 10 V rail is AC ground.
// The derivations are in docs/a-type-encoder/research/filters.md.
import { polyAdd, polyMul, polyScale, type TransferFunction } from "@/analog";
import { cardValue } from "@/card-values";

/**
 * Unity-gain Sallen-Key low-pass: R1 from the input to the junction, R2 from the junction to
 * the follower input, cFeedback from the junction to the output, cGround from the follower
 * input to ground. H = 1 / (1 + s·cGround·(R1+R2) + s^2·R1·R2·cFeedback·cGround).
 */
export function sallenKeyLowPass(r1: number, r2: number, cFeedback: number, cGround: number): TransferFunction {
  return { num: [1], den: [1, cGround * (r1 + r2), r1 * r2 * cFeedback * cGround] };
}

/**
 * Unity-gain Sallen-Key high-pass: cInput from the input to the junction, cOutput from the
 * junction to the follower input, rFeedback from the junction to the output, rGround from the
 * follower input to (AC) ground.
 * H = s^2·rF·rG·cI·cO / (1 + s·rF·(cI+cO) + s^2·rF·rG·cI·cO).
 */
export function sallenKeyHighPass(cInput: number, cOutput: number, rFeedback: number, rGround: number): TransferFunction {
  const k2 = rFeedback * rGround * cInput * cOutput;
  return { num: [0, 0, k2], den: [1, rFeedback * (cInput + cOutput), k2] };
}

/**
 * Passive two-section RC ladder into an ideal (unloading) buffer: r1 then c1 to ground,
 * r2 then c2 to ground. H = 1 / (1 + s(r1c1 + r2c2 + r1c2) + s^2·r1·c1·r2·c2).
 */
export function rcLadderLowPass(r1: number, c1: number, r2: number, c2: number): TransferFunction {
  return { num: [1], den: [1, r1 * c1 + r2 * c2 + r1 * c2, r1 * c1 * r2 * c2] };
}

export function cascade(a: TransferFunction, b: TransferFunction): TransferFunction {
  return { num: polyMul(a.num, b.num), den: polyMul(a.den, b.den) };
}

/**
 * Input low-pass, tp35 to tp34: the R506/C503, R507/C504 ladder, the follower Q502 (R508 its
 * base stopper, ideal), the Sallen-Key R510, R511, C505 (feedback), C506 (ground), and the
 * follower Q503 (R512 its base stopper, ideal).
 */
export function inputLowPass(): TransferFunction {
  const ladder = rcLadderLowPass(cardValue("R506"), cardValue("C503"), cardValue("R507"), cardValue("C504"));
  const sk = sallenKeyLowPass(cardValue("R510"), cardValue("R511"), cardValue("C505"), cardValue("C506"));
  return cascade(ladder, sk);
}

/** Band 1, tp33 to tp78: R180, R181, C180 (feedback), C181 (ground), JFET follower Q180/Q181, Q182. */
export function band1(): TransferFunction {
  return sallenKeyLowPass(cardValue("R180"), cardValue("R181"), cardValue("C180"), cardValue("C181"));
}

/** Band 3, tp33 to tp32: C380, C381, R382 (feedback), R380 (to 10 V), follower Q380, buffer Q381. */
export function band3(): TransferFunction {
  return sallenKeyHighPass(cardValue("C380"), cardValue("C381"), cardValue("R382"), cardValue("R380"));
}

/** Band 4, tp33 to tp14: C480, C481, R482 (feedback, Estimated), R480 (to 10 V), Q480, Q481. */
export function band4(): TransferFunction {
  return sallenKeyHighPass(cardValue("C480"), cardValue("C481"), cardValue("R482"), cardValue("R480"));
}

/**
 * Band 2 subtraction weights. The summing node (pin J) takes (v33 - vJ)/R280 from tp33 and
 * loses Q281's collector current vB/R282, where vB = (R287·v78 + R288·v32)/(R287 + R288) is
 * the R287/R288 mix through the follower Q282 and C281 (taken as a short). With no other
 * AC current into the node, vJ = v33 - (R280/R282)·vB.
 */
export function band2Weights(): { band1: number; band3: number } {
  const r280 = cardValue("R280");
  const r282 = cardValue("R282");
  const r287 = cardValue("R287");
  const r288 = cardValue("R288");
  const gain = r280 / r282;
  return { band1: (gain * r287) / (r287 + r288), band3: (gain * r288) / (r287 + r288) };
}

/** Band 2, tp33 to pin J / tp51: 1 - w1·H1 - w3·H3 over the common denominator D1·D3. */
export function band2(): TransferFunction {
  const w = band2Weights();
  const h1 = band1();
  const h3 = band3();
  const den = polyMul(h1.den, h3.den);
  const num = polyAdd(
    den,
    polyAdd(polyScale(polyMul(h1.num, h3.den), -w.band1), polyScale(polyMul(h3.num, h1.den), -w.band3)),
  );
  return { num, den };
}

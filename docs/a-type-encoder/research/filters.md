# Band filters: maths and realisation

This section covers the CAT22 input low-pass and the four band paths: the circuit of each block, its continuous-time transfer function and the assumptions behind it, the discrete realisation and why it was chosen, and the realisation's error at each sample rate.

Sources and provenance:

- Circuit topology comes from audio-circuits `docs/cat22/transcription.md`, "Input stages and band filters", at audio-circuits commit a53fdee. The part connections come from `circuits/cat22/sheet/io-and-filters.ts` at the same commit.
- Values are read through `cardValue` from `docs/a-type-encoder/research/data/card-values.json`, which was audited against that commit (Task 2).
- Results come from `tools/a-type-encoder-research/scripts/filters-report.ts`, written to [`data/filters-report.txt`](data/filters-report.txt).
- The feasibility bound comes from `scripts/realisation-feasibility.ts`, written to [`data/realisation-feasibility.txt`](data/realisation-feasibility.txt).
- Code is in `tools/a-type-encoder-research/src/`: `band-filters.ts`, `sos-design.ts`, `realisation.ts`, `band-limit.ts` and `feasibility.ts`.
- Each figure quoted here names the script that produced it. The commit is the one that adds this file.

No fixture (C1-C6) was used to derive or tune anything here. The whole-path check against C1/C2 is in Task 9.

## Common assumptions

- **Ideal buffers.** Every emitter follower, JFET follower and output buffer is taken as an ideal unity-gain buffer: infinite input impedance, zero output impedance, gain exactly 1. That covers Q502, Q503, Q180/Q181, Q182, Q380, Q381, Q480, Q481 and Q282. Base and gate stoppers (R508, R512, R182, R185, R381, R481, R383, R483) then carry no signal current and drop out.
- **Rails.** The 10 V rail (the return of R380 and R480) is AC ground.
- **Evidence classes.**
  - R482 (4.75K) is **Estimated**: it was printed "4 75K" across a fold. It sets band 4's corner and Q, so band 4's transfer function is Estimated through it.
  - R502 is **Estimated** at 22K, on the basis of ADC 441's print. It sits upstream of tp35, in the input amplifier's base network, so it does not enter any transfer function here. Its RF pole with C501 (about 268 kHz at 22K) belongs to the card-input-referred path. A model referred to pin 10 would need it, and would carry R502's Estimated class.
  - Every other value is Documented (printed). Transfer functions built from them are **Derived**.
- **Reference points.** The input low-pass is referred from tp35 to tp34. The filter driver (tp34 to tp33) is a unity-gain feedback pair and is taken as ideal. The band filters are referred to tp33.

## Blocks

### Input low-pass (tp35 to tp34)

**Circuit.** Two passive RC sections: R506 1K with C503 1500 pF to ground, then R507 6.65K with C504 220 pF to ground. These feed the follower Q502 through R508. A unity-gain Sallen-Key low-pass follows: R510 4.75K, then R511 4.22K, with C505 2700 pF from the R510/R511 junction to the output and C506 390 pF from the follower input to ground. The output follower is Q503, fed through R512, and drives tp34.

**Transfer function.**

- The ladder, unloaded by Q502, is

  H_L(s) = 1 / (1 + s(R506·C503 + R507·C504 + R506·C504) + s²·R506·C503·R507·C504).

  It has two real poles; its combined natural frequency is 107.4 kHz, with Q 0.465.
- The Sallen-Key stage is

  H_SK(s) = 1 / (1 + s·C506·(R510 + R511) + s²·R510·R511·C505·C506),

  with f0 = 34.6 kHz and Q = 1.31.
- The block is H = H_L·H_SK: fourth order, flat to within 0.001 dB at 20 Hz. It rises gently toward the Sallen-Key's peak above the audio band.

### Band 1 (tp33 to tp78)

**Circuit.** A unity-gain Sallen-Key low-pass: R180 301K from tp33 to the junction, then R181 274K to the follower input. C180 (0.01 µF, 2%) runs from the junction to the output, and C181 (4700 pF, 2%) from the follower input to ground. The follower is the JFET compound Q180/Q181 (through R182), then Q182 (through R185) to tp78.

**Transfer function.**

H_1(s) = 1 / (1 + s·C181·(R180 + R181) + s²·R180·R181·C180·C181)

This gives f0 = 80.84 Hz and Q = 0.7285. Because Q is above 1/√2, the response peaks slightly below f0. It reads **+0.0145 dB at 20 Hz**. The plan's test said "within 0.01 dB"; that was a plan error, and the controller ruled the limit to be 0.02 dB.

### Band 3 (tp33 to tp32) and band 4 (tp33 to tp14)

**Circuit.** Each is a unity-gain Sallen-Key high-pass:

- C380 then C381 (band 3, 6800 pF each, 1%), or C480 then C481 (band 4, 2200 pF each, 1%), in series from tp33.
- R380 11K (band 3) or R480 12K (band 4) from the follower input to the 10 V rail.
- R382 5.62K (band 3) or R482 4.75K (band 4, Estimated) from the capacitor junction to the follower's emitter.
- The follower Q380 or Q480 (through R381 or R481), then the buffer Q381 or Q481 (through R383 or R483) to the test point.

**Transfer function.** C_I is the input capacitor, C_O the output capacitor, R_F the feedback resistor and R_G the resistor to the rail:

H(s) = s²·R_F·R_G·C_I·C_O / (1 + s·R_F·(C_I + C_O) + s²·R_F·R_G·C_I·C_O)

ω0 = 1/√(R_F·R_G·C_I·C_O), and with equal capacitors Q = ½·√(R_G/R_F).

- Band 3: f0 = 2976.8 Hz, Q = 0.6995.
- Band 4: f0 = 9582.1 Hz, Q = 0.7947. Both are Estimated through R482.

### Band 2 (tp33 to pin J / tp51)

**Circuit.**

- R280 (2.21K, 1%) feeds the summing node (pin J, Q283's base) from tp33.
- Q281 draws current from the node through its collector, with R282 (1.07K, 1%) as its emitter resistor.
- Q281's base is driven by the follower Q282. Q282's base is the junction of R288 10K (from tp78, band 1's output) and R287 10K (from tp32, band 3's output), and C281 (10 µF) couples Q282's emitter to Q281's base.
- Q280 is a DC current source into the node. Q283 follows the node to tp51.

**Derivation.** Let v33, v78 and v32 be the AC voltages at the test points, and vJ the voltage at the node.

1. R287/R288 is a two-resistor mix into a high-impedance base: vB = (R287·v78 + R288·v32)/(R287 + R288).
2. Q282 is an ideal follower. C281 couples its emitter to Q281's base, which is biased by R284 (to Q280's base, AC-grounded by C280) and R285 (to ground). The coupling is a first-order high-pass, H_c(s) = sτ/(1 + sτ), with τ = C281·(R284 ∥ R285). Q281's base therefore sees H_c·vB.
3. Q281 is ideal (alpha 1, no emitter resistance re), so its emitter follows its base. Its collector current is H_c·vB/R282.
4. No other AC current enters the node: Q280 is an AC-ideal current source, and Q283 and the compressor input on pin J do not load it. Kirchhoff's current law at the node gives (v33 − vJ)/R280 = H_c·vB/R282.
5. Hence vJ = v33 − (R280/R282)·H_c·vB. With v78 = H_1·v33 and v32 = H_3·v33:

H_2(s) = 1 − H_c(s)·(w1·H_1(s) + w3·H_3(s)), where

w1 = (R280/R282)·R287/(R287 + R288) and w3 = (R280/R282)·R288/(R287 + R288).

With the card values, w1 = w3 = 1.03271, R284 ∥ R285 = 65.68K and C281 = 10 µF, so H_c's corner is 0.2423 Hz. Over the common denominator Dc·D1·D3, H_2 is fifth order.

**Why C281 matters.** Below band 1's corner, band 2 is the near-null difference 1 − 1.0327·H_1. A small phase rotation in the subtraction path therefore moves it noticeably, even though C281's corner is far below 20 Hz. Against a model with C281 taken as a short, including it changes band 2 by −0.30 dB and +0.54 deg at 20 Hz, −0.13 dB at 30 Hz and −0.04 dB at 50 Hz (figures in [`data/filters-report.txt`](data/filters-report.txt)). That is three times the 0.1 dB filter share at 20 Hz, so the model includes it.

The coupling also gives H_2 a pair of right-half-plane zeros at 3.6 Hz. The realisation keeps the 0.24 Hz pole as a fixed matched-Z factor (see Realisation).

**Assumptions specific to band 2.**

- **Q281's base input impedance**, about β·(R282 + re), lies in parallel with R284 ∥ R285 and raises the coupling corner. It is not a card value: the BC168's gain grade is not printed, so β is unknown. The model leaves it out. As an Estimated sensitivity, against the model:
  - β = 100 (107K in parallel) moves band 2 by about −0.19 dB at 20 Hz;
  - β = 400 moves it by about −0.05 dB.

  Exact figures are in the report. If Q281's operating point is derived later, this term belongs in the model.
- Q281 has alpha 1 and no re. See the open question below.
- C280 makes Q280's base, and so R284's top, an AC ground.
- The compressor input on pin J does not load the node.

> **Open question (for `open-questions.md`): band 2's subtraction weight.** With ideal transistors the weight is 1.0327, not 1. That leaves a floor of 1 − w = **−0.0327 (−29.7 dB, inverted)** above band 3, and likewise below band 1 down to the C281 corner. A complete subtraction would have no floor. An emitter resistance of about **35 ohm** in Q281 (about 0.74 mA of collector current) added to R282 would make the weight exactly 1. Whether that is the designers' intent, and what Q281's operating point actually gives, is not derived here. Task 9's whole-path check against C1/C2 is the first data that can show whether the floor is real. Until then H_2 uses the ideal weight, labelled Derived (ideal transistor).

## Error budget (proposal)

C2 allows ±3 deg of phase (stock configuration) and ±2 deg (studio trick); C1 allows ±0.5 dB. **Proposed:** the band filters take **1 deg and 0.1 dB**, from 20 Hz to 20 kHz. That is a third of C2's stock allowance and a fifth of C1's. This split is a proposal for the operator; it is not decided.

What is left of C1 for the realisation is smaller than that split suggests:

- Task 9's C1 check ([`plausibility.md`](plausibility.md)) was computed with `smallSignal`, in the analog domain. No digital realisation is in it.
- In that analog check the model already uses **0.357 dB of C1's 0.5 dB** at 20 kHz (studio trick). Only **0.143 dB** is left there for the realisation and any rendering error, not the four fifths the split would leave the other blocks.
- **No rendered C1** (the run P10 defines) has been made at any rate. So whether analog model plus realisation together meet C1 at 20 kHz is not yet shown.
- At 88.2/96 kHz the realisation's worst error is 0.038 dB, inside the 0.143 dB left. At 44.1/48 kHz it misses by up to 6.4 dB above the band limit (below).

For a single block, the realisation is also reported against a **conservative block allowance of ±2 deg and ±0.5 dB**. That is C2's studio-trick figure (stricter than the stock ±3 deg) and C1's whole figure, each given to one block. It is an upper bound on what one block could take, not a budget split.

Errors are measured as the complex ratio H_digital/H_analog: |20·log10|ratio|| in dB and |arg ratio| in degrees. They are checked on two grids:

- the 200-point log grid of the plan;
- a dense grid of 400 log-spaced plus 400 linearly spaced points.

The dense grid is needed because a 200-point log grid is about 700 Hz apart near 20 kHz. While the bound below was being built, a 128-tap FIR fitted to those 200 points alone matched them almost exactly yet was wrong between them. A check on the 200 points alone can be passed by a filter that is wrong between them.

## Realisation

**Requirement.** Zero added latency (dolby-a-encoder design §6.7; acfx design record §6, "Oversampling vs. latency"). The operator's decision of 2026-12-11 stands: zero latency, no oversampling (P7 is pending).

**Method** (`sos-design.ts`, `iir-optimise.ts`).

- Each block is realised as a cascade of second-order sections: the analog order's sections plus one or two more.
- The start is the matched-Z poles (z = e^{s/fs} for each analog pole) and the bilinear transform's zeros, with the gain matched at 1 kHz.
- Fixed factors are not optimised:
  - A high-pass keeps a double zero at z = 1, so its response near DC is exact in form.
  - An analog real pole below 1 Hz (band 2's C281 pole at 0.24 Hz) is realised by matched-Z and held fixed. Its radius (0.99997 at 44.1 kHz) lies outside the optimiser's radius bound.
- The sections are optimised by Levenberg-Marquardt against the analog response:
  - in band (10 Hz up to the fit top), on magnitude and phase scaled by the 0.1 dB / 1 deg budget;
  - from the fit top to 0.999 of Nyquist, on magnitude only, loosely (3 dB or 1 dB scale), so the response above the band stays near the analog one.
- Each section's denominator is parametrised so that both poles lie inside radius √0.9995 for every parameter value. Every design is stable by construction, and stability is checked again per section.

**Feature screen** (`filter-features.ts`). Each pole and zero r = |r|·e^{jθ} is a feature at f = θ·fs/2π, with width |1 − |r||·fs/π Hz and sharpness Q = f/width. A candidate is rejected if it has either of the following:

- **In band (20 Hz-20 kHz):** any pole or zero with Q above 5 that is also narrower than 500 Hz. The analog blocks' sharpest feature is the input low-pass pole pair (feature Q 1.21; Sallen-Key Q 1.31), and 5 is about four times that. A sharper, narrow in-band feature is an optimiser artefact, not the card's response. The case that prompted this was a deep notch next to a resonance on the radius bound with about 90 ms decay (width 4 Hz).
  - A root sharper than Q 5 but 500 Hz or wider is accepted. It decays within 0.64 ms, and the refined band-limit scan resolves it. Such roots occur only at 44.1 and 48 kHz, above the band limit, where a band-limited design shapes its response (listed under Results).
  - Why the width condition: with Q 5 alone, no design for band 4 at 44.1 kHz passed. Every candidate that kept the above-band gain within +10 dB had a broad in-band pair near 12-18 kHz with Q 9-16 and width 0.8-2 kHz. Width alone still rejects every artefact that prompted the screen: the radius-bound resonances (width about 4 Hz) and the near-unit-circle notches (width 14-180 Hz).
- **Above the band (20 kHz to Nyquist):** any pole narrower than 500 Hz, which is a decay time constant 1/(π·width) above 0.64 ms. The optimiser uses broad poles there to shape the phase near 20 kHz; narrow ones would ring after transients. Zeros above the band are not screened, since they do not ring, and the above-band gain is capped separately.

**Selection** (`realisation.ts`).

1. Full-band designs (fit top 20.5 kHz) are tried first: two extra sections, then one, each with both above-band weights. The first is chosen that meets the budget on the dense grid, keeps its gain above 20 kHz within +10 dB of the analog response, and passes the feature screen.
2. Otherwise, designs fitted to lower band tops (19 kHz down to 10 kHz in 1 kHz steps, with two and with one extra section, each with both above-band weights) are tried as well. Among those that pass the above-band cap and the feature screen, the one with the highest filter-share band limit is kept (ties go to the higher allowance limit).

**Band limits and worst-above errors** are measured on a scan grid refined around every pole and zero. The grid has points a twentieth of the root's width apart, so it is finer than the narrowest feature the filter has. A notch between grid points cannot be missed. On a known 0.14 Hz-wide notch, the earlier 1000-point log grid read 14.8 dB; the refined grid reads 40.0 dB.

**Why this method.**

- A plain bilinear transform warps frequency. Even at 96 kHz it misses the phase budget for band 4 by 6.4 deg; at 44.1 kHz it misses by 31 deg. Prewarping fixes only one frequency.
- Matched-Z alone gets the poles right but not the response near Nyquist.
- Matched-response biquads (for example Vicanek's) match magnitude well but still leave several degrees of phase error near Nyquist for a high-pass.
- Optimising directly against the analog complex response puts the error where the budget is measured. The extra sections absorb the warping, and a stable parametrisation keeps every candidate usable.
- At 88.2 and 96 kHz the result meets the budget with a large margin (below). At 44.1 and 48 kHz no stable causal filter can meet it, as the next section shows, so there the method maximises the band over which it holds.

## Why 44.1 and 48 kHz cannot meet the budget: the lower bound

`feasibility.ts` bounds what any stable, causal, non-oversampled filter can do; it does not depend on the optimiser.

**Candidates.** H = F·P/A, where:

- F is the fixed DC zeros (high-passes only);
- A is a fixed stable denominator (the bilinear one, which only speeds convergence);
- P is a causal FIR.

Every stable causal filter is the limit of such candidates as the FIR grows, because H·A/F is itself stable and causal.

**Fit.** Over the candidates, minimise E + μ·G, where:

- E is the in-band mean square of |H/T − 1| on the dense grid;
- G is the mean square of |H|/|T(20 kHz)| from 20 kHz to Nyquist.

This is linear least squares, so each μ gives the global optimum (E*, G*). Every candidate with above-band gain at most G* then has in-band error at least E*. The curves agree at 64 and 128 taps, so they have converged.

**Threshold.** The budget (0.1 dB and 1 deg at every point) implies |H/T − 1| ≤ 0.0209 at every point. An in-band RMS above 0.0209 therefore breaks it; an RMS below it is necessary but not sufficient.

Converged results ([`data/realisation-feasibility.txt`](data/realisation-feasibility.txt), 128 taps):

| block | rate | in-band RMS at above-band RMS gain |
| --- | --- | --- |
| band 4 | 44.1 kHz | 0.0294 at +41.7 dB; 0.0422 at +26.1 dB: **impossible** |
| input low-pass | 44.1 kHz | 0.0244 at +40.8 dB: **impossible** |
| band 2 | 44.1 kHz | 0.0193 at +38.9 dB; 0.0292 at +24.1 dB: needs about +35 dB above 20 kHz just for the necessary condition |
| band 1 / band 3 | 44.1 kHz | 0.0137 at +2.7 dB / 0.0191 at +5.0 dB: not ruled out by the bound |
| band 4 / input LP / band 2 | 48 kHz | 0.0169 at +20.7 dB / 0.0151 at +20.5 dB / 0.0118 at +18.6 dB: the necessary condition alone needs roughly +15 to +20 dB above 20 kHz |
| every block | 88.2, 96 kHz | 0.004 or less at about 0 dB |

The physical reason is the Hilbert relation. A causal filter's phase in band is fixed by its magnitude everywhere, including above the band. The analog filter has an unbounded frequency axis above 20 kHz; the digital filter has only 20 kHz to Nyquist (2.05 kHz at 44.1 kHz). To reproduce the analog phase near 20 kHz, that short stretch must carry a large magnitude excursion.

## Results

From [`data/filters-report.txt`](data/filters-report.txt) (`scripts/filters-report.ts`). Errors are worst-case over 20 Hz-20 kHz.

**88.2 and 96 kHz: the full band, within the filter budget.**

| block | 88.2 kHz, 200-pt grid | 88.2 kHz, dense grid | 96 kHz, 200-pt grid | 96 kHz, dense grid | peak |H|/|T| above 20 kHz (88.2 / 96) |
| --- | --- | --- | --- | --- | --- |
| input low-pass | 0.038 dB, 0.27 deg | 0.038 dB, 0.27 deg | 0.028 dB, 0.36 deg | 0.028 dB, 0.36 deg | 1.8 / 0.4 dB |
| band 1 | 0.008 dB, 0.18 deg | 0.008 dB, 0.18 deg | 0.006 dB, 0.13 deg | 0.006 dB, 0.13 deg | 1.2 / 1.1 dB |
| band 2 | 0.022 dB, 0.42 deg | 0.022 dB, 0.42 deg | 0.019 dB, 0.32 deg | 0.019 dB, 0.32 deg | 3.6 / 2.6 dB |
| band 3 | 0.006 dB, 0.10 deg | 0.006 dB, 0.11 deg | 0.005 dB, 0.07 deg | 0.005 dB, 0.07 deg | 0.8 / 0.7 dB |
| band 4 | 0.029 dB, 0.28 deg | 0.029 dB, 0.29 deg | 0.017 dB, 0.29 deg | 0.017 dB, 0.29 deg | 2.6 / 1.8 dB |

Band 2 here includes the C281 coupling. Its designs are order 9 (one extra section): two extra sections put poles on the radius bound near 22 kHz, which the screen rejects. Every 88.2/96 kHz design passes the feature screen with no in-band root sharper than Q 1. The narrowest above-band poles are 791 Hz wide (band 4 at 96 kHz, 21.65 kHz) and 1.42 kHz wide (band 2 at 88.2 kHz, 23.56 kHz).

**44.1 and 48 kHz: band limits.** A band limit is the highest frequency f such that the error stays inside the allowance everywhere from 20 Hz to f (`bandLimitHz`, `band-limit.ts`). The "worst above" figure is the largest error between f and 20 kHz.

| block | rate | limit, filter share (0.1 dB / 1 deg) | limit, block allowance (0.5 dB / 2 deg) | worst above the limit, up to 20 kHz | peak |H|/|T| above 20 kHz |
| --- | --- | --- | --- | --- | --- |
| input low-pass | 44.1 kHz | 11.63 kHz | 12.92 kHz | 4.5 dB, 79.9 deg | 1.9 dB |
| band 1 | 44.1 kHz | 16.65 kHz | 17.59 kHz | 2.0 dB, 10.0 deg | 5.8 dB |
| band 2 | 44.1 kHz | 11.99 kHz | 12.21 kHz | 5.0 dB, 62.1 deg | 1.7 dB |
| band 3 | 44.1 kHz | 15.25 kHz | 15.98 kHz | 2.4 dB, 13.2 deg | 6.7 dB |
| band 4 | 44.1 kHz | 11.84 kHz | 12.45 kHz | 6.0 dB, 41.2 deg | 6.1 dB |
| input low-pass | 48 kHz | 12.20 kHz | 13.25 kHz | 3.9 dB, 46.2 deg | 4.2 dB |
| band 1 | 48 kHz | 17.94 kHz | 18.22 kHz | 2.7 dB, 16.7 deg | 3.5 dB |
| band 2 | 48 kHz | 13.00 kHz | 13.23 kHz | 5.0 dB, 45.5 deg | 1.7 dB |
| band 3 | 48 kHz | 17.14 kHz | 17.93 kHz | 0.5 dB, 6.5 deg | 6.8 dB |
| band 4 | 48 kHz | 13.67 kHz | 14.29 kHz | 6.4 dB, 39.4 deg | 6.1 dB |

Most of these limits are lower than in the first version of this table, by up to 1.7 kHz (band 3 at 44.1 kHz); the input low-pass and band 3 at 48 kHz are unchanged. That version's selection could keep designs with narrow features (the radius-bound resonance and notch that prompted the screen came from one), and its worst-above grid could miss them; its worst-above phase figures reached 179 deg. The feature screen now rejects such designs, at the cost of band limit. Band 2 also changed with the C281 coupling.

**Remaining features (disclosed).** Six chosen 44.1/48 kHz designs keep an in-band root sharper than Q 5 that the screen accepts because it is wider than 500 Hz. Each lies above that design's band limit:

| block | rate | root | frequency | Q | width |
| --- | --- | --- | --- | --- | --- |
| input low-pass | 44.1 kHz | pole | 17.22 kHz | 6.0 | 2.9 kHz |
| band 2 | 44.1 kHz | pole | 13.45 kHz | 20.8 | 646 Hz |
| band 4 | 44.1 kHz | zero | 13.78 kHz | 12.5 | 1.10 kHz |
| band 1 | 48 kHz | pole | 19.17 kHz | 33.6 | 571 Hz |
| band 2 | 48 kHz | pole | 14.59 kHz | 20.6 | 708 Hz |
| band 4 | 48 kHz | zero | 16.15 kHz | 10.4 | 1.56 kHz |

The band 1 pole at 48 kHz is the closest to the width threshold (decay about 0.56 ms).

How to read the 44.1 and 48 kHz figures:

- Each design is chosen to maximise the filter-share limit. The allowance limit is measured on that same design, which is why the two limits sit close together: above its fit top a design departs from the analog response quickly.
- The "worst above" errors, 0.5-6.4 dB and up to 80 deg, show that above the limit the realisation does not track the analog response.
- At these rates the realisation reproduces the card to about 11.6-17.9 kHz (filter share). Above that it is a different filter.

Coefficients for every block and rate are at the end of [`data/filters-report.txt`](data/filters-report.txt), in ascending powers of z^-1.

## Operator proposal: oversampling at 44.1/48 kHz

*Proposed, not decided.* The operator's present decision is zero latency, with no oversampling, and the realisation above follows it. The operator decided (2026-12-11) to take this question up with the full write-up at Task 10, with these figures in front of them.

**What oversampling would buy.** Running the band filters 2x oversampled (88.2/96 kHz internally) gives the full 20 Hz-20 kHz band within the filter budget, by the 88.2/96 kHz results above: worst 0.038 dB and 0.42 deg across blocks.

**What it costs.** It costs either latency or phase error from the resampler:

- **Linear-phase resamplers** add latency. By Kaiser's length estimate for a half-band filter that passes 20 kHz and stops from fs − 20 kHz ([`data/oversampling-latency.txt`](data/oversampling-latency.txt), `scripts/oversampling-latency.ts`; an estimate, not a designed filter), the up-and-down round trip is:
  - at 44.1 kHz: about 54 samples (1.22 ms) for 80 dB, and 69 samples (1.56 ms) for 100 dB;
  - at 48 kHz: about 31 samples (0.64 ms) for 80 dB, and 39 samples (0.80 ms) for 100 dB.

  The 44.1 kHz case is the expensive one because its transition band is only 20-24.1 kHz.
- **Minimum-phase (IIR) resamplers** add no latency, but their phase response falls inside the audio band near 20 kHz. That phase error lands on the same frequencies this realisation struggles with. It is not computed here; a design would need its own check against the 1 deg share.

The design record (§6, "Oversampling vs. latency") says that if accuracy cannot be met without latency, the decision goes to the operator. These figures are for that decision. Task 10 writes it up, with the detector chain's figures and a recommendation, as proposal P7 in [`README.md`](README.md), "P7: oversampling at 44.1/48 kHz".

## Tests

`tools/a-type-encoder-research/test/` covers the following:

- `band-filters.test.ts`:
  - the Sallen-Key f0/Q identity;
  - each formula against an independent nodal solution;
  - band 1 at 20 Hz within 0.02 dB, and its derived +0.0145 dB;
  - band 2's weights, identity (with the C281 coupling) and floors;
  - the C281 corner (0.2423 Hz), its effect at 20 Hz, and the sensitivity to Q281's base impedance.
- `band-limit.test.ts`:
  - band limits on cases with closed-form answers (a one-sample delay; a two-tap magnitude ramp);
  - worst-above on a known narrow notch (0.14 Hz wide at 13423.37 Hz), measured as 40.0 dB on the refined grid.
- `filter-features.test.ts`:
  - a pole pair on the radius bound in band is flagged, and the selection rejects a candidate with it;
  - a near-unit-circle zero pair in band is flagged;
  - a broad Q 12 pair at 17 kHz (width 1.4 kHz) is accepted;
  - a broad pole above 20 kHz is accepted and a narrow one is not;
  - band 1's realisation at 96 kHz has no sharp feature.
- `realisation.test.ts`:
  - every block at 88.2 and 96 kHz within budget on both grids;
  - at 44.1 and 48 kHz, the band limits' properties: inside the allowance up to the limit, outside just past it, and consistent with `bandLimitHz`;
  - the lower bound.

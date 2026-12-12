# Detector, rectifier and integrator: maths

This section covers each band compressor's control path: the detector mix and amplifier, the full-wave rectifier, the pre-integrator, the non-linear integrator, the attack and release they set, and how the detector loop (the detector reads the compressor's own output) is resolved at zero latency, with that method's error bound.

Sources and provenance:

- Circuit topology comes from audio-circuits `docs/cat22/transcription.md`, "Compressors" (the band 1 reading and the vocabulary-block table), at audio-circuits commit a53fdee. Part connections come from `circuits/cat22/sheet/compressors.ts` at the same commit. The stage order (amplifier Qn07, phase splitter Qn08, full-wave rectifier, pre-integrator, follower Qn09, non-linear integrator) is the one audio-circuits `docs/cat22/manuals.md`, "Compressors", records from the AOB 441 block diagram [ed-361-manual-jl11201].
- Values are read through `cardValue` from `docs/a-type-encoder/research/data/card-values.json`, audited against that commit. This task added the diode and transistor model parameters it uses (`1N914.*`, `SFD108.*`, `BC169.BF`, from audio-circuits `lib/sim/models/`) and the rails (`rail_18v`, `rail_9v1`, `rail_3v8`, `rail_3v2`, from `circuits/cat22/composition.ts`). The verifier reports 334 entries with 0 mismatches ([`data/card-values-verify.txt`](data/card-values-verify.txt)).
- Every figure here comes from `tools/a-type-encoder-research/scripts/detector-report.ts`, written to [`data/detector-report.txt`](data/detector-report.txt).
- Code is in `tools/a-type-encoder-research/src/`:
  - `detector.ts`: `DetectorBand`, `detectorBand`, the time constants and the linearised chain;
  - `diode.ts`: the PWL diodes;
  - `detector-amplifier.ts`: the Estimated corrections;
  - `detector-loop.ts`: the loop resolution and its bound.

No fixture (C1-C6) was used to derive or tune anything here. C6 later tests this block as part of the composed model (see "What C6 tests").

## Circuit

The four compressors share one drawing; band n uses designators n00-n40 (`compressors.ts`). Band 1 is described below, and the per-band differences follow in a table.

- **Detector mix.** R125 (4.3K) from the compressor output (pin B, the Q105 emitter) and R126 (10K) from the compressor input (tp78, band 1's filter output) meet at the + plate of C107 (22 µF).
- **Amplifier.** Q107 (BC169) is a shunt-feedback stage:
  - C107 couples the mix into its base;
  - R127 (6.8K) runs from base to ground;
  - R128 (39K) runs from collector to base;
  - R129 (10K) is the collector load from 18 V, and the emitter is grounded.
- **Phase splitter.** Q108 (BC168) has its base on Q107's collector, with R130 (18K) to ground. R132 (1K) is the collector load (tp69) and R131 (1K) the emitter load (tp68).
- **Full-wave rectifier.** C108 couples the collector to the anode of D102, and C109 couples the emitter to the anode of D103 (both 10 µF). The anodes are biased from the 3.8 V rail by R133 and R134 (6.8K each). The cathodes meet at tp67, which R135 (560K) pulls toward the 3.2 V rail.
- **Pre-integrator.**
  - R136 (20K) runs from tp67 to Q109's base (tp66), with D104 and D105 in series across it (anode toward tp67).
  - R137 (20K) then C110 (0.1 µF) run from tp66 to ground.
- **Follower.** Q109 (BC169C) drives tp65, with R138 (47K) to ground and R139 (150K) from 9.1 V.
- **Non-linear integrator.**
  - R140 (47K) runs from tp65 to the control line (tp75).
  - D106 (1N914) and D107 (SFD108) are in series across R140, pointing toward the control line: the fast attack.
  - D108 (1N914) points back from the control line to tp65: the fast release.
  - C106 (2.2 µF) holds the control line. It is returned to Q106's emitter (tp70, the FET compensation), not to ground.

| Band | Rn35 | Rn36 = Rn37 | Cn06 | Cn07 | Cn10 |
|---|---|---|---|---|---|
| 1 | R135 560K | R136, R137 20K | C106 2.2 µF | C107 22 µF | C110 0.1 µF |
| 2 | R235 560K | R236, R237 20K | C206 2.2 µF | C207 22 µF | C210 0.1 µF |
| 3 | R335 270K | R336, R337 10K | C306 1.0 µF | C307 10 µF | C310 0.1 µF |
| 4 | R435 270K | R436, R437 10K | C406 1.0 µF | C407 10 µF | C410 0.1 µF |

Every other detector part is common to all four bands.

## Maths

Notation: n is the band, x the compressor input (the band filter output), y the compressor output, and a ∥ b = ab/(a + b).

### Mix and amplifier

The shunt feedback holds Qn07's base near AC ground, so the Cn07 node sums currents: i = y/Rn25 + x/Rn26. Below Cn07's corner this is a Thevenin source:

v_mix = w_in·x + w_out·y, behind R_s = Rn25 ∥ Rn26, where

- w_in = Rn25/(Rn25 + Rn26) = **0.30070**;
- w_out = Rn26/(Rn25 + Rn26) = **0.69930**;
- R_s = 3007.0 Ω.

The weights are a normalised resistive mix: they sum to 1. They are the same in all four bands.

With ideal feedback (infinite open-loop gain), Qn07's collector is −(Rn28/R_s)·v_mix. The phase splitter's emitter follows its base (gain 1). Its collector gives −(Rn32 ∥ Rn33)/(Rn31 ∥ Rn34) times the base. Each output sees its anode bias resistor through Cn08 or Cn09. With Rn31 = Rn32 = 1K and Rn33 = Rn34 = 6.8K, that ratio is exactly 1: **the two rectifier drives are equal and opposite**. So

amplifierGain = Rn28/(Rn25 ∥ Rn26) = **12.970** (22.26 dB), all bands (Derived).

### Rectifier

The rectifier's two anodes carry 3.8 V ± amplifierGain·v_mix. The common cathode follows the higher anode less one diode drop, so the rectifier output is a full-wave |v| riding on a rest level. The rails bias Dn02 and Dn03 by 3.8 − 3.2 = 0.6 V at rest, because Rn35 pulls the cathodes toward 3.2 V. With the PWL diodes below (threshold 0.446 V at 0.1 mA), the diodes are already conducting at rest: **there is no dead zone**. The rest cathode is 3.353 V in band 1 and 3.352 V in band 3 (Estimated). Whether a dead zone exists depends on the PWL tangent: at a 10 mA tangent the threshold is 0.673 V and a 73 mV dead zone appears. The report tabulates the rest point at 0.01-10 mA.

### Pre-integrator (rectifier conducting)

Two cases, depending on whether Dn04 and Dn05 conduct. Here r_02 = 493.6 Ω is the rectifier diode's resistance at 0.1 mA, taken as the source resistance.

- **Dn04-Dn05 off.** The network from tp67 to Qn09's base is Rn36 in series, then Rn37 + 1/(sCn10) to ground. It is a lag-lead:

  H_pre(s) = (1 + s·Rn37·Cn10) / (1 + s·(r_02 + Rn36 + Rn37)·Cn10).

  Its DC gain is 1 and its high-frequency gain is about Rn37/(Rn36 + Rn37).
- **Dn04-Dn05 on.** They conduct when tp67 leads tp66 by their two thresholds (0.892 V at 0.1 mA), and then replace Rn36 by Rn36 ∥ (r_04 + r_05) in the pole. This is the fast attack of the pre-integrator.

### Follower and integrator

- **Qn09.** An ideal follower: tp65 is the pre-integrator output less a constant Vbe.
- **Dn06-Dn08 off.** The control line is a one-pole lag, τ = Rn40·Cn06.
- **Fast attack.** Dn06 and Dn07 conduct once tp65 leads the control line by their thresholds (0.757 V at 1 mA). τ becomes (Rn40 ∥ (r_06 + r_07))·Cn06.
- **Fast release.** Dn08 conducts once the control line leads tp65 by 0.559 V (at 1 mA). An NPN follower cannot sink that current. Qn09 cuts off, and Cn06 discharges into Rn38 ∥ Rn39 (35.8K to 2.17 V): τ = (Rn38 ∥ Rn39 + Rn40 ∥ r_08)·Cn06.

The integrator's capacitor returns to Qn06's emitter, not to ground. For the control path that emitter is taken as AC ground. Its signal is the FET compensation feed, about R123/(R122 + R123) = 0.053 of the output through Q106. It belongs to the gain element, and the gain element's model carries it. It is not part of the detector loop here.

The linearised chain the loop sees, while the rectifier conducts, is H(s) = H_pre(s)/(1 + s·τ_int), with unity DC gain (`detectorChain`). Its two states are:

- "slow": every bypass diode off;
- "fast-attack": Dn04-Dn05 and Dn06-Dn07 on.

When the rectifier is off (release), or Qn09 is cut off (Dn08 release), the control line does not depend on y at all. The loop is open, and only the decay is left.

### Diodes (Estimated)

Each diode is the tangent of its SPICE model's forward characteristic at a stated reference current: off below thresholdV, then onResistanceOhm (`pwlDiode`).

- The models are audio-circuits' 1N914 (an alias of a manufacturer's 1N4148 model) and SFD108 (a germanium stand-in from the OA91 line).
- Both are stand-ins for the card's parts, and the tangent depends on the current chosen, so every threshold is **Estimated**.
- Audio-circuits restricts SFD108: no claim about the detector's absolute threshold may rest on it (`docs/cat22/devices.md`, "SFD108"). The thresholds of Dn06-Dn07 here are therefore Estimated, and C6 tests them, not this document.
- VT is 25.865 mV, at 300.15 K.

| Diode | Reference current | Threshold | r_on |
|---|---|---|---|
| Dn02, Dn03, Dn04, Dn05 (1N914) | 0.1 mA | 0.4458 V | 493.6 Ω |
| Dn06, Dn08 (1N914) | 1 mA | 0.5593 V | 49.94 Ω |
| Dn07 (SFD108) | 1 mA | 0.1980 V | 126.8 Ω |

The basis for the reference currents:

- The rectifier and pre-integrator diodes work into Rn36 + Rn37 (40K in bands 1-2, 20K in bands 3-4) with swings of volts: 0.1 mA.
- The integrator diodes move Cn06 (µF) by volts within milliseconds: 1 mA.

## Attack and release per band

Each figure is the chain's Elmore delay, in ms: the sum of the pole time constants less the zero's. It is a time constant, not a 10-90% time.

- Attack is the fast-attack state: Dn04-Dn05 and Dn06-Dn07 conducting.
- Release is the rectifier off with Qn09 following: Cn10 decays through Rn37, Rn36 and Rn35 toward 3.2 V, plus Rn40·Cn06.
- "Small-signal attack" is the attack with every bypass diode off.

| Band | attackSeconds | releaseSeconds | small-signal attack | Rn40·Cn06 | release, pre-integrator | release, Dn08 |
|---|---|---|---|---|---|---|
| 1 | 0.531 | 163.4 | 105.4 | 103.4 | 60.0 | 78.8 |
| 2 | 0.531 | 163.4 | 105.4 | 103.4 | 60.0 | 78.8 |
| 3 | 0.315 | 76.0 | 48.0 | 47.0 | 29.0 | 35.8 |
| 4 | 0.315 | 76.0 | 48.0 | 47.0 | 29.0 | 35.8 |

Evidence classes:

- releaseSeconds and Rn40·Cn06 are **Derived** from printed values.
- attackSeconds and the small-signal attack are **Derived from values plus the Estimated diode model**. The diode resistances r_02, r_04, r_05, r_06 and r_07 enter them.
- The integrator time constants of bands 1 and 3 differ by exactly C106/C306 = 2.2, since R140 = R340. The test asserts this.

Attack is sensitive to the integrator diodes' reference current, which is Estimated (report, "Sensitivity of attack"):

| Integrator diode current | Band 1 attack | Band 3 attack |
|---|---|---|
| 0.1 mA | 2.548 ms | 1.232 ms |
| 1 mA | 0.531 ms | 0.315 ms |
| 10 mA | 0.313 ms | 0.216 ms |

The fast attack therefore stays Estimated until C6 checks the composed timing.

The `DetectorBand` records, as the report prints them:

| band | inputWeight | outputWeight | amplifierGain | attackSeconds | releaseSeconds |
|---|---|---|---|---|---|
| 1 | 0.300699 | 0.699301 | 12.9698 | 0.000531 | 0.1634 |
| 2 | 0.300699 | 0.699301 | 12.9698 | 0.000531 | 0.1634 |
| 3 | 0.300699 | 0.699301 | 12.9698 | 0.000315 | 0.0760 |
| 4 | 0.300699 | 0.699301 | 12.9698 | 0.000315 | 0.0760 |

## Corrections not in the record (Estimated)

These rest on an Estimated Vbe of 0.6-0.7 V and the BC169 stand-in's BF of 400. They are reported, not applied.

- **Finite amplifier gain.** Q107 runs at about 1.02 mA, with its collector at 4.38 V. Its open-loop gain is gm·(R129 ∥ R130 ∥ Q108's input). The nodal solution, including Q108's emitter resistance (6.9 Ω), falls short of the ideal gain:
  - by −0.94 to −1.01 dB for Vbe 0.6-0.7 V at BF 400;
  - by −1.44 to −0.90 dB for BF 100-800 at Vbe 0.65 V.

  This scales the detector level, and so shifts where compression begins by the same number of dB. The gain-law fit (control-line voltage against attenuation, spec §5b) cannot absorb it, because the fit never sees the detector. The record keeps the ideal, Derived value. The composed model (Task 9) has to choose between the ideal gain and this Estimated correction, and say which it uses. The correction is about 1 dB, so the choice is material.
- **Coupling corners.**
  - Cn07 is at 2.27 Hz in bands 1-2 and 5.00 Hz in bands 3-4.
  - Cn08 is at 2.04 Hz and Cn09 at 2.34 Hz.
  - All are below the audio band. The chain omits them (they matter only for slow level changes below about 5 Hz).
- **Control-line leak.** R110 (2.7M) plus the AOT pair R111 ∥ R112 runs from the control line to ground, through the FET gate divider. It makes the integrator's DC gain about 0.983, and its τ about 1.7% shorter, than Rn40·Cn06 alone. It is omitted from the chain.
- **Splitter source resistance.** In the fast-attack state, the collector-side drive adds at most R132 ∥ R133 = 872 Ω to the pre-integrator source. With Cn10 at 0.1 µF in every band, that is 0.09 ms. It is omitted.
- **Absolute control-voltage offset.** The control voltage sits at a DC level, and these set it:
  - the rectifier's rest point;
  - Qn09's Vbe;
  - the diode thresholds.

  All are Estimated. What this document settles is the control path's dynamics and its scale (weights and gain). The offset between detector level and control voltage is not settled here. The composed model has to state it, and C3-C6 test it.

## Loop resolution

### The loop

The detector reads y through Rn25, and y = G(c)·x, where c is the control voltage. The loop is linearised in the envelope (log) domain around an operating point:

- **Detector level.** D ∝ w_in + w_out·G, for x and y in phase. A change in ln G moves ln D by β = w_out·G/(w_in + w_out·G).
- **Gain law.** It moves ln G by −k per unit of ln D, where k is the gain law's slope against detector level.
- **Loop transmission.** The static loop transmission around Rn25 is T0 = k·β. The closed loop from the open-loop detector level to the control line is

  C(s) = H(s) / (1 + T0·H(s)).

**Range of T0.** The compressor's output slope against its input is 1 − k/(1 + k·β), in log terms. A compressor whose output does not fall as its input rises (a limiter at most) has k·(1 − β) ≤ 1. Then

T0 ≤ β/(1 − β) = (Rn26/Rn25)·G = 2.326·G.

- Over a 0-30 dB attenuation span, that limit runs from 2.326·G0 down to 0.0735·G0, where G0 is the compressor's low-level voltage gain (report, "Loop gain T0 for an ideal limiter").
- G0 is set by the gain element: the make-up gain with its AOT R117, and the attenuator's rest loss. It is not established until Task 9, and k is the fitted gain law's slope.
- So the bound below is tabulated over T0 = 0 to 100. That covers the ideal-limiter range for any G0 up to 43 (32.6 dB).
- **Task 9 evaluates it at the fitted law and G0.**

### Methods compared

The chain is discretised by the bilinear transform in both cases (the trapezoidal, zero-delay form).

- **Instantaneous solve.**
  - Each sample, the loop equation is solved for the current sample's control value. The scalar equation is solved by fixed-point iteration to a relative tolerance of 1e-9.
  - The discrete closed loop is then exactly the bilinear transform of C(s). The only error the method adds is the iteration tolerance.
  - The iteration contracts when the per-sample loop gain ρ = crest·T0·h0 is below 1. Here h0 is the discretised chain's direct feedthrough, and crest is the rectified detector signal's peak over its mean (π/2 for a sine).
- **One-sample delay.** The detector reads the previous sample's output. The closed loop is H_d/(1 + T0·z⁻¹·H_d).

`loopResolutionBound` returns, for 0 < f < fs/2:

- **total:** e = max |C_d − C|/|C(0)|, reported as −20·log10(1 − e). This is a bound on the closed loop's magnitude error in dB, phase included.
- **resolution:** the same measure against bilinear(C), the part that the method alone adds.

It throws in four cases:

- on a negative T0 (positive feedback);
- when ρ ≥ 1 (the instantaneous iteration does not contract, or the delayed loop's per-sample loop gain is at or above 1);
- when the discrete closed loop is unstable;
- when e reaches the whole DC control level, so that no dB bound exists.

### The bound

The figures below are from the report's tables. The worst state is fast-attack, in bands 3-4 at 44.1 kHz; the slow state is far smaller.

| Case | T0 | Instantaneous: resolution | Instantaneous: total | Delay: resolution | Delay: total |
|---|---|---|---|---|---|
| band 3, fast-attack, 44.1 kHz | 0.1 | 8.7e-9 dB | 0.350 dB | 0.044 dB | 0.350 dB |
| | 1 | 8.7e-9 dB | 0.647 dB | 0.504 dB | 0.647 dB |
| | 2 | 8.7e-9 dB | 0.985 dB | 1.139 dB | 1.084 dB |
| | 3 | 8.7e-9 dB | 1.334 dB | 1.944 dB | 1.829 dB |
| | 10 | 8.7e-9 dB | 3.978 dB | throws | throws |
| band 3, fast-attack, 96 kHz | 1 | 8.7e-9 dB | 0.292 dB | 0.221 dB | 0.292 dB |
| | 3 | 8.7e-9 dB | 0.593 dB | 0.745 dB | 0.726 dB |
| band 1, fast-attack, 44.1 kHz | 1 | 8.7e-9 dB | 0.307 dB | 0.240 dB | 0.307 dB |
| | 3 | 8.7e-9 dB | 0.624 dB | 0.802 dB | 0.780 dB |
| band 3, slow, 44.1 kHz | 1 | 8.7e-9 dB | 0.0013 dB | 0.0021 dB | 0.0021 dB |
| | 3 | 8.7e-9 dB | 0.0026 dB | 0.0066 dB | 0.0066 dB |

**Reading the figures.**

- **The instantaneous solve's total is the chain's own discretisation.** Its worst frequency is Nyquist in every row. There the bilinear transform puts the chain's zero, while the continuous fast-attack chain (corner about 900 Hz in band 3) still passes a few percent.
- **That part is the same for both methods.** At T0 = 0 they agree exactly. It belongs to the chain's realisation, which Task 9 chooses, not to the loop resolution.
- **What the delay adds is its resolution column.** It grows with T0, about 0.5 dB at T0 = 1 in the fast-attack state at 44.1 kHz. From T0 = 2 it dominates the delay's total, whose worst frequency then moves from Nyquist down to the loop's crossover region (1.2-3.5 kHz in the fast-attack rows).

Limits in T0 (report, "limits in T0"):

| State | Instantaneous iteration stops contracting | Delayed loop fails |
|---|---|---|
| Band 3 fast-attack, 44.1 kHz | T0 = 11.97 | T0 = 8.51 |
| Band 3 fast-attack, 96 kHz | T0 = 25.2 | T0 = 18.1 |
| Band 1 fast-attack, 44.1 kHz | T0 = 24.0 | T0 = 17.2 |
| Slow state, all bands and rates | T0 ≥ 5379 | T0 ≥ 3889 |

**Choice: the instantaneous solve.**

- It adds no error of its own beyond the iteration tolerance (8.7e-9 dB).
- It needs at most 15 iterations per sample for T0 ≤ 3 in the worst state, and 3 in the slow state.
- It contracts for every T0 up to 11.97, about 5 times the ideal-limiter limit at G0 = 1.
- The one-sample delay adds up to 1.9 dB within T0 ≤ 3, and fails first.

If Task 9's fitted law puts T0 beyond the contraction limit, the iteration throws (`loopResolutionBound`). Another solver would then be needed for that region, such as a Newton step on the monotone scalar equation. That is a Task 9 decision. It is not made here.

**Limits of the bound.**

- It is a small-signal bound in the envelope domain, per state.
- It does not cover:
  - the switching between states;
  - the rectifier's aliasing of high-frequency ripple;
  - signals whose crest factor exceeds the one used (π/2). The contraction limit scales as 1/crest.
- The chain discretisation part is reported to show what the realisation will need to improve, not as a property of the loop method.

## What C6 tests

C6 (detector timing: the pin 4 envelope after level steps, with afterDrive times) tests this block's composition with the band filters, the gain law and the summation, in Task 9's composed model. Nothing here was fitted to C6, and nothing will be: the attack and release come from card values and the Estimated diode model only. Agreement or disagreement with C6 is evidence about them, in particular about the Estimated fast-attack diodes (Dn06-Dn07) and the reference currents chosen above.

# Gain law: the FET gain stage, fitted to the gain-stage sweep

This section gives the gain law of each band's FET gain stage: its form, how it was fitted to the vendored gain-stage sweep, the residuals, and how the block model maps the detector's output onto the control voltage the law takes.

Sources and provenance:

- **Fitting data.** The vendored gain-stage sweep, `tests/fixtures/a-type-encoder/gain-stage/` (`gain-stage.json`, `gain-stage-range.json`), copied from audio-circuits at `2848952edb07809e540f6d26083f8ea7a6ec9987` and approved by the operator at `98d5423a1ce92606e3a393d813c2c4dc72734bf0` (`VENDORED.md` there; the acceptance report is `gain-stage-sweep.md` beside it). It is Simulated, from models that include Estimated devices, and its validation class is "fitting data (not an acceptance curve)".
- The law is fitted to that sweep and to nothing else (write-up design §5b, ruling R11). No fixture C1-C6 was used.
- Circuit topology: audio-circuits `circuits/cat22/sheet/compressors.ts` at the audit commit `a53fdee55c0750528b93aba15ee6fc7ce9d9c344`, the "gain element" block. Card values are read through `cardValue` from [`data/card-values.json`](data/card-values.json).
- The FET model the sweep used is audio-circuits `lib/sim/models/SPF321_SHUNT.spice` at the same commit: `NJF(VTO=-3 BETA=1.67E-4 LAMBDA=3.33E-3 CGS=3p CGD=1.5p)`, Estimated (fitted to the Cat. 35 levels; card values `SPF321_SHUNT.VTO` and `SPF321_SHUNT.BETA`).
- Every figure here comes from `tools/a-type-encoder-research/scripts/fit-gain-law.ts`. It writes [`data/gain-law-fit.json`](data/gain-law-fit.json), which the block model reads, and [`data/gain-law-report.txt`](data/gain-law-report.txt). The code is `src/gain-law.ts`, `src/gain-element.ts`, `src/gain-stage-data.ts`, `src/limiter-table.ts` and `src/lm-fit.ts`, tested by `test/gain-law.test.ts`.

**Every check against the sweep below is a fit residual** (validation-method.md, "The fit-residual label"). It supports no agreement claim. The agreement checks are C1-C6, in [`plausibility.md`](plausibility.md).

## The circuit the law describes

Band n's gain element, from the stimulus node (the band filter output, tp78, tp51, tp32 or tp14) to the compressor output (pin B, H, L or R):

- **Input coupling.** Cn00 and Cn01 (10 µF each, in series) couple the stimulus node to the attenuator input. Rn05 (33K) returns it to the Qn00 emitter line, the FETs' source reference.
- **Attenuator.**
  - Rn06 (10K) runs from the attenuator input to the mid node.
  - Rn07 (3.3K) runs from there to Qn01's drain.
  - Rn08 (47K in bands 1, 3 and 4; 10K in band 2) runs from the mid node to the output node, Qn02's drain.
  - Both FETs' sources sit on the Qn00 emitter line, an AC ground. The drains sit at the sources' DC through Rn05, so at rest Vds = 0.
- **Gates.**
  - Qn01's gate runs through Rn04 (330K) to the control line.
  - Qn02's gate runs through Rn13 (330K) to the divider Rn10 (2.7M to ground) and Rn11 ∥ Rn12 (AOT, to the control line).
  - So Vgs1 = Vc − Vs and Vgs2 = k·Vc − Vs, with k = Rn10 / (Rn10 + Rn11 ∥ Rn12). k is 0.99945, 0.99953, 0.99718 and 0.99606 in bands 1-4 (Estimated, through the AOT values Rn11 and Rn12; [`provenance.md`](provenance.md)).
- **Make-up amplifier.** Qn03-Qn04 is taken as an ideal non-inverting amplifier: Qn03's source follows the attenuator output. Rn15 (18.2K, with Cn03 330 pF across it in bands 2-4) runs from the output to Qn03's source. Cn02 runs from that source to the gain-set node, Rn16 (10K) from the output to the gain-set node, and Rn17 (AOT) ∥ Rn18 (681) from there to ground. With Y15 = 1/Rn15 + sCn03, Y2 = sCn02, Gg = 1/Rn17 + 1/Rn18 and G16 = 1/Rn16:

  M(s) = [Y15·Y2 + (Gg + G16)(Y2 + Y15)] / [G16·Y2 + Y15·Y2 + (Gg + G16)·Y15].

  Its DC gain is 1, and its in-band gain is 1 + (Rn15 ∥ Rn16)/(Rn17 ∥ Rn18).
- **Output.** Rn20 and Rn19 divide the make-up output at Qn05's base, where the limiter acts (block-model.md, "The limiter"). Qn05 follows the base to the compressor output.

## Form

### The default form (as the plan specifies it)

- Each shunt FET is a voltage-controlled resistor, Rds = r0 / (1 − Vgs/Vp), infinite at or below pinch-off.
- The FETs sit in the Rn06/Rn07/Rn08 divider, with Vgs from the gate scaling above:

  H = [Z_mid / (Rn06 + Z_mid)] · [Rds2 / (Rn08 + Rds2)], with Z_mid = (Rn07 + Rds1) ∥ (Rn08 + Rds2).

- The make-up gain comes from card values: 20·log10 |M(1 kHz)|, plus the Rn19 / (Rn20 + Rn19) = 0.82609 divider.
- r0 and Vp are fitted by least squares in dB. Both FETs share them, since they are one SPF321_SHUNT model.

For the Shichman-Hodges JFET at Vds = 0, this form is exact, with r0 = 1/(2·BETA·|VTO|) = 998.0 ohm and Vp = VTO = −3 V.

### The adopted form

The default form's maximum residual exceeds 0.5 dB in every band (table below), so the plan's alternative-form route applies. The adopted form changes three things, and each is shown by the sweep itself.

1. **An effective series resistance in each channel: Rds = Rs + r0 / (1 − Vgs/Vp).** Rs is fitted with r0 and Vp.
   - Without it, the default shape cannot follow the sweep's small-signal attenuation against control voltage. Near the onset the sweep attenuates less than the square-law channel predicts, and at 25-30 dB it attenuates less again.
   - At −60 dBV the default shape misses by up to 0.86 dB (band 1) and 1.31 dB (band 2), even with G0 taken from the sweep and the limiter included.
   - That is the **intermediate form**: the adopted composition with Rs fixed at 0, so only r0 and Vp are fitted. `scripts/fit-gain-law.ts` fits it and reports it in [`data/gain-law-report.txt`](data/gain-law-report.txt) ("intermediate form" lines, with its residual against level) and in [`data/gain-law-fit.json`](data/gain-law-fit.json) (`intermediateForm`).
   - Its maximum residual is 0.859, 1.314, 0.802 and 0.910 dB in bands 1-4, with RMS 0.318, 0.376, 0.308 and 0.330 dB.
   - At −60 dBV alone, where the clipper does nothing, the maximum is already 0.859, 1.314, 0.799 and 0.909 dB. So it is the shape of attenuation against control voltage that misses, not the level term.
   - Adding Rs brings the shape within 0.12 dB of the 1 kHz range series in every band.
   - The fitted r0 (962-983 ohm) and Vp (−2.996 to −2.998 V) stay close to the SPF321_SHUNT values (998 ohm, −3 V). Rs comes out at 271 ohm in band 2 and 619-673 ohm in bands 1, 3 and 4.
   - **Its physical origin is not identified.** The SPF321_SHUNT model has no RD or RS. Rs scales roughly with Rn08 (10K in band 2, 47K elsewhere), so it may stand in for a loading or bootstrap effect that the static divider leaves out, such as the Qn06/Cn06 gate feed with a non-zero drain DC. It is classed **Estimated**: an effective parameter of the fit, not a part.
2. **G0 from the sweep.** G0 is the stage's small-signal gain at the baseline control voltage. The adopted form takes it as the sweep's own `baselineSmallSignalGainDb` at 1 kHz (Simulated), and takes its frequency shape from the card's M(s).
   - The card-value make-up gain sits 0.74-0.79 dB above the sweep in every band (table below). That is a level offset the default form cannot remove: the attenuator's gain is at most 1.
   - The cause is not established. It is consistent with the finite loop gain of Qn03-Qn04, Qn05's follower loss and the loading of Rn20 by Qn05's base, none of which the ideal make-up amplifier carries.
   - The shape M(f)/M(1 kHz) from card values agrees with the sweep's other frequencies within 0.018 dB. That is a check of the card-value shape against the sweep: at 100 Hz (band 1), −0.0084 dB against −0.0081 dB; at 5 kHz (band 3), −0.0181 against −0.0200 dB; at 15 kHz (band 4), −0.1690 against −0.1866 dB.
3. **Through the clipper.** The law's output drives the in-band limiter (block-model.md, "The limiter": the 1N914 pair behind Rn20 ∥ Rn19, Estimated), and the fit compares the limited output with the sweep.
   - The sweep compresses below its limiter flag, by 0.07-0.08 dB at −35 dBV at the baseline (`gain-stage-sweep.md`, "Compression below the limiter flag"). The clipper accounts for this: it is the diodes' soft knee.
   - So the fit does not fold that compression into the gain law.
   - The clipper's small-signal gain (0.998544) is already part of the sweep's G0. The block model therefore drives the clipper with G0 / 0.998544, so that it is not counted twice.

**What the law is in the block model** (`src/gain-law.ts`, `smallSignalGainDb` and `gainDb`):

- the small-signal gain at control voltage Vc and frequency f is G0(1 kHz) + 20·log10 |M(f)/M(1 kHz)| + 20·log10 [H(Vc) / H(Vc0)], with Vc0 the baseline control voltage. At Vc0 both FETs are pinched off (Vgs about −3.4 to −3.5 V), so H(Vc0) is the unloaded divider and the factor is 1;
- the sweep-referred gain at a level adds the clipper's compression of a sine at that level.

## How the sweep is used (ruling R11)

- **Levels.** `inputDbv` is dBV RMS at the band's stimulus node, so the law's level argument is the stimulus-node level. The block model reaches the stimulus node from pin 10 through acfx's own Task 3 filter models: the input low-pass and the band filter ([`filters.md`](filters.md)). No pin-10 transfer is taken from audio-circuits, which records none.
- **Excluded points.** Both limiter flags' points are left out of the fit. Unsettled points would be too, but there are none.

  | Band | Series | Points | Excluded, limiterActive | Excluded, limiterAbsoluteActive only | Unsettled | Fitted |
  |---|---|---|---|---|---|---|
  | 1 | 100 Hz, 1 kHz | 514 | 36 | 4 | 0 | 474 |
  | 2 | 1 kHz | 607 | 28 | 6 | 0 | 573 |
  | 3 | 1 kHz, 5 kHz | 516 | 36 | 6 | 0 | 474 |
  | 4 | 1 kHz, 15 kHz | 515 | 36 | 4 | 0 | 475 |
  | All | | 2152 | 136 | 20 | 0 | 1996 |

  These match the acceptance report's counts (136 limiterActive, 20 absolute-only).
- **Quantity fitted: gainDb.** Each point's model uses its own series' `baselineSmallSignalGainDb` as G0. So the fit is equivalent to fitting `attenuationDb` (= baseline − gainDb), with the clipper's level compression on the model side.
- **Residual against level.** The default static form has no level term, and compression begins below the flag. The residual is therefore reported against level (table below and [`data/gain-law-report.txt`](data/gain-law-report.txt)).
- **The control voltage.** The sweep's `controlVolts` is the .op control-line voltage, with the integrator capacitor's charge held: Cn06 is replaced by a source fixing V(control) − V(compensation node). The block model's mapping onto it is given under "Composition" below.
- **Vgs.** Vs comes from each range series' first row, the baseline: Vs = k·Vc0 − Vgs at Vc0 (6.4695, 6.3646, 6.4312 and 6.4308 V in bands 1-4; Estimated: the Simulated baseline Vgs with k, which is Estimated). The mapping then reproduces every Vgs the range file records, for both FETs, within 0.63 mV.

## Results

Adopted form (residual = model − sweep gainDb, over the fitted points):

| Band | r0 (ohm) | Vp (V) | Rs (ohm) | Max residual (dB) | RMS residual (dB) | Points |
|---|---|---|---|---|---|---|
| 1 | 962.2 | −2.9959 | 629.7 | 0.143 | 0.053 | 474 |
| 2 | 983.0 | −2.9984 | 270.9 | 0.055 | 0.015 | 573 |
| 3 | 962.5 | −2.9958 | 619.0 | 0.170 | 0.064 | 474 |
| 4 | 961.7 | −2.9958 | 672.6 | 0.096 | 0.019 | 475 |

Default form (card make-up gain, no Rs, no clipper), fitted on gainDb as the plan specifies:

| Band | r0 (ohm) | Vp (V) | Card make-up gain (dB) | Sweep G0, 1 kHz (dB) | Card − sweep (dB) | Max residual (dB) | RMS residual (dB) |
|---|---|---|---|---|---|---|---|
| 1 | 1014.3 | −3.0062 | 19.556 | 18.774 | 0.782 | 0.863 | 0.509 |
| 2 | 1047.9 | −3.0306 | 19.096 | 18.355 | 0.741 | 1.275 | 0.425 |
| 3 | 1014.5 | −3.0070 | 19.538 | 18.748 | 0.791 | 0.871 | 0.506 |
| 4 | 1022.1 | −3.0069 | 19.520 | 18.741 | 0.779 | 0.900 | 0.519 |

Adopted-form residual against level (max |r| and mean, dB; from the report):

| Level (dBV) | Band 1 | Band 2 | Band 3 | Band 4 |
|---|---|---|---|---|
| −60 | 0.097 / +0.034 | 0.051 / −0.001 | 0.118 / +0.043 | 0.037 / +0.001 |
| −40 | 0.044 / +0.012 | 0.052 / −0.001 | 0.048 / +0.013 | 0.037 / +0.003 |
| −35 | 0.112 / +0.001 | 0.055 / +0.001 | 0.061 / −0.006 | 0.096 / +0.010 |
| −30 | 0.092 / −0.033 | 0.029 / −0.002 | 0.105 / −0.042 | 0.037 / 0.000 |
| −20 | 0.128 / −0.064 | 0.025 / +0.002 | 0.151 / −0.078 | 0.066 / −0.006 |
| −10 | 0.143 / −0.087 | 0.033 / +0.009 | 0.170 / −0.108 | 0.039 / −0.004 |

Reading the residuals:

- In bands 1 and 3 the mean drifts by about −0.1 dB from −40 to −10 dBV. Those are the high-attenuation points, where the sweep's attenuation falls with level by up to 0.2 dB (30.38 dB at −60 dBV against 30.17 dB at −20 dBV, band 1, 4.33 V).
- That is a level dependence of the FET channel itself, which the static law does not carry.
- Bands 2 and 4 show almost none.
- It stays under 0.2 dB throughout, inside the 0.5 dB at which the plan asks for another form.
- The residual is the same at the two frequencies of each band within 0.003 dB (report, "residual against frequency").

### Loop transmission at the fitted law (detector.md, "Loop resolution": Task 4 carry item e)

- T0 = k·β along the law: k = −d ln G / d ln D, with the detector level D taken as the control line's rise above its baseline (the chain's DC gain is 1), and β = w_out·G / (w_in + w_out·G).
- Its maximum is near the onset of attenuation: 9.95 (band 1, 3.48 V), 3.65 (band 2, 3.37 V), 9.18 (band 3, 3.45 V) and 9.71 (band 4, 3.45 V). All lie inside the 0-100 range Task 4 tabulated.
- At those T0, at 48 kHz, the instantaneous solve's DC-referenced total bound is:
  - fast-attack state: 1.64 dB (band 1), 0.67 dB (band 2), 3.33 dB (band 3) and 3.52 dB (band 4);
  - slow state: at most 0.0064 dB.
- At 44.1 kHz the fast-attack figures are 1.80, 0.73, 3.66 and 3.86 dB.
- The resolution part is below 1e-9 dB in every case. So the total is the chain's bilinear discretisation near Nyquist, as Task 4 found. The block model's chain is realised the same way (the trapezoidal rule), so it carries that error near Nyquist in the fast-attack state.

## Composition: how the block model uses the law

`src/compressor-sim.ts` runs one band per sample:

1. The control line c, relative to the detector's rest point, maps onto the sweep's control volts as **Vc = Vc0 + (c − c_rest)**.
   - Vc0 is the band's baseline control voltage from the sweep (2.98098, 2.98098, 2.95421 and 2.95427 V; Simulated).
   - c_rest is the detector model's own zero-signal equilibrium: −0.136 mV in band 1, from Rn35's pull toward 3.2 V through r_02.
   - So at zero signal the model sits exactly at the sweep's baseline, and a rise of the detector's output moves the control line by the same number of volts.
   - Two things lie behind this mapping. The sweep holds V(control) − V(compensation node), and the detector's integrator capacitor Cn06 returns to that compensation node (detector.md). The model takes the compensation node as AC ground for the control path, as detector.md does, so the held difference is the detector's output.
   - What this mapping does not settle is the absolute offset between the rectifier's rest and the control voltage (Task 4 carry item b). It takes that offset from the sweep's baseline. The rest point's own Estimated parts (diode thresholds, Qn09's Vbe) then cancel, because only the rise above rest moves Vc.
2. **The detector amplifier gain is the ideal, Derived 12.97** (detector.md), not the Estimated finite-gain correction of about −1 dB (Task 4 carry item a). [`plausibility.md`](plausibility.md) reports C3 with the correction as a sensitivity, not scored.
3. The stage output is clip(G0'·M̂(H(Vc)·x)). M̂ is M/|M(1 kHz)|, discretised by the bilinear transform, and G0' = G0 / 0.998544.
4. The detector mix, rectifier, pre-integrator and integrator are the PWL circuit of detector.md (`src/detector-step.ts`). Each capacitor steps by the trapezoidal rule, and Qn09 cuts off when the line discharges through Dn08.
5. The loop equation is solved per sample, at zero latency, by a bracketed secant search to 1e-12 V. The iteration counts are in [`data/plausibility-report.txt`](data/plausibility-report.txt), "Loop solve".

## Evidence classes

These match [`provenance.md`](provenance.md), which computes each class from its inputs and binds: a formula with an Estimated input is Estimated, and a fit is Estimated.

| Quantity | Class |
|---|---|
| r0, Vp, Rs | **Estimated**: fitted to Simulated data (the sweep), whose models include Estimated devices. A fit is never classed Derived ([`provenance.md`](provenance.md)). Rs is also an effective parameter with no identified part (open question A10). |
| G0 at 1 kHz | Simulated (the sweep's `baselineSmallSignalGainDb`) |
| M(f) shape | Estimated: computed from card values, with Rn17 an Estimated AOT value |
| Gate scaling k | Estimated: computed from card values, with Rn11 and Rn12 Estimated AOT values |
| Baseline Vc0 | Simulated (the range file's baseline row) |
| Source voltage Vs | Estimated: k·Vc0 − Vgs, with the Simulated baseline row and the Estimated k |
| Detector rest level c_rest | Estimated (PWL rectifier diodes) |
| The clipper | Estimated (1N914 stand-in), as block-model.md |

## Open items

- **Rs has no identified physical origin.** If audio-circuits can say what in the card or its model makes the SPF321_SHUNT channel look like Rs + r0/(1 − Vgs/Vp) (a drain DC offset with the Qn06/Cn06 gate feed, for example), the law could be derived rather than fitted.
- **The 0.74-0.79 dB make-up offset** between card values and the sweep is taken from the sweep. A derivation would need the transistor models of Qn03, Qn04 and Qn05.
- **The FET's own level dependence** (bands 1 and 3, up to 0.2 dB at high attenuation) is not in the static law.
- **The Qn06/Cn06 gate feed** linearises the FETs at large signal. The static law leaves it out; it shows only through the level residual above.

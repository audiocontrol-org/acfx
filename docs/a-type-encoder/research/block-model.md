# Block model: diagram, summation, limiter and the band-off rule

This section draws the CAT22 encoder as the blocks acfx builds, and gives the maths of the blocks that recombine the signal: the in-band limiter, the correction sum at the common line, and the output sum in the Output 2 amplifier. It then states the band-off rule and the studio trick as the decision record fixes them.

Sources and provenance:

- Circuit topology comes from audio-circuits at commit a53fdee55c0750528b93aba15ee6fc7ce9d9c344 (the `auditCommit` of [`data/card-values.json`](data/card-values.json)):
  - `circuits/cat22/sheet/summation-and-outputs.ts`: the addition stage (`SUMMATION`), the tone switch and the Output 2 amplifier (`OUTPUT2_AMPLIFIER`);
  - `circuits/cat22/sheet/compressors.ts`: the gain element, detector, rectifier, limiter and mixing resistor of each band;
  - `circuits/cat22/sheet/io-and-filters.ts`: the input stages, filter driver and band filters;
  - `docs/cat22/transcription.md`, "Vocabulary blocks": the block names used on the diagram;
  - `docs/cat22/transcription-simulated.md`, "Card model" and "Output 2 amplifier": the Simulated figures quoted here;
  - `docs/cat22/decision.md`, "Operator decisions, as made", items 4 and 5: the studio trick and the off rule.
- Values are read through `cardValue` from [`data/card-values.json`](data/card-values.json), audited against that commit (Task 2).
- Every derived figure comes from `tools/a-type-encoder-research/scripts/block-model-report.ts`, written to [`data/block-model-report.txt`](data/block-model-report.txt). The code is `src/summation.ts`, `src/addition-stage.ts`, `src/output-sum.ts`, `src/nodal.ts` and `src/limiter.ts`, tested by `test/block-model.test.ts`.
- Each figure names its evidence class: Documented (printed on the sheet), Derived (by formula from Documented inputs only), Simulated (an audio-circuits ngspice run, cited by path) or Estimated. A figure computed by formula takes the weakest class of its inputs, as [`provenance.md`](provenance.md) computes it: Estimated if any input is Estimated (a stand-in BF, VT, a diode model), else Simulated if any input is Simulated (an operating-point voltage), else Derived. A fitted figure (G_L) is Estimated. Where this section and provenance.md differ, provenance.md binds.

No fixture (C1-C6) was used to derive or tune anything here.

## The working model

On 2026-12-16 the operator adopted the working model (P8 in [`README.md`](README.md); design [`2026-12-16-a-type-encoder-adopt-working-model-design.md`](../../superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md), §2). It keeps this section's blocks: the filters ([`filters.md`](filters.md)), the correction sum, the addition stage, the output sum, the limiter, and the gain law in the form approved under P1 ([`gain-law.md`](gain-law.md)). It replaces the block model's detector with a circuit model, **gain-corrected-exponential-all-with-elements** ([`detector.md`](detector.md), "The working model"). Its known limits (design §2) are omissions in that detector: Qn09's collector side (the Early effect, unsized), Cn06's return through Qn06's emitter, and the stand-in device models (BC169, and the SFD108 for Dn07).

The C++ lab builds this model (`core/labs/a-type-encoder/`, with its README). Its C1-C6 scores are in [`data/adopted-model-scores.txt`](data/adopted-model-scores.txt), summarised in [`plausibility.md`](plausibility.md), "The adopted model's scores (C++ lab)".

## The diagram

The card has two branches from the filter driver output (tp33). They recombine only at the Output 2 amplifier's summing node. The correction branch reaches that node through pin 8 and pin 7, which the host's record/playback switch S1 joins in record mode. S1 is off the card.

Labels: each block gives its sheet block (`sheet:`) or the vocabulary block of `transcription.md` (`vocab:`), and the acfx lab of design record §6 that implements it (`lab:`). The labs are:

- **filters**: the band filter network;
- **detector**: the detector and rectifier;
- **gain**: the gain element and static curve;
- **summation**: the correction-path summation.

§6 names no lab for the limiter. It goes in **gain** (operator decision, 2026-12-11): it is a static non-linearity in the same band path, ahead of the mixing resistor.

C2 taps are drawn as hexagons. In the C2 fixture, `relDeg` is arg(V(tp33) / V(pin 8)), and `argNOverDDeg` is arg(N/D) at pin 4, with N = T − D and D = pin 4 with every band off.

```mermaid
flowchart LR
  IN["pin 10<br/>card input"] --> LP["Input low-pass<br/>R506 C503 R507 C504, R510 R511 C505 C506<br/>sheet: input_stages<br/>lab: filters"]
  LP -->|tp34| FD["Filter driver<br/>sheet: filter_driver<br/>lab: filters"]
  FD --> TP33{{"tp33<br/>C2 relDeg numerator"}}

  TP33 --> BF1["Band 1 filter<br/>sheet: band1_filter<br/>lab: filters"]
  TP33 --> BF3["Band 3 filter<br/>sheet: band3_filter<br/>lab: filters"]
  TP33 --> BF4["Band 4 filter<br/>sheet: band4_filter<br/>lab: filters"]
  TP33 --> BF2["Band 2 derivation<br/>R280 from tp33, less bands 1 and 3<br/>sheet: band2_derivation<br/>lab: filters"]
  BF1 -->|tp78| BF2
  BF3 -->|tp32| BF2

  BF1 -->|tp78| GE1["Gain element, band 1<br/>vocab: gain element<br/>lab: gain"]
  GE1 --> LM1["Limiter D100 D101 R119 C104 C105<br/>vocab: limiter<br/>lab: gain"]
  LM1 -->|pin B| MX1["R109 11.0K<br/>vocab: summation<br/>lab: summation"]
  LM1 -->|"R125, output"| DT1["Detector + rectifier, band 1<br/>vocab: detector, rectifier<br/>lab: detector"]
  BF1 -->|"R126, input"| DT1
  DT1 -->|"control line tp75"| GE1

  BF2 -->|"pin J / tp51"| GE2["Gain element, band 2<br/>vocab: gain element<br/>lab: gain"]
  GE2 --> LM2["Limiter D200 D201 R219 C204 C205<br/>vocab: limiter<br/>lab: gain"]
  LM2 -->|pin H| MX2["R209 11.3K<br/>vocab: summation<br/>lab: summation"]
  LM2 -->|"R225, output"| DT2["Detector + rectifier, band 2<br/>vocab: detector, rectifier<br/>lab: detector"]
  BF2 -->|"R226, input"| DT2
  DT2 -->|"control line tp48"| GE2

  BF3 -->|tp32| GE3["Gain element, band 3<br/>vocab: gain element<br/>lab: gain"]
  GE3 --> LM3["Limiter D300 D301 R319 C304 C305<br/>vocab: limiter<br/>lab: gain"]
  LM3 -->|pin L| MX3["R309 8.87K<br/>vocab: summation<br/>lab: summation"]
  LM3 -->|"R325, output"| DT3["Detector + rectifier, band 3<br/>vocab: detector, rectifier<br/>lab: detector"]
  BF3 -->|"R326, input"| DT3
  DT3 -->|"control line tp29"| GE3

  BF4 -->|tp14| GE4["Gain element, band 4<br/>vocab: gain element<br/>lab: gain"]
  GE4 --> LM4["Limiter D400 D401 R419 C404 C405<br/>vocab: limiter<br/>lab: gain"]
  LM4 -->|pin R| MX4["R409 9.53K<br/>vocab: summation<br/>lab: summation"]
  LM4 -->|"R425, output"| DT4["Detector + rectifier, band 4<br/>vocab: detector, rectifier<br/>lab: detector"]
  BF4 -->|"R426, input"| DT4
  DT4 -->|"control line tp11"| GE4

  MX1 --> CL["Common line<br/>load G_L 51.4 uS with C530 1500pF<br/>sheet: summation<br/>lab: summation"]
  MX2 --> CL
  MX3 --> CL
  MX4 --> CL
  CL --> ADD["Addition stage<br/>Q530 follower, Q531 inverter, D531 D532 R537 clipper, C533, R535 100<br/>sheet: summation<br/>lab: summation"]
  ADD --> P8{{"pin 8<br/>NR signal; C2 relDeg denominator"}}
  P8 -->|"S1 record link, off card"| P7["pin 7<br/>R544 47K shunt"]
  P7 --> REC["Record input<br/>C540, R542 6.81K into Q540 emitter tp61, R543 12K<br/>Q540 common base<br/>sheet: output2_amplifier<br/>lab: summation"]
  REC -->|"Q540 collector current"| SUM["Output 2 amplifier summing node, Q541 base<br/>Q541-Q542 pair, gain 1 + R548/R547<br/>sheet: output2_amplifier<br/>lab: summation"]
  TP33 -->|"direct branch, R541 10K"| SUM
  SUM --> C541["C541"] --> P4{{"pin 4<br/>card output; C2 argNOverDDeg"}}
```

### Loads each branch sees

| Where | Load | Values | Class |
|---|---|---|---|
| Each Rn09, at the common line | The other three Rn09 (their compressor outputs as voltage sources), plus the line load: Q530's input, C530, and C532-C531 to the clipper node, where D531, D532 and R537 return to Q531's collector (tp60) | R109 11.0K, R209 11.3K, R309 8.87K, R409 9.53K (1%); all four in parallel 2518.4 ohm; C530 1500pF (2%); R537 47K; C531, C532 10 µF | Documented |
| The common line, as one admittance | G_L in parallel with C530. G_L = 51.39 µS (19.46 kohm), fitted to the Simulated full-node figures at 1 kHz | see "The correction sum" | Estimated (fitted to Simulated; [`provenance.md`](provenance.md)) |
| Pin 8, the NR signal output | R535 100 ohm series, R534 47K shunt before it; in record mode it drives pin 7 | R535 100, R534 47K | Documented |
| Pin 7, the record input | R544 ∥ (R542 + re' ∥ R543), with re' = re + (R540 ∥ R545)/(BF + 1) | 6159.4 ohm (re' 284.9 ohm, from the Simulated tp61) | Estimated (VT, BF; tp61 Simulated) |
| The summing node, direct branch | R541 from tp33, the filter driver's output | R541 10K (1%) | Documented |
| The summing node, correction branch | Q540's collector: a current source, high impedance | Q540 BC169C; collector current 137.46 µS per volt at pin 7 | Estimated (VT, BF; tp61 Simulated) |
| The summing node itself | Q541's base: the input of a series-feedback pair, not a virtual earth | gain 1 + R548/R547 = 1.68210 (R548 2.21K, R547 3.24K, 1%) | Derived |

The compressor outputs also carry the FET compensation (Rn22, Rn24) and the detector pick-off (Rn25). Those are inside each band's loop, and `detector.md` covers them.

### Topology checks against the circuit source

Each claim above was read from the sheet files at the audit commit:

- **Two branches, one recombination.** `R541` runs from `tp33` to `output2_amplifier_sum`. `Q540`'s collector is on `output2_amplifier_sum`, its emitter on `tp61`. `R542` joins `tp61` to `output2_amplifier_record_coupled`, and `C540` joins that net to `pin_7`. On the sheet, `tp33` drives the filter driver's own load and output (R526, C522 to pin 6), the four band filters (C480, C380, R280, R180), R541 and the meter amplifier (C580). Of these, only the band filters lead into the correction branch, and only R541 reaches the summing node. The summing node also runs to the oscillator's switch, which is not carried (`OUTPUT2_AMPLIFIER` comment); with Dolby Tone off it does not take part.
- **Correction branch to pin 8.** Each `Rn09` runs from `summation_common_line` to its compressor output (`pin_b`, `pin_h`, `pin_l`, `pin_r`). `Q530`'s base is on `summation_common_line` and its emitter is `tp59`. `C533` runs from `tp59` to `summation_output`, and `R535` from there to `pin_8`. `Q531` (base through `R531` from `tp59`) has its collector on `tp60`, and `R537` joins `tp58` to `tp60`.
- **Recombination to pin 4.** `Q541`'s base is `output2_amplifier_sum`. `Q542`'s collector is `tp62`, and `C541` runs from `tp62` to `pin_4`.
- **Limiter placement.** `Cn05` runs from `compressor_bandn_output_base` (Qn05's base) to the limiter coupling junction, `Cn04` from there to the limiter test point. `Rn19` returns that test point to ground. `Dn00` (anode at ground) and `Dn01` (anode at the test point) clamp it. So the limiter acts at Qn05's base, ahead of the follower that drives Rn09.
- **Detector loop.** `Rn25` runs from the compressor output and `Rn26` from the compressor input to the detector mix. The rectifier's integrator drives the control line, which feeds the FET gates through `Rn04` and the `Rn10`-`Rn13` divider.
- **Band 2.** `band2_derivation` takes `tp33` (through R280), `tp78` and `tp32` and gives `pin_j` and `tp51`.

## The limiter

**Circuit.** The make-up amplifier's output drives Qn05's base through Rn20 (10K, 1%). From that base, Cn05 and Cn04 (10 µF each, in series) couple to the limiter node. Rn19 (47.5K, 1%) returns that node to ground. Dn00 and Dn01 (1N914) clamp it in each direction. Rn19, Rn20, Cn04, Cn05 and the Dn00/Dn01 types are the same in every band; the report script checks all of them and throws if not.

**Model: a static clipper.** In band, the capacitor pair is a short. The base node then sees a Thevenin source:

- Vth = v_amp · Rn19 / (Rn20 + Rn19) = 0.82609 · v_amp;
- Rth = Rn20 ∥ Rn19 = 8260.9 ohm.

The node voltage v solves (Vth − v) / Rth = I_D(v) − I_D(−v), where I_D is the 1N914 stand-in's forward current with its series resistance (1N914.IS 4.352e-9 A, N 1.906, RS 0.6458 ohm; VT 25.865 mV at 300.15 K). Qn05 follows v, so the compressor output is v.

**Knee.** The knee is where the diode pair's incremental conductance equals 1/Rth, so the incremental gain dv/dVth has fallen to half its small-signal value. The large-signal ratio v/Vth there is still 0.878. From the report:

| Quantity | Value |
|---|---|
| Node voltage at the knee | 0.3561 V |
| Pair current at the knee | 5.968 µA |
| Vth at the knee | 0.4054 V |
| Make-up amplifier output at the knee | 0.4908 V |

| v_amp (V) | Vth (V) | node (V) | node / Vth |
|---|---|---|---|
| 0.10 | 0.0826 | 0.0824 | 0.9978 |
| 0.40 | 0.3304 | 0.3108 | 0.9405 |
| 0.60 | 0.4957 | 0.3925 | 0.7919 |
| 1.00 | 0.8261 | 0.4556 | 0.5515 |
| 2.00 | 1.6522 | 0.5111 | 0.3093 |
| 5.00 | 4.1304 | 0.5674 | 0.1374 |

These voltages are instantaneous, not RMS.

**Class: Estimated.** The diode model is a stand-in, VT assumes 300.15 K, and Qn05's base current is neglected.

**Where its input comes from.** The gain-stage sweep (`gain-stage-sweep-request.md`) is measured at the compressor output inside the card. Its small-signal gain therefore already includes the Rn19 load: the 0.82609 divider. The block model takes the gain law's output as Vth and applies only the clipper's non-linearity to it, so the divider is not applied twice. The sweep's top input levels may reach the knee. The gain-law fit must then either keep those points out or fit through this clipper. That choice belongs to the gain-law section.

**DC offset.** The limiter node sits near 0 V only through Rn19. In the audio-circuits card model, the U33 leakage additions put it at 15.7 mV, and the stabilisation sweep moves it by 0.145 V (`transcription-simulated.md`, "Band 3 compressor fixture, operating point"). The clipper above is centred on 0 V; it carries no such offset.

## The two sums

### The correction sum (common line, Q530's base)

Take each compressor output as an ideal voltage source v_n. The common line is then

v_line = Σ_on G_n · v_n / (Σ_on G_n + Y_L), with G_n = 1 / Rn09.

The sum runs over the bands that are on, and Y_L is the line's own load.

**Resistive weights (Derived; Y_L = 0).** Σ G = 0.39708 mS with all four bands, and 0.21767 mS with bands 3 and 4 only.

| Band | Stock weight | Bands 1-2 off |
|---|---|---|
| 1 | 0.22895 | off |
| 2 | 0.22287 | off |
| 3 | 0.28392 | 0.51793 |
| 4 | 0.26426 | 0.48207 |

The rise is 5.221 dB for bands 3 and 4. This matches the audio-circuits lift check, 5.22 dB (`transcription-simulated.md`, "Lift check").

**The line load (Estimated: fitted to Simulated).** The line's own load is an aggregate: Q530's input, C530, and C532-C531 into the clipper node, where R537 returns to Q531's inverted collector signal. Q530's input impedance and the R537 return both depend on transistor gains that the card values carry only as stand-ins. So the load is not built up part by part here. One conductance G_L is fitted instead, to the audio-circuits full-node run. That run has Q530, C530, C532-C531, the clipper, R537 and Q531 on the line, with every compressor output held by an ideal source (`transcription-simulated.md`, "Lift at the full summing node").

G_L is fitted with C530 in the admittance, Y_L = G_L + jωC530, to each band's 1 kHz stock figure: |G_n / (Σ G + Y_L)| = the Simulated ratio.

| Band | Simulated stock, 1 kHz | Fitted G_L |
|---|---|---|
| 3 | 0.25133 | 51.397 µS |
| 4 | 0.23393 | 51.386 µS |

The two bands agree. The mean, **G_L = 51.391 µS (19.459 kohm)**, is used throughout.

Against the rest of the Simulated table (report, "Model against the Simulated full-node table"):

| Band | Hz | Model stock | Simulated stock | Model off | Simulated off | Model rise | Simulated rise |
|---|---|---|---|---|---|---|---|
| 3 | 1000 | 0.25133 (fit residual) | 0.25133 | 0.41875 | 0.41875 | 4.434 dB | 4.434 dB |
| 3 | 9000 | 0.24701 | 0.24699 | 0.39962 | 0.39952 | 4.179 dB | 4.177 dB |
| 3 | 20000 | 0.23175 | 0.23166 | 0.34317 | 0.34287 | 3.410 dB | 3.406 dB |
| 4 | 1000 | 0.23393 (fit residual) | 0.23393 | 0.38975 | 0.38975 | 4.434 dB | 4.434 dB |
| 4 | 9000 | 0.22990 | 0.22988 | 0.37195 | 0.37185 | 4.179 dB | 4.177 dB |
| 4 | 20000 | 0.21570 | 0.21561 | 0.31941 | 0.31913 | 3.410 dB | 3.406 dB |

The 1 kHz stock cells are fit residuals: G_L was fitted there, and they support no agreement claim. The band-off cells and the 9 and 20 kHz cells were not fitted. The band-off weights match to five places at 1 kHz, and the rise is within 0.004 dB at 20 kHz.

**Proposal for the summation lab.** Model the line as G_n weights over Σ_on G_n + G_L + sC530, with G_L = 51.391 µS. The C530 term is one first-order section per band-mask state.

What this rests on:

- G_L is a fit to two Simulated numbers, so it inherits their conditions: ideal compressor outputs, the BC414B stand-in for Q530 and Q531, and the U33 leakage resistors. Those resistors move the line response by up to 0.041 dB and the rise by 0.023 dB (`transcription-simulated.md`, "Summing-node AC response").
- It fits magnitude only. The phase of the line against the Simulated node was not compared here; C2 checks it whole-path in Task 9.
- The addition stage's overshoot clipper (D531, D532) is small-signal here. Its large-signal action is not modelled in this section.

### The addition stage (common line to pin 8 and pin 7)

**Circuit** (`SUMMATION`, `OUTPUT2_AMPLIFIER`):

- Q530 (BC168) follows the common line, with its emitter at tp59. Its only DC emitter path is R531 (10K) into Q531's base network; C533 blocks DC to the output.
- Q531 (BC168) is a shunt-feedback inverter:
  - R531 runs from tp59 to its base;
  - R532 (15K) runs from its collector (tp60) back to the base;
  - R533 (909) runs from the base to ground;
  - R530 (3.3K) is the collector load from 18 V.
- R537 (47K) joins tp60 to the clipper node tp58, and C531 and C532 (10 µF each, in series) couple that node back to the common line. D531 and D532 sit across R537.
- C533 (33 µF) couples tp59 to the output net. R534 (47K) shunts that net, and R535 (100) runs on to pin 8.
- In record mode, S1 (an ideal closed contact) joins pin 8 to pin 7. There, R544 (47K) shunts the node, and C540 and R542 lead into Q540's emitter (tp61, R543 to ground), whose input resistance is re' (see "The output sum").

**Bias** (Estimated: by formula from card values, the Simulated operating point and the Estimated BC168.BF and VT). Two KCL equations, at tp60 and at Q531's base, are linear in Q531's base voltage and collector current:

- (18 V − tp60) / R530 = Ic + (tp60 − vb) / R532 + (tp60 − tp58) / R537;
- (tp59 − vb) / R531 + (tp60 − vb) / R532 = vb / R533 + Ic / BF.

The inputs are the Simulated tp59, tp60 and tp58 and BC168.BF = 400 (Estimated stand-in, added to the card values for this). The DC current in D531/D532 is neglected (13 mV across them).

At the summing-fixture operating point, this gives Q531 base 0.6796 V, Ic 4.0927 mA, gm 158.23 mS and rπ 2527.9 ohm. It gives Q530 Ie = (tp59 − vb) / R531 = 0.5493 mA, so re = 47.08 ohm.

**Transfer** (Estimated, through the bias above). The small-signal network above is solved by nodal analysis with the common line as the driven node:

- Q530 is a conductance 1/re from the line to tp59.
- Q531 is rπ to ground plus a current source gm·v_b.
- The capacitors are ideal.
- Transistor capacitances and output resistances are neglected.
- The common line's own load (C530, Q530's input, R537's return) is in G_L above, so it does not enter this transfer.

Record mode, summing-fixture operating point (report, "Addition stage"):

| Hz | tp59 / line | pin 8 / line | pin 8 phase | Correction branch at the sum | Its phase |
|---|---|---|---|---|---|
| 20 | −0.113 dB | 0.96707 (−0.291 dB) | +2.319 deg | 1.32105 | +8.724 deg |
| 50 | −0.114 dB | 0.97052 | +0.938 deg | 1.33274 | +3.509 deg |
| 100 | −0.114 dB | 0.97102 | +0.470 deg | 1.33444 | +1.756 deg |
| 200 | −0.114 dB | 0.97115 | +0.235 deg | 1.33487 | +0.878 deg |
| 1000 | −0.114 dB | 0.97119 (−0.254 dB) | +0.047 deg | 1.33500 | +0.176 deg |
| 5000 | −0.114 dB | 0.97119 | +0.009 deg | 1.33501 | +0.035 deg |
| 20000 | −0.114 dB | 0.97119 | +0.002 deg | 1.33501 | +0.009 deg |

"Correction branch at the sum" is α · v(tp61)/re' · R541 per volt on the common line. That is the branch's weight at the Output 2 summing node against the direct branch's 1, and it includes C540's high-pass.

The loss splits into two parts:

- **Follower, 0.987.** Q530's re of 47 ohm works against an emitter load of R531 into Q531's shunt-feedback input, in parallel with the output network.
- **Divider, 0.984.** R535 works against the 6159.4 ohm pin-7 load, with R534 across it.

The phase lead below 100 Hz comes from C533 and C540. At the sum it reaches +8.7 deg at 20 Hz. C2's relDeg and argNOverDDeg see this lead at their low end.

**Against Simulated** (1 kHz, record). The derivation was run at each operating point audio-circuits records:

| Operating point | tp59 / tp60 / tp58 (V) | Computed pin 8 / line | Simulated pin 8 / line | Difference |
|---|---|---|---|---|
| Summing fixture (`transcription-simulated.md`, "Lift at the full summing node") | 6.173 / 3.807 / 3.82 | 0.97119 | none recorded | - |
| Original fit (`encoder-bias-diagnostic.md`, "Fitted values", "Original fit") | 6.756 / 2.993 / 3.012 | 0.97240 | 1.4450 / 1.4867 = 0.97195 | +0.05% (0.004 dB) |
| Refit card (`encoder-bias-diagnostic.md`, "Fitted values", "Refit card") | 6.948 / 2.725 / 2.746 | 0.97275 | none recorded | - |

The original-fit row is a like-for-like check: the same network, its own operating point, and a Simulated routing figure the derivation was not fitted to. The derivation matches it within 0.004 dB.

The earlier cited ratio, 0.06325 / 0.06686 = 0.946 (encoder composition, placeholder AOT values), is not comparable. In that network the common line sat at 3.06 V DC and tp60 at 8.90 V (`encoder-bias-diagnostic.md`, "Readings"), far from the card's operating point.

**Proposal for the summation lab.** Use the derived transfer at the refit card's operating point (the card C1-C6 measure). That is 0.97275 in band, with the C533/C540 high-pass phase as tabulated. Classes:

- **Estimated** ([`provenance.md`](provenance.md)): computed from card values and the Simulated operating point, with BC168.BF, BC169.BF and VT Estimated.

The sensitivity to the operating point is small: the three rows span 0.16%.

### The output sum (Output 2 amplifier, Q541's base)

**Circuit.**

- The direct branch enters through R541 (10K, 1%) from tp33.
- The correction branch enters as Q540's collector current. Q540 is common-base: R540 (47K, to the 10 V rail) and R545 (10K, to ground) bias its base, and its emitter (tp61) has R543 (12K) to ground. Pin 7 drives the emitter through C540 and R542 (6.81K, 1%).
- Nothing bypasses Q540's base (`output2_amplifier_record_base` carries only R540, R545 and the base). So the base sees Rb = R540 ∥ R545 = 8245.6 ohm, and the emitter looks into re' = re + Rb / (BF + 1).
- Q541-Q542 is a series-feedback pair, gain 1 + R548/R547. Its input, the summing node, is a voltage node, not a virtual earth.

**Weights.** Let Z be the node's impedance to ground: R541 in parallel with Q541's base and Q540's collector, both high. Then

v_sum = Z · (v33 / R541 + g_rec · v7).

Against the direct branch's 1, the record branch's weight is g_rec · R541, whatever Z is. In band C540 is a short, so

g_rec = α · R543 / (R543 + re') / (R542 + re' ∥ R543), with re' = VT / Ie + Rb / (BF + 1), Ie = V(tp61) / R543, α = BF / (1 + BF).

| Step | Value | Class |
|---|---|---|
| Idealised weight R541 / R542 (re' = 0, α = 1, R543 open) | 1.46843 | Derived |
| Ie = 1.174 V / 12K (tp61 Simulated: `transcription-simulated.md`, "Output 2 amplifier", "Operating point") | 97.83 µA | Simulated |
| re = VT / Ie | 264.4 ohm | Estimated (VT) |
| Rb / (BF + 1) = 8245.6 / 401 | 20.56 ohm | Estimated (BF) |
| re' = re + Rb / (BF + 1) | 284.9 ohm | Estimated |
| α, from BC169.BF = 400 (the stand-in model's BF) | 0.99751 | Estimated |
| g_rec | 137.461 µS | Estimated |
| **Record weight g_rec · R541** | **1.37461** | Estimated ([`provenance.md`](provenance.md)) |
| Simulated weight: (pin 7 → pin 4) / (tp33 → pin 4) at 1 kHz = 2.2908 / 1.6739 | 1.36854 | Simulated |

The derived weight is 0.44% above the Simulated one (0.038 dB). Both branches then pass through the pair's gain:

- 1.68210 Derived for the direct branch, against 1.6739 Simulated (−0.49%);
- C541 couples the result to pin 4.

Both branches are in phase at the node. A rise at Q540's emitter lowers the current it sinks from the node, and the Simulated record path reads +0.11 deg at 1 kHz. C540 against R542 + re' ∥ R543 alone has a 2.245 Hz corner. The phase it adds with its real source is in the addition-stage table above.

**Proposal for the summation lab.** Use the output sum

pin 4 = A · (v33 + w_rec · v7), with A = 1.68210 and w_rec = 1.37461.

v7 comes from the common line through the addition stage above. Check both A and w_rec, whole-path, against C1/C2 in Task 9.

The 0.44% gap to the Simulated weight is recorded here and not corrected. Unlike G_L, w_rec is fully derivable from card values and one operating-point voltage. Fitting it to the Simulated figure would replace a derivation with a fit. G_L is fitted only because the line's aggregate load is not derivable from card values without the transistor models the card does not carry.

## The band-off rule

**Rule (decision record, operator decision 5; Estimated).** A band is switched off by removing its mixing resistor Rn09 from the common line at Q530's base. Its compressor still runs. The rule applies the same way to every non-reference band combination (design record §5a).

In the block model:

- The off band's term leaves the correction sum. Its G_n also leaves the denominator, so every band still on gets a larger weight, by (Σ_all G + Y_L) / (Σ_on G + Y_L). This is the summing-node rise, and the rule keeps it.
- The off band's filter, gain element, limiter and detector loop keep running. Its output still reaches its edge pin (B, H, L or R), and its detector still reads it through Rn25.
- With Rn09 gone, Qn05's emitter loses one load. With the follower taken as ideal, nothing in the band's loop changes.
- A plain mute of the band's correction signal is not used, because it would drop the rise (`decision.md`, item 5).

**Size of the rise (bands 1-2 off).** These are figures for the line weights alone; the compressor outputs themselves do not change.

| Model | 1 kHz | 9 kHz | 20 kHz |
|---|---|---|---|
| Resistive, Rn09 only (Derived) | 5.221 dB | 5.221 dB | 5.221 dB |
| G_L + sC530 (Estimated, G_L fitted to Simulated) | 4.434 dB | 4.179 dB | 3.410 dB |
| Full summing node (Simulated) | 4.434 dB | 4.177 dB | 3.406 dB |

The block model uses the second row.

**Transitions.** The band mask is a topology-affecting parameter. It changes the correction sum's weights and its C530 pole together. Design record §6b requires the mask and its weights to latch as one configuration at a block boundary, with a defined transition. The mechanism is the Milestone 2 builder's.

## The studio trick

**Studio trick (estimated)** is the off rule applied to bands 1 and 2: R109 and R209 are removed, and bands 3 and 4 stay on (decision record, operator decision 4).

- It is modelled as the traced circuit change of the R109/R209 lift, with the band 3/4 rise at the shared summing node kept.
- The band 1 and band 2 compressors still run, with their outputs only on pins B and H.
- The rise is the "G_L + sC530" row above: 4.434 dB at 1 kHz, falling to 3.410 dB at 20 kHz.
- Class: **Estimated**. The historical modification is not established. The best-supported variant is the lift of one lead of R109 and R209 with no links (`docs/cat22/modification.md`, at the audit commit). Its label is "Studio trick (estimated)", and it is not a hardware-reference preset (design record §5a).
- C2's studio-trick row (±2 deg, from 252 Hz) and the other curves' studio-trick configurations are this rule.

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
- Every derived figure comes from `tools/a-type-encoder-research/scripts/block-model-report.ts`, written to [`data/block-model-report.txt`](data/block-model-report.txt). The code is `src/summation.ts` and `src/limiter.ts`, tested by `test/block-model.test.ts`.
- Each figure names its evidence class: Documented (printed on the sheet), Derived (by formula from the stated inputs), Simulated (an audio-circuits ngspice run, cited by path) or Estimated.

No fixture (C1-C6) was used to derive or tune anything here.

## The diagram

The card has two branches from the filter driver output (tp33). They recombine only at the Output 2 amplifier's summing node. The correction branch reaches that node through pin 8 and pin 7, which the host's record/playback switch S1 joins in record mode. S1 is off the card.

Labels: each block gives its sheet block (`sheet:`) or the vocabulary block of `transcription.md` (`vocab:`), and the acfx lab of design record §6 that implements it (`lab:`). The labs are:

- **filters**: the band filter network;
- **detector**: the detector and rectifier;
- **gain**: the gain element and static curve;
- **summation**: the correction-path summation.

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

  MX1 --> CL["Common line<br/>load G_L 51.5 uS with C530 1500pF<br/>sheet: summation<br/>lab: summation"]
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
| The common line, as one admittance | G_L in parallel with C530. G_L = 51.49 µS (19.42 kohm), implied by the Simulated full-node figures at 1 kHz | see "The correction sum" | Derived from Simulated |
| Pin 8, the NR signal output | R535 100 ohm series, R534 47K shunt before it; in record mode it drives pin 7 | R535 100, R534 47K | Documented |
| Pin 7, the record input | R544 ∥ (R542 + re ∥ R543) | 6144.6 ohm (re 264.4 ohm from the Simulated tp61) | Derived |
| The summing node, direct branch | R541 from tp33, the filter driver's output | R541 10K (1%) | Documented |
| The summing node, correction branch | Q540's collector: a current source, high impedance | Q540 BC169C; collector current 138.07 µS per volt at pin 7 | Derived |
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

**Circuit.** The make-up amplifier's output drives Qn05's base through Rn20 (10K, 1%). From that base, Cn05 and Cn04 (10 µF each, in series) couple to the limiter node. Rn19 (47.5K, 1%) returns that node to ground. Dn00 and Dn01 (1N914) clamp it in each direction. The values are the same in every band; the report script checks this and throws if not.

**Model: a static clipper.** In band, the capacitor pair is a short. The base node then sees a Thevenin source:

- Vth = v_amp · Rn19 / (Rn20 + Rn19) = 0.82609 · v_amp;
- Rth = Rn20 ∥ Rn19 = 8260.9 ohm.

The node voltage v solves (Vth − v) / Rth = I_D(v) − I_D(−v), where I_D is the 1N914 stand-in's forward current with its series resistance (1N914.IS 4.352e-9 A, N 1.906, RS 0.6458 ohm; VT 25.865 mV at 300.15 K). Qn05 follows v, so the compressor output is v.

**Knee.** The knee is where the diode pair's incremental conductance equals 1/Rth, so the incremental gain v/Vth has fallen to half. From the report:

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

**The line load (Derived from Simulated).** audio-circuits simulated the full summing node: Q530, C530, C532-C531, the clipper, R537 and Q531 on the line, with every compressor output held by an ideal source (`transcription-simulated.md`, "Lift at the full summing node"). Inverting the formula on its 1 kHz stock figures gives G_L:

| Band | Simulated stock | Implied G_L | Predicted off | Simulated off |
|---|---|---|---|---|
| 3 | 0.25133 | 51.50 µS | 0.41885 | 0.41875 |
| 4 | 0.23393 | 51.48 µS | 0.38985 | 0.38975 |

The two bands give the same G_L, 51.49 µS (19.42 kohm). That value predicts the band-off figure within 0.03%.

Adding C530 in parallel (Y_L = G_L + jωC530) reproduces the frequency dependence. At 9 and 20 kHz the model gives a rise of 4.178 and 3.409 dB, against Simulated 4.177 and 3.406 dB. Every weight in that table is within 0.0003 of the Simulated one (report, "Line admittance model").

**Proposal for the summation lab.** Model the line as G_n weights over Σ_on G_n + G_L + sC530, with G_L = 51.49 µS. The C530 term is one first-order section per band-mask state.

What this rests on:

- G_L is a fit to two Simulated numbers, so it inherits their conditions: ideal compressor outputs, the BC414B stand-in for Q530 and Q531, and the U33 leakage resistors. Those resistors move the line response by up to 0.041 dB and the rise by 0.023 dB (`transcription-simulated.md`, "Summing-node AC response").
- It fits magnitude only. The phase of the line against the Simulated node was not compared here; C2 checks it whole-path in Task 9.
- The addition stage's overshoot clipper (D531, D532) is small-signal here. Its large-signal action is not modelled in this section.

The gain from the common line to pin 8 (Q530 follower, C533, R535) is not derived here. The encoder composition gives pin 8 / common line = 0.06325 / 0.06686 in record mode, with placeholder AOT values (`transcription-simulated.md`, "Encoder composition"). Task 9's whole-path check covers it.

### The output sum (Output 2 amplifier, Q541's base)

**Circuit.**

- The direct branch enters through R541 (10K, 1%) from tp33.
- The correction branch enters as Q540's collector current. Q540 is common-base: R540 and R545 bias its base, and its emitter (tp61) has R543 (12K) to ground. Pin 7 drives the emitter through C540 and R542 (6.81K, 1%).
- Q541-Q542 is a series-feedback pair, gain 1 + R548/R547. Its input, the summing node, is a voltage node, not a virtual earth.

**Weights.** Let Z be the node's impedance to ground: R541 in parallel with Q541's base and Q540's collector, both high. Then

v_sum = Z · (v33 / R541 + g_rec · v7).

Against the direct branch's 1, the record branch's weight is g_rec · R541, whatever Z is. In band C540 is a short, so

g_rec = α · R543 / (R543 + re) / (R542 + re ∥ R543), with re = VT / Ie, Ie = V(tp61) / R543, α = BF / (1 + BF).

| Step | Value | Class |
|---|---|---|
| Idealised weight R541 / R542 (re = 0, α = 1, R543 open) | 1.46843 | Derived |
| Ie = 1.174 V / 12K (tp61 from `transcription-simulated.md`, "Output 2 amplifier", "Operating point") | 97.83 µA | Derived from Simulated |
| re = VT / Ie | 264.4 ohm | Derived (VT Estimated) |
| α, from BC169.BF = 400 (the stand-in model's BF) | 0.99751 | Estimated |
| g_rec | 138.074 µS | Derived |
| **Record weight g_rec · R541** | **1.38074** | Derived |
| Simulated weight: (pin 7 → pin 4) / (tp33 → pin 4) at 1 kHz = 2.2908 / 1.6739 | 1.36854 | Simulated |

The derived weight is 0.89% above the Simulated one. Both branches then pass through the pair's gain:

- 1.68210 Derived for the direct branch, against 1.6739 Simulated (−0.49%);
- C541 couples the result to pin 4.

Both branches are in phase at the node. A rise at Q540's emitter lowers the current it sinks from the node, and the Simulated record path reads +0.11 deg at 1 kHz. C540 with R542 + re puts a 2.250 Hz high-pass corner on the record branch.

**Proposal for the summation lab.** Use the output sum

pin 4 = A · (v33 + w_rec · v7), with A = 1.68210 and w_rec = 1.38074.

Then check both A and w_rec, whole-path, against C1/C2 in Task 9. The 0.89% gap to the Simulated weight is 0.077 dB on the correction branch. It is recorded here and not corrected: correcting it would mean fitting to a Simulated figure.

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
| G_L + sC530 (Derived from Simulated) | 4.433 dB | 4.178 dB | 3.409 dB |
| Full summing node (Simulated) | 4.434 dB | 4.177 dB | 3.406 dB |

The block model uses the second row.

**Transitions.** The band mask is a topology-affecting parameter. It changes the correction sum's weights and its C530 pole together. Design record §6b requires the mask and its weights to latch as one configuration at a block boundary, with a defined transition. The mechanism is the Milestone 2 builder's.

## The studio trick

**Studio trick (estimated)** is the off rule applied to bands 1 and 2: R109 and R209 are removed, and bands 3 and 4 stay on (decision record, operator decision 4).

- It is modelled as the traced circuit change of the R109/R209 lift, with the band 3/4 rise at the shared summing node kept.
- The band 1 and band 2 compressors still run, with their outputs only on pins B and H.
- The rise is the "G_L + sC530" row above: 4.433 dB at 1 kHz, falling to 3.409 dB at 20 kHz.
- Class: **Estimated**. The historical modification is not established. The best-supported variant is the lift of one lead of R109 and R209 with no links (`docs/cat22/modification.md`, at the audit commit). Its label is "Studio trick (estimated)", and it is not a hardware-reference preset (design record §5a).
- C2's studio-trick row (±2 deg, from 252 Hz) and the other curves' studio-trick configurations are this rule.

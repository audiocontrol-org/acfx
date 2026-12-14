# A-type encoder: the detector's omitted elements as variants — design

Status: proposed, for the operator's approval.
Parent: the detector-stages comparison (plan `2026-12-13-a-type-encoder-detector-stages-comparison.md`; report `docs/a-type-encoder/research/data/detector-stages-comparison.txt`; open-questions.md A1-A3, "Since compared (detector stages)").

## 1. Intent

The detector-stages comparison sized, from the card, four elements the model leaves out. In band 2 at −40 dBV their gain effects are:

| Element | Gain effect | Where the comparison gives it |
|---|---|---|
| Qn09's Vbe rising with current (the follower's transfer) | +0.6031 dB | R3 |
| The control-line leak (Rn10 + Rn11 ∥ Rn12 to ground) | +0.4307 dB | R3 |
| The anode-bias path (Rn33/Rn34, through Cn08/Cn09) | +0.1677 dB (increment) | R2 |
| Qn09's base current | +0.0609 dB | R3 |

Band 2's excess under the gain-corrected exponential variants is +0.47 to +0.63 dB. The four sizes add to more than that, but each was carried at the card's own transfer ratios, one at a time, so in the closed loop they need not add. This design adds all four elements to the model and reruns the three comparisons, to find out whether band 2's excess closes, and stage by stage where the change lands.

**Operator decisions, 2026-12-14:**
- elements: all four;
- how: as new variants. Each of the six detector variants gets a counterpart with the elements. The block model and every committed figure stay as they are;
- reruns: the C3 sensitivity, the control-voltage comparison and the detector-stages comparison;
- rest frame: the zero-signal rest stays mapped onto the gain law's baselineControlV. The elements act on departures from rest;
- Qn09's parameters: the BC169 stand-in's NF and IS are vendored from audio-circuits beside the BF already vendored.

## 2. Non-goals

- No variant is adopted, and no parameter is tuned or fitted to any outcome. The new variants are sensitivities, as the six are.
- The block model's own figures (C1-C6 in `plausibility-report.txt`) do not change. Only the fingerprint and run-time lines do.
- The absolute control-voltage offset (detector.md, "Absolute control-voltage offset") stays open. The rest frame keeps it out of these readings.

## 3. The elements

Each is stated in absolute volts first, then in the model's frame. The model's voltages are relative to its zero-signal rest, and the rest is mapped onto baselineControlV (block-model.md). The card's absolute rest values give each element's operating point at rest. Any constant drop an element carries at rest is absorbed into the mapping. Anything that changes with signal enters the step.

### 3.1 Control-line leak

- **Circuit.** Rn10 (2.7 M, Documented) to the FET gate, and Rn11 ∥ Rn12 (Estimated, fitted, per band) from the gate to ground. The leak is the line's conductance to ground, G_L = 1/(Rn10 + Rn11 ∥ Rn12). Cn06 is still returned to Qn06's emitter, taken as AC ground, as now.
- **Effect.** Rn40 and the leak make a divider: the line's DC follows tp65 by R_L/(R_L + Rn40) (detector.md predicts 0.983), and the slow τ shortens by about 1.7%.
- **Frame.** At rest the leak draws baselineControlV·G_L through Rn40. That leaves a constant drop across Rn40, d₀ = Rn40·baselineControlV·G_L (about 50 mV), between tp65 and the line. In the relative frame tp65's rest therefore sits d₀ above the line's. The attack diodes (Dn06-Dn07) and the release diode (Dn08) see the absolute difference tp65 − line, so their conduction conditions carry d₀. Increments follow the linear leak exactly.

### 3.2 Qn09: Vbe rising with current, and its base current

- **Circuit.** Qn09 (BC169C on the drawing, the BC169 stand-in's parameters) follows tp66 into tp65. Its emitter feeds Rn38 to ground, Rn39 from 9.1 V, and Rn40 toward the line.
- **Law.** Emitter current I_E ≥ 0, with Vbe = NF·V_T·ln(1 + I_C/IS) and I_C = BF/(BF + 1)·I_E. The base draws I_B = I_E/(BF + 1) from tp66.
- **Frame.**
  - The rest emitter current I_E0 is set by the emitter network at the rest voltages: tp65's absolute rest, the leak and the Rn38/Rn39 divider. The rest Vbe(I_E0) is absorbed into the mapping, as the constant Vbe is now. In the step, tp65 = tp66 − (Vbe(I_E) − Vbe(I_E0)). Given NF, this increment depends on IS only through ln(1 + I_C/IS), which for I_C ≫ IS is the ratio I_E/I_E0.
  - The base current at rest, I_B0, flows through Rn36 at rest. Its drop is constant and absorbed. In the step, tp66's node takes I_B − I_B0 as an extra current (KCL at tp66).
- **Cut-off.** Two regions remain, as now:
  - active: I_E > 0, with Vbe from the law. Vbe falls smoothly toward 0 as I_E does, so the follower softens before it cuts off. The present model has it hold a constant Vbe right up to cut-off;
  - cut off: I_E = 0, entered when the network would pull tp65 to or above tp66 − Vbe(0⁺). tp65 is then the network's value, as the present cut-off region gives it.

  The exponential integrator (`detector-exp-integrator.ts`) already solves its diodes by Newton per step. Qn09's active region joins that solve.
- **Coupling.** The base current couples the pre-integrator to the integrator. The two are solved together in one step, with no one-sample lag, so that adding the elements changes no figure through a timing approximation.
- **Under the PWL variants.** Qn09 is exponential in every new variant, including the PWL counterparts. It is a transistor, not one of the diodes the PWL law approximates. The PWL counterparts change only by the four elements.

### 3.3 The anode-bias path

- **Circuit.** The splitter's emitter drives Dn03's anode through Cn09, and its collector drives Dn02's anode through Cn08 (10 µF each). Rn33 and Rn34 (6.8 K) bias the anodes from 3.8 V. The diodes' cathodes meet at tp67.
- **Effect.** All of the rectifier's DC current then flows through Rn33/Rn34, each carrying only its own diode's share, so each anode's DC falls with the rectified current. Cn08/Cn09 charge over τ ≈ Rn33·Cn08 = 68 ms, so the 2 s runs settle (about 29 τ).
- **Model.** The two diodes are no longer one source |a| behind r_02. Each anode is its own node with its own capacitor state: a_k = (drive_k through C_k) with Rn33 or Rn34 to the rail, and diode k from a_k to tp67. The drives are +a and −a, the splitter's two outputs, as the model takes them now. The diode laws are the variant's: PWL or exponential.
- **Frame.** At rest each anode sits at 3.8 V less Rn33 times its diode's rest current. That drop (2.7234 mV in bands 1-2, from the card's own columns) is absorbed. The increment follows the circuit.

## 4. Parameters

| Parameter | Value | Class | Source |
|---|---|---|---|
| Rn10, Rn11, Rn12 | per band | Documented (Rn10), Estimated (Rn11, Rn12, fitted) | `card-values.json` (already vendored) |
| Rn33, Rn34, Cn08, Cn09 | 6.8 K, 10 µF | Documented | `card-values.json` (already vendored) |
| BC169.BF | 400 | Estimated | `card-values.json` (already vendored) |
| BC169.NF | 0.9955 | Estimated | audio-circuits `lib/sim/models/BC169.spice` (new) |
| BC169.IS | 1.8e-14 A | Estimated | audio-circuits `lib/sim/models/BC169.spice` (new) |

- NF and IS are added through `src/audit-models.ts` (the BC169 entry's params) and `scripts/build-card-values.ts`, at the audit commit a53fdee5 that `card-values.json` already names. `BC169.spice` is unchanged between a53fdee5 and audio-circuits' current HEAD.
- The stand-in's limits carry over: it is Zetex's BC414B parameter set, and the drawing prints BC169C. No claim rests on the absolute Vbe.

## 5. Variants

Six new variants, one per existing variant, each with the existing options plus `detectorElements: "card"`:

| New id | Base |
|---|---|
| block-model-with-elements | block-model |
| gain-corrected-with-elements | gain-corrected |
| exponential-rectifier-with-elements | exponential-rectifier |
| gain-corrected-exponential-rectifier-with-elements | gain-corrected-exponential-rectifier |
| exponential-all-with-elements | exponential-all |
| gain-corrected-exponential-all-with-elements | gain-corrected-exponential-all |

Each has its own run caches. With no `detectorElements` option, every existing variant gives bit-identical output (tested by frozen copies, as Task 2 of the detector-stages plan did).

## 6. What is rerun and how it reads

- **C3 sensitivity** (`detector-sensitivity-report.txt`): the stock mean error per band and level under all twelve variants, beside each base. The rules are C3's, unchanged.
- **Control-voltage comparison** (`control-voltage-comparison.txt`): comparisons (i)-(iv) under all twelve. The rules are unchanged. (i) is unchanged by construction under the rest frame.
- **Detector-stages comparison** (`detector-stages-comparison.txt`):
  - (C) under all twelve variants. The three transfer ratios that were 1 by construction are no longer 1 under the new variants. Under them, the ratios read by decision 4's (C) rule, as the rectifier efficiency does.
  - R2 gains the anode-bias replay (option 8(b) of the previous plan): each law with and without the path. The anode-bias increment printed beside each row is then tested rather than estimated.
  - R3 becomes a test under the new elements. The follower and leak are driven by the card's own tp66, and tp65 and the line are set beside the card's under decision 4's stage rule (0.25 dB). Without the elements, R3 stays as now: sizes, not readings.
- **The rules.** Decision 4 of the previous plan applies unchanged, except where this design says a row now reads. The new readings (R3, the (C) ratios) are proposals for the operator in the plan, not settled here.

Cost: the sensitivity run takes about 48 minutes for six variants on this machine. Twelve will take about twice that. The full regeneration of four reports is therefore about two hours, detached and resumable from the run caches.

## 7. Documents

- detector.md: "Corrections not in the record" states that the leak, Qn09 and the anode-bias path are now available as variants, and points to their results.
- open-questions.md A1-A3, plausibility.md and README.md: the outcomes, against the rules, as the previous plan's Task 8 did.
- provenance: the two new BC169 parameters.

## 8. Risks and how they are tested

1. **The existing variants move.** Any change to the step functions could move every committed figure. A frozen copy of the current step functions and the compressor is run side by side with the new code, under every existing variant: bit-identical.
2. **The rest frame.** A new element that shifts the rest would move the zero-signal line off baselineControlV. Test: under every new variant, the zero-signal run holds every node at its rest to 1 µV, and the line at baselineControlV.
3. **d₀ in the diode conditions.** Omitting the leak's rest drop would make the attack diodes conduct about 50 mV early. Test: at rest under the new variants, no integrator diode conducts, and the attack threshold measured in tp65 − line matches the PWL or exponential threshold plus d₀.
4. **Qn09's law.** Test: Vbe(I_E) − Vbe(I_E0) against NF·V_T·ln(I_E/I_E0) for I_E ≫ IS; base current I_E/(BF + 1); a falling tp66 drives I_E toward 0 smoothly, and the line then decays into the network as the cut-off region did.
5. **Joint solve.** Test: the step's KCL residual at tp66, tp65 and the line is under 1e-12 A, and halving h converges.
6. **The anode-bias path.** Test: a zero drive leaves both anodes at rest; a DC rectified current I lowers each anode by Rn33·I/2 in the steady state (symmetric drive), matching the estimate the previous comparison printed.
7. **Replay R3 with the elements against the card.** The card's tp66 drives the model's follower and leak. Test: with the card's own tp66 trace, the replay's tp65 and line track the card's within the stage rule in a hand-checked cell, before the report is generated. This is a check of the code, not a rule.

## 9. Open for the operator

- **The splitter's source resistance** (detector.md, "Splitter source resistance": at most Rn32 ∥ Rn33 = 872 Ω in the fast attack, 0.09 ms) is another omission, not among the four chosen. With the anode-bias path modelled, it would sit in series with Cn08/Cn09. Recommended: leave it out of this design, and list it as an omission in the report. It is the operator's call.
- **The new readings' rules** (R3 and the (C) ratios under the new variants) are proposed in the plan for approval.

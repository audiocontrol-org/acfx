# A-type encoder: the detector's omitted elements as variants — design

Status: approved by the operator (2026-12-14, "approved", at ab2f386), with the splitter's source resistance left out (§9). Revised after the third-party review on PR #25 (2026-12-14): findings 1-3 are resolved here (§3, §3.1, §3.3, §6, §8); findings 4-6 are requirements on the plan (§10).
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

Each is stated in absolute volts first, then in the model's frame. The model's voltages are relative to its zero-signal rest, and the rest is mapped onto baselineControlV (block-model.md).

**The rest is the model's own DC operating point** (review finding 1). No rest quantity is taken from the card, and none is chosen independently of the others. Per band and per diode law, one DC solve of the whole detector at zero drive, with every capacitor open, gives together:
- both rectifier anode voltages and diode currents, and the cathode tp67;
- Rn36's drop (Qn09's base current through Rn36, with the pre-integrator diodes' quiescent current where the law gives one);
- Qn09's base current, emitter current and Vbe, from the BC169 law;
- tp65, the control-line leak current, Rn40's drop, and the integrator diodes' quiescent currents (exponential laws; zero under PWL off-regions);
- the control line.

Only the resulting line is then mapped onto baselineControlV: every node's rest in the relative frame is its DC value less that solution's, and one constant shift takes the line to baselineControlV. The rest drops below (d₀, I_E0, I_B0, the anode drops) are values from this solve, not separate inputs. The solve's residual (KCL at every node) is reported and tested. The card's absolute rest values are printed beside the model's in the report, as a diagnostic, and enter nothing.

### 3.1 Control-line leak

- **Circuit.** Rn10 (2.7 M, Documented) to the FET gate, and Rn11 ∥ Rn12 (Estimated, fitted, per band) from the gate to ground. The leak is the line's conductance to ground, G_L = 1/(Rn10 + Rn11 ∥ Rn12). Cn06 is still returned to Qn06's emitter, taken as AC ground, as now.
- **Effect.** Rn40 and the leak make a divider: the line's DC follows tp65 by R_L/(R_L + Rn40) (detector.md predicts 0.983), and the slow τ shortens by about 1.7%.
- **Frame.** At rest the leak draws its current through Rn40, which leaves a constant drop d₀ across Rn40 (tp65 above the line; about 50 mV at the line's level, the exact value from the rest solve). The diodes see the absolute difference: V₆₅ − V_line = d₀ + (ΔV₆₅ − ΔV_line), where Δ is the departure from rest (review finding 2).
  - PWL attack (Dn06-Dn07): conducts when ΔV₆₅ − ΔV_line ≥ V_attack − d₀. Including d₀ makes attack conduct d₀ earlier than the present model, which omits it. Omitting it would make attack late.
  - PWL release (Dn08): conducts when ΔV_line − ΔV₆₅ ≥ V_release + d₀: later than the present model by d₀.
  - Exponential laws have no threshold: each diode's current is its law at the absolute voltage d₀ + Δ, and the quiescent currents at Δ = 0 are part of the rest solve.
  - Increments through the leak itself are exact: it is linear.

### 3.2 Qn09: Vbe rising with current, and its base current

- **Circuit.** Qn09 (BC169C on the drawing, the BC169 stand-in's parameters) follows tp66 into tp65. Its emitter feeds Rn38 to ground, Rn39 from 9.1 V, and Rn40 toward the line.
- **Law.** Emitter current I_E ≥ 0, with Vbe = NF·V_T·ln(1 + I_C/IS) and I_C = BF/(BF + 1)·I_E. The base draws I_B = I_E/(BF + 1) from tp66.
- **Frame.**
  - The rest emitter current I_E0, base current I_B0 and Vbe(I_E0) come from the rest solve (§3), with the leak and the Rn38/Rn39 divider. Vbe(I_E0) is absorbed into the mapping, as the constant Vbe is now. In the step, tp65 = tp66 − (Vbe(I_E) − Vbe(I_E0)). Given NF, this increment depends on IS only through ln(1 + I_C/IS), which for I_C ≫ IS is the ratio I_E/I_E0.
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
- **Frame.** At rest each anode sits at 3.8 V less Rn33 times its diode's rest current, from the rest solve (the card's own columns give 2.7234 mV in bands 1-2; the report prints the model's beside it). The increment follows the circuit.
- **Topology is a separate variable** (review finding 3). Two diodes on their own anodes are not the single source |a| behind r_02: near rest both can conduct at once, which changes the rectifier's conductance and its low-level transfer by itself. So three rectifier configurations are distinguished:
  - *single source*: the present |a| behind r_02;
  - *two diodes*: each diode on its own anode, driven by +a and −a directly, with no Cn08/Cn09 and no Rn33/Rn34;
  - *two diodes with the bias path*: as above, through Cn08/Cn09 with Rn33/Rn34 to 3.8 V.

  The new variants use the third. R2 replays all three (§6), so a change between the first and second is the topology's and between the second and third is the bias path's.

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
  - R2 gains the anode-bias replay (option 8(b) of the previous plan): each law under the three rectifier configurations of §3.3 (single source, two diodes, two diodes with the bias path). The anode-bias increment printed beside each row is then tested rather than estimated.
  - R2's loading boundary (review finding 4) is fixed in the plan; both forms in §10 are reported.
  - R3 becomes a test under the new elements. The follower and leak are driven by the card's own tp66, and tp65 and the line are set beside the card's under decision 4's stage rule (0.25 dB). Without the elements, R3 stays as now: sizes, not readings.
- **The rules.** Decision 4 of the previous plan applies unchanged, except where this design says a row now reads. The new readings (R3, the (C) ratios) are proposals for the operator in the plan, not settled here.

Cost: the sensitivity run takes about 48 minutes for six variants on this machine. Twelve will take about twice that. The full regeneration of four reports is therefore about two hours, detached and resumable from the run caches.

## 7. Documents

- detector.md: "Corrections not in the record" states that the leak, Qn09 and the anode-bias path are now available as variants, and points to their results.
- open-questions.md A1-A3, plausibility.md and README.md: the outcomes, against the rules, as the previous plan's Task 8 did.
- provenance: the two new BC169 parameters.

## 8. Risks and how they are tested

1. **The existing variants move.** Any change to the step functions could move every committed figure. A frozen copy of the current step functions and the compressor is run side by side with the new code, under every existing variant: bit-identical.
2. **The rest frame.** An inconsistent rest would hide a calibration shift. Tests: the rest solve's KCL residual at every node is under 1e-12 A, per band and law; and under every new variant the zero-signal run holds every node at its solved rest to 1 µV, and the line at baselineControlV.
3. **d₀ in the diode conditions.** Omitting the leak's rest drop would make attack conduct d₀ late and release d₀ early. Tests: under PWL, attack begins at ΔV₆₅ − ΔV_line = V_attack − d₀ and release at ΔV_line − ΔV₆₅ = V_release + d₀; under the exponential laws, each diode's current matches its law at d₀ + Δ, and the rest solve balances the quiescent currents (no threshold is asserted).
4. **Qn09's law.** Test: Vbe(I_E) − Vbe(I_E0) against NF·V_T·ln(I_E/I_E0) for I_E ≫ IS; base current I_E/(BF + 1); a falling tp66 drives I_E toward 0 smoothly, and the line then decays into the network as the cut-off region did.
5. **Joint solve.** Test: the step's KCL residual at tp66, tp65 and the line is under 1e-12 A, and halving h converges.
6. **The anode-bias path.** Test: a zero drive leaves both anodes at rest; a DC rectified current I lowers each anode by Rn33·I/2 in the steady state (symmetric drive), matching the estimate the previous comparison printed.
7. **Solver correctness, kept apart from agreement with the card** (review finding 5). A correct model can disagree with the card through the approximations that remain, so agreement is never a test of the code. Tests: the new elements' steps against independently derived circuit equations (a small hand-solved network per element: the leak divider and its τ, the follower with base current at fixed drive, the two-anode rectifier with its bias path in the DC steady state). The card comparison then applies the operator's rules, without any agreement required first.
8. **The two-anode topology.** Tests: reversing the splitter drive's sign (a → −a) gives identical outputs; with both drives at zero, both diodes carry their rest currents.

## 9. Open for the operator

- **The splitter's source resistance** (detector.md, "Splitter source resistance": at most Rn32 ∥ Rn33 = 872 Ω in the fast attack, 0.09 ms) is another omission, not among the four chosen. With the anode-bias path modelled, it would sit in series with Cn08/Cn09. Recommended: leave it out of this design, and list it as an omission in the report (the PR #25 review agrees). It is the operator's call.
- **The new readings' rules** (R3 and the (C) ratios under the new variants) are proposed in the plan for approval.

## 10. Requirements on the plan (review findings 4-6)

- **R2's loading boundary** (finding 4). Qn09's base current couples the pre-integrator to the integrator, so `replayRectifier`'s practice of leaving the integrator at rest is no longer equivalent to the composed model. R2 is reported in both forms, and each paired comparison changes only its own variable:
  - *isolated*: Qn09's base current absent in every configuration, so the rectifier configurations alone differ;
  - *loaded*: the full downstream network (Qn09, the integrator and the leak) run in every configuration, held the same across the pair.
- **R3's reach** (finding 4). R3 drives the follower with the card's tp66, which already carries the card's base-current drop. R3 tests the follower's Vbe and the leak. It does not test the base-current omission; that is read only through R2-loaded and (C), and the report says so.
- **Trial-solve invariants** (finding 6). `compressor-sim.ts` evaluates trial detector steps repeatedly inside its feedback-loop solve. Every new state (both anode capacitors, Qn09's Newton state) changes only when the trial is accepted. Tests:
  - a rejected trial leaves every state as it was;
  - KCL residuals at both anodes, tp67, tp66, tp65 and the line, and each capacitor's trapezoidal residual, under 1e-12;
  - continuity of tp65 and the line across Qn09's active/cut-off boundary;
  - invariance under reversing the splitter drive;
  - convergence as h halves, at representative C3 frequencies and levels.

  These run before the regeneration starts.

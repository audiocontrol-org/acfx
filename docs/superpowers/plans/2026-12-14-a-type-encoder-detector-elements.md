# A-Type Encoder Detector Elements Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Revised after the independent review ([2026-12-14-a-type-encoder-detector-elements-review.md](2026-12-14-a-type-encoder-detector-elements-review.md), at 92ec6d9: 1 Critical, 9 Important, 17 Minor). Every finding is addressed in this plan; the review file's "Response" section maps each finding to its resolution.

**Goal:** Add the four detector elements the detector-stages comparison sized from the card (the control-line leak, Qn09's Vbe rising with current, Qn09's base current, and the two-anode rectifier with its bias path) to the research model as six new detector variants, one per existing variant. The block model and the six existing variants stay bit-identical. Then rerun the C3 sensitivity, the control-voltage comparison and the detector-stages comparison under all twelve variants. This finds out whether band 2's excess closes, and stage by stage where the change lands. No variant is adopted, and nothing is tuned or fitted.

**Architecture:**
- Two BC169 stand-in parameters (IS, NF) are vendored into `card-values.json` through the existing audit path, at the audit commit the file already names.
- Frozen copies of the current step functions and compressor are committed before any model code changes. Every existing variant is tested against them, side by side, for bit-identity.
- The new elements live in new modules. One **elements circuit** describes the detector in absolute volts, per band, diode law and topology. The **rest solve** is its DC operating point, with every capacitor open. The **elements step** is one sample of the same circuit by the trapezoidal rule. The rest solve and the step share one Newton system over every node and junction, so the pre-integrator and the integrator are solved together with no one-sample lag.
- `createCompressor` reaches its detector through a small `DetectorModel` interface. The existing laws move behind it unchanged; the elements are a second implementation. `CompressorOptions` gains `detectorElements: "card"`.
- Replay gains the three rectifier configurations, each isolated and loaded (R2), and the follower and leak driven by the card's tp66 (R3). The comparison and the reports read the new rows by the rules the operator approves below.
- All four committed reports are regenerated at the final fingerprint. The research documents record the outcomes against the approved rules, and nothing else.

**Tech Stack:** TypeScript (strict) on Bun, `bun test`, in `tools/a-type-encoder-research`.

**Spec:**
- The design: `docs/superpowers/specs/2026-12-14-a-type-encoder-detector-omissions-design.md`, approved by the operator 2026-12-14 (76c588c), revised after the PR #25 review. §10 is a set of requirements on this plan.
- The parent plan, whose decisions 3 and 4 stay in force except where this plan says a row now reads: `docs/superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md`.
- The parent report: `docs/a-type-encoder/research/data/detector-stages-comparison.txt`; open-questions.md A1-A3, "Since compared (detector stages)"; detector.md, "Corrections not in the record".
- audio-circuits `lib/sim/models/BC169.spice` at a53fdee55c0750528b93aba15ee6fc7ce9d9c344, the audit commit `card-values.json` already names. The file is unchanged between that commit and the checkout's current HEAD.

## Operator decisions for this plan

**Approved by the operator, 2026-12-14**, at 8747245: decision 2 option (b) (ISE and NE vendored, the recombination term added); decision 4 option (b) (the rest-only control in (C) and R3's integrator replay, unscored); decision 17 option (a) (print every row, count each circuit once); every other decision as recommended; subagent-driven execution. The design settles these, and they are not reopened: all four elements; as new variants, one per existing variant; the three reruns; the zero-signal rest mapped onto the gain law's baselineControlV, with the elements acting on departures from rest; NF and IS vendored beside BF; the splitter's source resistance left out and listed as an omission in the report (design §9, approved). Each decision below is a recommendation from the controller, for the operator to approve or change. Decisions 2, 4, 6 and 18 come from grounding the design in the code. Each says plainly what the code showed. Decisions 8-11 and 17 are the new reading rules the design leaves to this plan (design §6, §9). The operator's approval, with any change, is recorded here before Task 1 starts. Task 10 quotes decisions 4, 8-11 and 17 verbatim into the report, so their proposal markers have been replaced by this approval record (in Task 9, before Task 10; review Minor 26): each of those decisions' headings now names the approval and the option approved.

**The base-variant law mapping (review Critical 1).** Each new variant's diode laws are exactly its base's, as `createCompressor` builds them (compressor-sim.ts:87-101: `preNetwork` and `intDiodes` are non-null only under "exponential-all"):
- `pwl`: PWL rectifier, PWL Dn04-Dn05, PWL Dn06-Dn07 and Dn08;
- `exponential-rectifier`: exponential rectifier (one 1N914 junction per diode, no RS, as detector-exp.ts), **PWL** Dn04-Dn05, **PWL** Dn06-Dn07 and Dn08;
- `exponential-all`: exponential rectifier, exponential 1N914 pair for Dn04-Dn05 (with RS), exponential attack (1N914 then SFD108) and release (1N914), each with RS.

Qn09 is on the BC169 law in every new variant (design §3.2); that and the four elements are the only intended differences from the base. Tasks 3 and 7 test the mapping, structurally and by branch-law evaluation.

1. **Vendoring BC169.IS and BC169.NF.** As the design says (§4), through `MODEL_SPECS` in `src/audit-models.ts` and `scripts/build-card-values.ts`.
   - The local audio-circuits checkout (`/home/orion/work/audio-circuits-work/cat22`, branch feature/cat22) is at d751e113, not at the audit commit. The build script refuses unless HEAD is the audit commit. So Task 1 adds a temporary detached `git worktree` at a53fdee5 in the session scratchpad and builds from it. It removes the worktree afterwards (`git worktree remove`, then `git worktree prune`). The feature/cat22 checkout is never switched, and nothing is committed in audio-circuits.
   - The diff of `card-values.json` must show exactly two added entries, `BC169.IS` (1.8e-14 A) and `BC169.NF` (0.9955), each Estimated, method "derived", source `lib/sim/models/BC169.spice`. Under 2(b) it shows four.
   - `card-values-verify.txt` is regenerated from the same worktree: 337 entries (339 under 2(b)), 0 mismatches.
   - Two provenance rows (design §7): `BC169.IS` and `BC169.NF`, each a "card value" row in the detector group, used only by the elements variants. Under 2(b), two more: `BC169.ISE` and `BC169.NE` (Task 1 Step 6 gives their texts).
2. **Qn09's base current: the stand-in's own recombination term.**
   - The design's law gives I_B = I_E/(BF + 1). `BC169.spice` also carries ISE = 5.0e-14 and NE = 1.46, a base-emitter recombination current ISE·(e^(Vbe/(NE·V_T)) − 1), which the card's ngspice simulation includes.
   - The controller's scratch calculation (not a result of this plan) puts Qn09's rest at about 19 µA under the PWL rectifier rest and about 25 µA under the exponential. There the ISE term is about 71 and 86 nA, against 48 and 63 nA from BF. As designed, the model's base current would be about 40% of what the card's own device model draws at the same emitter current.
   - Options:
     - (a) As designed: IS, NF and BF only. The ISE/NE omission is stated in the code header and the report, unsized.
     - (b) Also vendor `BC169.ISE` and `BC169.NE`. The law becomes:
       - I_C = IS·expm1(Vbe/(NF·V_T)) (unchanged);
       - I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T));
       - I_E = I_C + I_B.

       This amends design §3.2 and §4: four entries, not two, in the card-values diff (decision 1).
   - **Recommended: (b).** The base current is one of the four elements the operator chose to add. As designed it would be undersized against the card's own device model by more than half, and R2-loaded and (C) would read that undersized element. The cost is two vendored values and one term. Tasks 1, 3, 5 and 6 carry the (b) changes as marked steps ("under 2(b)"), each written beside its 2(a) form. They are skipped if (a) is chosen.
   - The other stand-in parameters stay omitted under either option. The report and the `qn09.ts` header list them all:
     - RB, RE and RC (each under 1 Ω);
     - VAF = 80 V (Early effect) and VAR;
     - IKF and IKR (high injection);
     - ISC and NC (base-collector leakage), BR and NR (reverse operation);
     - XTI, XTB and EG (temperature; the model runs at the nominal 300.15 K);
     - the charge and capacitance parameters.
   - VAF is the one whose size is comparable to the base-current element (review Minor 25). The Early effect scales the forward current by about 1 + |V_bc|/VAF − Vbe/VAR (Gummel-Poon; VAR's term offsets part of VAF's: about +5.7% at V_bc = −8 V, from the Task 3 review's full-model check, not the 10-20% first stated). The report names it with that order of size, unscored. If card-values carries Qn09's collector rail, the report computes V_CE from it; otherwise it states the size unsized, with the reason.
3. **The rest frame.** The design says "every node's rest in the relative frame is its DC value less that solution's". The plan reads that as each node relative to its own solved rest. So every node is 0 at rest, `restVolts()` is 0 for the new variants, and `controlVolts()` is baselineControlV + line. The probe's rises (mean less `restVolts()`) then stay correct for every node. The other reading, one common shift by the line's rest, would give every node a different rest. `Compressor.restVolts()` is one scalar, and `detectorStagesAt` and the block-sim tests take every node's rise against it, so that reading would need an interface change to a per-node rest. The per-node reading matches the design's own "Δ, the departure from rest" (§3.1). **Recommended: the per-node reading.** Both readings give the same control voltage.
4. **What the absolute rest solve changes by itself, and how to separate it (approved by the operator, 2026-12-14, at 8747245: option (b)).** This decision **amends design §3.2's sentence "The PWL counterparts change only by the four elements"**: under any option below that sentence no longer holds as written. The conflict is inside the design, between §3 (the self-consistent rest, review finding 1) and §3.2.
   - Taking no rest quantity from the card (design §3) moves two things that are not among the four elements:
     - **Thevenin placement.** Rn38 ∥ Rn39's Thevenin voltage (9.1 V·Rn38/(Rn38 + Rn39), about 2.171 V) is placed against the solved absolute tp65. The existing variants place it against baselineControlV (`detectorCircuit`'s `eb`, detector-step.ts:75), which implies a Qn09 rest current of about 22.6 µA in bands 1-2.
     - **Rest cathode.** The PWL rectifier's own rest cathode is 3.353 V; the exponential's is 3.584 V. The solved Qn09 rest current is therefore about 19.3 µA (PWL) or 25.4 µA (exponential), −15% or +12% against the base variants, and the cut-off margin moves by about ±0.1 V. d₀ is about 48 or 52 mV. These are the controller's and the reviewer's scratch figures, not results.
   - Every base-to-counterpart difference therefore mixes the rest placement with the four elements.
   - Options:
     - (a) Accept as designed. The rest diagnostic (decision 11) prints, per band and law, the base variant's implied Qn09 rest current and cut-off margin beside the counterpart's solved ones. Every reading of a counterpart states that its difference from the base includes the rest placement.
       - **Operator, 2026-12-15:** the cut-off margin is tp65's rest less theveninEb: baselineControlV − theveninEb for the base, the solved tp65 − theveninEb for the counterpart. Note: that is −eb under the base and the rest-only placements.
     - (b) As (a), plus a **rest-only control** that separates the two stage by stage:
       - It is the base variant's own detector (the classic steps, unchanged laws), with the one rest quantity the classic model carries, `eb`, placed by the solved rest: `eb = theveninEb − T_rest`, with T_rest the `CARD_ELEMENTS` rest's absolute tp65 for the same band and law. There are no element increments.
       - It runs in (C) of the detector-stages comparison under the six bases, and in R3's existing integrator replay.
       - Its rows are printed between each base and its counterpart, unscored and without readings, with the two steps' differences: base to rest-only is the rest placement, and rest-only to counterpart is the elements.
     - (c) As (b), and the six rest-only controls also run in the C3 sensitivity and the control-voltage comparison. That adds about half again to the regeneration (decision 13).
     - (d) Keep the counterparts' `eb` at the base placement and solve the rest of the network around it. This breaks the design's self-consistent rest (§3: "none chosen independently of the others"). Listed for completeness; not recommended.
   - **Recommended: (b).** It answers the design's own question (§1: "stage by stage where the change lands") without the run-time cost of (c). The controls are diagnostics, not variants: they enter `REST_ONLY_CONTROLS`, not `DETECTOR_VARIANTS`.
   - Tasks 7, 9 and 10 carry (b) as marked steps ("under 4(b)"), and (c) in Task 11 ("under 4(c)").
5. **Qn09's cut-off is the law's own boundary.** The law is Vbe = NF·V_T·ln(1 + I_C/IS), so Vbe(0⁺) = 0. The step evaluates I_E = 0 for Vbe ≤ 0 and the law above it, so tp65 and the line are continuous across the boundary by construction. In absolute volts, cut-off is tp65 ≥ tp66. In the relative frame it is ΔV₆₅ − ΔV₆₆ ≥ Vbe(I_E0). The step reports `qn09Active` (Vbe > 0). **Recommended.**
6. **The three rectifier configurations (design §3.3) in the code.**
   - *Single source, PWL law.* The present |a| behind r_02 is restated in absolute volts, exactly as `preIntegratorStep`'s regions define it. It is an ideal source at `rectifierRest(band, 1e-4).restCathodeV` + |a|, behind `r02`, that can only source current. Pulled to 3.2 V through Rn35, it reproduces `restLevel`'s rest.
   - *Single source, exponential laws.* There is no |a|-behind-r_02 model to restate. `exponentialPreIntegratorStep` already models two diodes on ideal anodes at 3.8 V ± a (`I(u + s − p) + I(u − s − p)`). So under the exponential laws, configurations 1 and 2 are one circuit. The code builds configuration 1 as configuration 2 under those laws, a test pins that they agree, and R2 prints both rows with the note "configurations 1 and 2 are one circuit under this law (detector-exp.ts already has two diodes on ideal anodes)". The topology change (1 to 2) is then read only under PWL. How such duplicate rows are counted is decision 17. **Recommended**; the alternative, a new one-diode exponential construct, is not in the present model and would be a model change of its own.
   - Under PWL, two diodes on their own anodes both conduct at rest (the 0.6 V bias exceeds the 0.446 V threshold). Near rest the drive's two halves then cancel, until |a| exceeds the anode headroom. This is the topology effect design §3.3 names, and it is reported, not corrected.
7. **The solver.**
   - One Newton system per sample over every node voltage and every exponential junction voltage. Junctions are limited by `limitJunction`: `pnjlim` forward, plus ngspice DEVpnjlim's reverse limit (−vold − 1 from a forward vold, 2·vold − 1 from a reverse one). This differs from `detector-exp-integrator.ts`, which uses plain `pnjlim` (Task 4 review, M1). Qn09's Vbe is one of those junctions. The rest solve is the same system with every capacitor open.
   - PWL branches (the PWL rectifier diodes, the PWL Dn04-Dn05 pair, Dn06-Dn07 and Dn08) are handled by region search. Each region fixes every PWL branch on or off, and Newton solves the region (smooth, since Qn09 and any exponential junction are smooth). The first consistent region is accepted.
     - The search order is: the committed sample's region; then its single-bit flips, in ascending bit order; then every other region, in ascending order. The order cannot change the result, because Task 4 tests that the consistent region is unique, or that every consistent region gives the same solution.
     - A candidate region where Newton does not converge is marked inconsistent, with its outcome recorded, and the search goes on. Only when no region is consistent does the step throw, listing every region's outcome. This follows the existing PWL steps' "try the regions and keep the consistent one". No root solve is nested inside another (ruling R5, `detector-exp-network.ts`).
   - The Newton start is a function of the committed state only, never of an earlier trial. A rejected trial therefore cannot change any later result (design §10).
   - On return, the step checks every KCL residual under 1e-12 A and every capacitor's trapezoidal residual under 1e-12 V. It throws on a larger residual, on non-convergence or on no consistent region, naming band, law, topology, drive and committed state.
   - **Recommended** (for the reviewer to check against the design; it is a technical choice, not a scope one).
8. **R2 under the configurations (approved by the operator, 2026-12-14, at 8747245, as recommended; design §6, §10).**
   - R2 runs each rectifier law × the three configurations × two forms:
     - *isolated*: the rectifier and pre-integrator only, tp66 loaded by Rn37/Cn10 alone (Qn09 absent), so the configurations alone differ;
     - *loaded*: the full downstream network the law's variant uses (Qn09 on the BC169 law with base current, the integrator with the law's diodes, and the leak), held the same across the pair.
   - Each row reads by decision 4's R2 rule, unchanged. The reading's heading names the law, configuration and form: "the rectifier stage as modelled: <law>, <configuration>, <form>". The isolated single-source rows keep the parent's tp66 note that they include Qn09's base-current omission. The loaded rows carry no such note. **Operator, 2026-12-15:** the base-current note goes on every isolated tp66 row, in all three configurations (single-source, two-diodes, two-diodes-bias-path), since Qn09 is absent in each; loaded rows carry no such note.
   - Beside each configuration-3 row, unscored and without a reading:
     - the tested anode-bias increment (the configuration-3 rise less the configuration-2 rise, same law and form), carried to the line, with its gain effect;
     - beside it, the parent's card-side estimate (`anodeBiasEstimateVolts`, the increment) for comparison.
     - **Operator, 2026-12-15:** keep the tested increment as approved (configuration 3's tp67 rise less configuration 2's; negative when the bias path lowers tp67). Print the card-side estimate negated, as the tp67 rise change it predicts (estimateAsRiseChangeVolts = −estimateIncrementVolts), carried to the line the same way (line-equivalent from tp67, riseGainEffectDb), so agreement reads as equal figures.
     - Note: the increment is computed from tp67 (the configuration rows' tp67 rises), and carried to the line from tp67 at the card's downstream transfer, as the parent carried its anode-bias estimate.
   - Beside each loaded row, unscored and without a reading: the loading effect (loaded less isolated, same configuration). It is the base current's effect on tp67 and tp66 at the card's drive.
9. **(C) under the new variants (approved by the operator, 2026-12-14, at 8747245, as recommended; design §6).**
   - Under the six new variants, tp66/tp67, tp65/tp66 and line/tp65 are no longer 1 by construction. Each reads by decision 4's (C) rule, as the rectifier efficiency does:
     - agrees: "weakens <ratio>, under this variant, as a source of the excess";
     - otherwise, with a positive gain effect: "supports <ratio>, under this variant, as a source of the excess";
     - with a negative one: "<ratio>, under this variant, departs below the card".
   - **Operator, 2026-12-15:** the (C) ratio rows keep the card's rise into the stage for the discriminating test (tp67's rise for tp66/tp67, tp66's for tp65/tp66, tp65's for line/tp65).
   - Under the six existing variants the three rows stay as they are: "no reading: the model's ratio is 1 by construction; ...".
10. **R3 under the elements (approved by the operator, 2026-12-14, at 8747245, as recommended; design §6, §10).**
    - One replay per band, level and diode law of the variants (three laws: `pwl`, `exponential-rectifier`, `exponential-all`). It is per diode law, not per integrator law, because the solved rest the replay starts from (tp66's rest, Qn09's rest current, d₀) depends on the rectifier law.
    - The drive is the card's pre-integrator trace (tp66), rebased onto the model's solved absolute tp66 rest. tp66 is an ideal source, so Qn09's base current cannot reach anything. The report states: "R3 tests the follower's Vbe law and the leak. It does not test the base-current omission. That is read only through R2-loaded and (C)."
    - Rows, each with decision 4's raw figures, gain effect, near-the-boundary mark, descriptive rule (ii) columns, and the discriminating rule:
      - the tp65 rise beside the card's follower rise, carried to the line at the card's line/tp65;
      - the line rise beside the card's control rise.
    - Each reads by decision 4's 0.25 dB stage rule:
      - agrees: "weakens the follower and integrator as modelled with the elements, under this law, as a source of the excess";
      - not agreeing, model above: "supports ...";
      - below: "the follower and integrator as modelled with the elements, under this law, depart below the card".
    - The model's tp65/tp66 and line/tp65 beside the card's are printed, descriptive only.
    - Eligibility as decision 3. The card's pre-integrator, follower and control are stable; the model's tp65 and line are stable. The seam check of the pre-integrator trace *excludes*, as for R2, because these rows now read.
    - The existing R3 sections (the omissions sized by the card, and the integrator replay with ripple) stay as they are: sizes, not readings.
11. **The rest diagnostic (approved by the operator, 2026-12-14, at 8747245, as recommended; design §3).** Per band and diode law, the report prints the new variants' solved absolute rest:
    - both anodes, tp67, tp66, tp65 and the line;
    - d₀, I_E0, I_B0 and Vbe(I_E0); each anode's drop; every quiescent diode current;
    - the largest KCL residual;
    - the base variant's implied Qn09 rest current ((baselineControlV − theveninEb)/rb; the base model has no leak), and its cut-off margin, beside the counterpart's solved ones (decision 4). **Operator, 2026-12-15:** the cut-off margin is tp65's rest less theveninEb: baselineControlV − theveninEb for the base, the solved tp65 − theveninEb for the counterpart.

    Beside them, the card's zero-signal means (rectifier, pre-integrator, follower, control), the card's tp65 − line, and the parent's card-side anode-drop estimate at zero signal (2.7234 mV in bands 1-2). It is a diagnostic. It enters nothing and gives no reading.
12. **The C3 sensitivity under twelve variants.**
    - `scripts/detector-sensitivity.ts` already runs C3 stock gain and C6 at 48 kHz for every variant. It does so for all twelve. Each new variant is printed beside its base (design §6), and the rules are C3's and C6's, unchanged.
    - C6 for the six new variants roughly doubles that part of the run. The design names only C3. **Recommended: run C6 for all twelve as well**, as the script does for every variant now. The alternative is C3 only for the new six. It is the operator's call.
    - The script also prints the rest diagnostic's absolute rest per band and law (decision 11), beside the exponential rest points it prints now.
13. **Run-time gate.** **Operator, 2026-12-15 (Task 7):** the gate tripped (projection 15.7 h at fc3422b, almost all of it the twelve-variant C3/C6 sensitivity run). The operator chose: a bounded speed-up of the elements detector first, bit-identical against a frozen copy, then run everything as planned, detached and resumable, one report at a time. Nothing is dropped. The convergence-as-h-halves test (Task 7) is replaced: the planned criterion stands for exponential-all, which passes; for pwl and exponential-rectifier the elements detector's change as h halves must stay within the classic detector's own change on the same input (*superseded by the operator's second note of 2026-12-15 below: for pwl, exponential-rectifier and 5 kHz the errors are printed side by side, unasserted*), because PWL switching under the trapezoidal rule is first order at the switching instants and the classic detector fails the planned criterion by more. **Operator, 2026-12-15 (the convergence test):** second-order convergence is asserted for exponential-all only, at 1 kHz, on the trapezoid-weighted 10-cycle window mean of the line (48/96/192 kHz against an h/32 reference): e(h/2)/e(h) ≤ 0.3, e(h/4)/e(h/2) ≤ 0.3 and e(h/2) < 10 µV, bands 2 and 3, 0.3 and 1.5 V, with the tp67-rise premise. For pwl, exponential-rectifier, and 5 kHz under every law, the elements and classic detectors' discretisation errors are printed side by side (both quantities, every h), unasserted: PWL switching under the trapezoidal rule is first order with phase noise, and 5 kHz has no sample-synchronous window in the 48 kHz family. These errors are carried into the detector-stages report as a stated numerical uncertainty: Task 10 prints the elements detector's discretisation error at 48 kHz beside the readings, unscored.
    - **Basis.** The committed six-variant sensitivity report (05d061e) gives "Run time 7852 s" (2.2 h). The design's "about 48 minutes" is from 3a28d81 (2890 s). The plausibility run took 733 s at 05d061e against 202 s at 3a28d81. So this shared machine's run times vary about 3-4× with load, and no stored figure is a reliable basis.
    - Twelve variants at the latest rate is over four hours before the new variants' own extra cost. Each new trial is a dense Newton solve over 6-13 unknowns, under PWL with a region search, at about 10 trials per sample. **The gate below is therefore likely to trip.**
    - **Measurement.** Task 7's benchmark measures in one session, with nothing else running:
      - the six base variants and the six new variants;
      - 2 s `controlVoltsAt` runs at 1 kHz and 5 kHz, at −40 and −20 dBV;
      - the R2/R3 element replays of Task 8 (one band, one level, each law, configuration and form), once Task 8 exists. Task 8 re-runs the benchmark with them.
    - **Projection.** For each new variant, the twelve-variant regeneration time is the base's share of the committed report's run time scaled by its measured ratio to that base. Task 10's check run (decision 14) and the detector-stages report's new replays are added. Under 4(c), so are the rest-only controls.
    - **Gate.** If the projection exceeds four hours, the controller stops before Task 12 and presents options to the operator, for example:
      - run the regeneration in parts across sessions, resuming from the run caches (each script is resumable);
      - run the four reports in an order the operator chooses, with a pause between them;
      - run only at times the machine is otherwise idle;
      - run C3 first and C6 for the new six as a separate run (decision 12).

      Nothing is dropped without the operator's decision.
14. **Fingerprint and regeneration.** As the parent plan's decision 6.
    - `modelFingerprint()` hashes all of `src/` and `card-values.json`, so Tasks 1-11 each move it. Task 12 regenerates all four reports at the final fingerprint, a full recompute. No `src/` change follows Task 12; any that does requires another regeneration.
    - In the regenerated reports, every figure of the block model and of the six existing variants is unchanged. In `plausibility-report.txt` only the fingerprint and run-time lines may change. In the other three, the base variants' existing lines must be unchanged, apart from the fingerprint and run time and the wording this plan changes. The new lines are additions.
    - The platform-drift rule of the parent's decision 6 applies, operator 2026-12-14. Any changed base line is classified as number-only, with no count, status or verdict changed, and committed with that evidence. Anything else stops the task and is reported to the operator, not explained away.
    - The committed reports were regenerated on Linux (05d061e), on this machine, so no drift is expected.
    - Task 10's check run of the detector-stages script, at a non-final fingerprint, runs (C) only under the six existing variants (`--existing-variants-only`), with every replay section in full. Its run time is counted in decision 13's projection (review Minor 24).
15. **Documents.** As design §7.
    - detector.md, "Corrections not in the record": the leak, Qn09 (Vbe law and base current) and the anode-bias path are available as variants, with a pointer to their results.
    - open-questions.md A1, A2 and A3 each gain a "Since compared (detector elements)" bullet.
    - plausibility.md gains a "Detector elements against the card" section.
    - README.md's data rows and P8 row are updated.
    - provenance.md is regenerated (decision 1).
    - They state outcomes against the approved rules, and no conclusion beyond them.
16. **Execution.** Subagent-driven, with a separate implementer and reviewer per task, as the parent plan.
17. **Counting duplicate R2 rows (approved by the operator, 2026-12-14, at 8747245: option (a); review Important 9).** Two kinds of R2 row repeat another row's circuit:
    - under the two exponential laws, configurations 1 and 2 are one circuit (decision 6), so their rows are identical;
    - configuration-1 isolated is the parent's existing R2 row (Review Focus 8: within 1e-9 V). The parent's R2 table stays in the report, unchanged.

    Options:
    - (a) Print the duplicates but do not count them again. The configuration table counts configuration-1 isolated rows as "already counted in the parent R2 table", and exponential configuration-2 rows as "same circuit as configuration 1, not counted again". Each such row still shows its figures and its reading, marked.
    - (b) Count every row, with the double counting stated beside the counts.
    - (c) Print the duplicates unscored, without readings.

    **Recommended: (a).** It keeps every figure visible, gives each reading once, and the counts then mean distinct circuits. Task 9 tests it.
18. **Design §8 risk 6 against risk 7 (review Minor 18).** Risk 6 says the steady-state anode drop should match "the estimate the previous comparison printed", a card-side estimate. Risk 7 says agreement with the card is never a test of the code. The plan resolves the conflict in favour of risk 7:
    - the code is tested on the circuit identity with the model's own mean current (Task 6);
    - the card-side estimate is printed beside the tested increment in R2 (decision 8), unscored.

    **Recommended.** The operator may prefer another resolution.

## Global Constraints

- **Where.** Work in `/home/orion/work/acfx-work/dolby-a-encoder` (branch feature/dolby-a-encoder); the research tool is `tools/a-type-encoder-research`.
- **Bun** is at `~/.bun/bin`, not on PATH: `export PATH=$HOME/.bun/bin:$PATH`.
- **Checks.**
  - Typecheck: `tools/a-type-encoder-research/node_modules/.bin/tsc --noEmit -p tools/a-type-encoder-research` (the tool's pinned TypeScript; `bunx tsc` from the repo root fetches a newer compiler that rejects the tsconfig's `baseUrl`, found in Task 2).
  - Tests: `bun test <file>` for the files a step touches.
  - The full `bun test` takes 4-8 minutes. Run it detached (`nohup bun test > <scratchpad>/bun-test.log 2>&1 &`) and watch it with bounded waits.
- **Memory.** The machine has 15 GB, shared with other workloads.
  - Never run a report regeneration, a replay run or a benchmark at the same time as the full test suite.
  - Never run two report scripts at once.
- **Code.**
  - Strict TS, `@/` imports, no `any`, no `as Type`, no `@ts-ignore`.
  - Files at 500 lines or fewer, tests included. Split where a step would pass that.
  - No fallbacks or defaults outside tests. A missing card value, band, law, configuration, trace node, rest or run throws, naming it. The one optional option, `detectorElements`, follows the existing `detectorGainScaleOf` pattern: absent means no elements, which is the existing variants' meaning, not a substituted value.
  - Every new module starts with the house header comment: what it models, what it omits, and "sensitivity only: not scored, not adopted, not used to tune".
- **Bit-identity.**
  - Until Task 2's frozen copies are committed, nothing in `src/detector-step.ts`, `src/detector-exp.ts`, `src/detector-exp-network.ts`, `src/detector-exp-integrator.ts` or `src/compressor-sim.ts` changes.
  - After Task 2, no task changes a helper the frozen copies import from `@/` (`diode.ts`, `junction-newton.ts`, `detectorCircuit`/`restLevel`/`restState`, `exponentialRectifier`/`exponentialCircuit`/`exponentialRestState`, `diodePair`/`integratorDiodes` (`detector-exp-network.ts`), `limiter-table.ts`, `gain-law.ts`, `gain-element.ts`, `bilinear.ts`, `analog.ts`, `detector.ts`; the `CompressorOptions` import from `compressor-sim.ts` is type-only). A task that must change one first freezes it the same way.
  - Comparisons are side by side on the running machine, never against stored hashes (memory: platform last-ulp drift).
- **Tests of the new elements** use independently derived circuit equations: hand-solved networks, the existing independent implementations, identities of the circuit. They never use agreement with the card (design §8 risk 7). No test asserts a card-agreement outcome.
- **Long runs.** Task 12's regeneration runs detached with nohup, uses the run caches (resumable), and is watched with bounded waits. Expect more than the design's two hours: the last six-variant sensitivity run alone took 7852 s, and run times on this machine vary about 3-4× with load (decision 13).
- **Process.**
  - Commit and push each coherent unit. Commit messages end with the session's trailer lines; there is no other AI attribution.
  - No git hooks; never `--no-verify`; never bare `git stash`.
  - An agent never authors acceptance criteria for its own artifact. The reading rules are the operator's (decisions 4, 8-11 and 17 once approved; the parent's decisions 3 and 4).
  - Never read anything in audio-circuits' private `cat22-sources`. Only the public repository's tracked files at a53fdee5 are read, through the scratch worktree.
  - No temporal project-management terms, no "production-ready", no baseless statistics.

## Review Focus

1. **The existing variants move.** Any change to the step functions or the compressor could move every committed figure.
   - Tests (Tasks 2 and 7), under each of the six existing variants, in every band, at −40 and −20 dBV over 0.05 s, against the frozen copies taken before any change: bit-identical `step()` output, `controlVolts()`, `restVolts()`, every `lastSample()` field and `stats`.
   - Against the frozen step functions: bit-identical `v10`, `i10`, `tp66`, `tp67`, `line`, `i06` and `tp65` for every law.
   - Task 12's report diffs check the same at full scale.
2. **The rest frame** (design §8 risk 2). An inconsistent rest would hide a calibration shift.
   - Tests (Tasks 5 and 7): the rest solve's KCL residual at every node is under 1e-12 A, per band, law and topology.
   - Under every new variant a zero-signal compressor run (x = 0, 0.2 s) holds every node of `lastSample()` within 1 µV of 0 (its solved rest) and `controlVolts()` within 1 µV of baselineControlV.
   - The rest solve is checked against an independent hand solve (nested scalar bisection in the test) for every diode law: PWL, exponential-rectifier and exponential-all.
3. **d₀'s sign** (design §3.1, §8 risk 3). Tests (Task 6), under every law whose integrator is PWL (`pwl` and `exponential-rectifier`):
   - attack current is zero for ΔV₆₅ − ΔV_line < V_attack − d₀ − 1e-9 V and positive above V_attack − d₀ + 1e-9 V;
   - release likewise at ΔV_line − ΔV₆₅ = V_release + d₀;
   - a step with ΔV₆₅ − ΔV_line between V_attack − d₀ and V_attack conducts attack, which the existing `integratorStep` would not, given the new step's ΔV₆₅ as its tp66 in its own frame.
   - Under exponential-all (the only law with exponential integrator diodes), each integrator diode's current equals its law (the independent `DiodePair.current` of `detector-exp-network.ts`) at d₀ + Δ. No threshold is asserted.
4. **Qn09's law and cut-off** (design §8 risk 4). Tests (Tasks 3 and 6):
   - the exact identity, in I_C: Vbe(I_C) − Vbe(I_C0) = NF·V_T·ln((IS + I_C)/(IS + I_C0)), with I_C0 = 20 µA, within 1e-12 V, for I_C from 1 nA to 1 mA, under 2(a) and 2(b) alike;
   - under 2(a) only, the design's approximation Vbe(I_E) − Vbe(I_E0) ≈ NF·V_T·ln(I_E/I_E0), with I_E0 = 20 µA, within 1e-9 V for I_E ≥ 1 µA (the exact law differs by about NF·V_T·IS/I_C, 4.6e-10 V at 1 µA);
   - under 2(a): I_B = I_E/(BF + 1). Under 2(b): I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T)) and I_E = I_C + I_B;
   - a falling tp66 drives I_E monotonically to 0, at least one sample flips `qn09Active`, and tp65 and the line meet the continuity criteria of Task 6 (the trapezoidal identity on the line, and no jump at the flip larger than twice the largest of its neighbours);
   - after cut-off, the line decays as the hand-solved cut-off network does.
5. **The joint solve and the trial loop** (design §8 risk 5, §10). Tests (Tasks 6 and 7):
   - every KCL residual (both anodes, tp67, tp66, tp65, the line) under 1e-12 A, and every capacitor's trapezoidal residual under 1e-12 V, in every accepted step of a −30 dBV run;
   - a run with rejected trials interleaved gives bit-identical results to the same run without them;
   - continuity across Qn09's boundary;
   - convergence as h halves, at representative C3 frequencies and levels.
6. **The anode-bias path and the topology** (design §8 risks 6 and 8). Tests (Task 6):
   - zero drive leaves both anodes at rest;
   - in the periodic steady state under a symmetric drive, each anode's mean drop is Rn33 times its diode's mean current, and that is Rn33·I/2 with I the model's own mean rectifier current (the circuit identity, not the card's estimate);
   - a hand-solved linear network checks the drive-to-anode coupling itself sample by sample (Cn09 from +a to anode 1, Cn08 from −a to anode 2), which the mean identities above cannot check (review Important 8);
   - reversing the drive (a → −a) gives the same tp67, tp66, tp65 and line within 1e-12 V, with the anodes swapped. The test first asserts Rn33 = Rn34 and Cn08 = Cn09 in the band;
   - at zero drive both diodes carry their rest currents.
7. **Solver correctness kept apart from agreement** (design §8 risk 7). The new elements' tests check against hand-solved networks and circuit identities only (Global Constraints). The vendored card traces may drive a replay (Task 8), but no test asserts agreement with any card value. The reviewer checks that.
8. **Frames in replay.**
   - Tests (Task 8): an R2 replay of the zero-signal splitter traces leaves tp67 and tp66 at rest within 1 µV, in every configuration and form.
   - An R3 replay of the zero-signal pre-integrator trace leaves tp65 and the line at rest within 1 µV.
   - Every rise is a model mean less that configuration's own solved rest.
   - The configuration-1 isolated replay agrees with the existing `replayRectifier` within 1e-9 V (an independent cross-check of the new solver).
9. **Readings only where approved.** Tests (Task 9):
   - under the six existing variants, the (C) ratio rows still read "no reading: ... by construction";
   - under the new variants they read by decision 9;
   - duplicate R2 rows are counted per decision 17;
   - under 4(b), the rest-only control rows carry no reading;
   - R2 and R3 rows read by decisions 8 and 10, and the unscored sizes (anode-bias increment, loading effect, rest diagnostic) carry no reading.
10. **The card-values diff.** Task 1's diff of `card-values.json` adds exactly two entries (four under 2(b)) and changes nothing else.
11. **Counterpart laws equal base laws** (review Critical 1). Tests (Tasks 3 and 7):
    - for each new variant, the elements circuit's `pre`, `attack` and `release` branch laws have the same kind as the base variant's detector uses, and the same values;
    - each branch law's current, evaluated on a grid of branch voltages, equals the base's own element at the same voltage: `detectorCircuit`'s PWL threshold and on-resistance, or `exponentialPreNetwork`'s pair, or `integratorDiodes()`'s attack and release;
    - the base's element is built through the same condition `createCompressor` uses (`diodeLaw === "exponential-all"`), not through `elementsCircuit`.

    An exponential-rectifier counterpart with exponential integrator diodes would fail it.

---

### Task 1: Vendor BC169.IS and BC169.NF; provenance rows

**Files:**
- Modify: `tools/a-type-encoder-research/src/audit-models.ts` (`MODEL_SPECS`, the BC169 entry's `params`).
- Modify (generated): `docs/a-type-encoder/research/data/card-values.json`, `docs/a-type-encoder/research/data/card-values-verify.txt`.
- Modify: `tools/a-type-encoder-research/src/provenance-detector.ts` (two rows); `docs/a-type-encoder/research/provenance.md` (generated by `scripts/provenance-table.ts`).
- Test: `test/card-models.test.ts`, `test/provenance.test.ts`.

- [ ] **Step 1: Write the failing tests** in `test/card-models.test.ts`:
  - `BC169 saturation current is carried as an Estimated stand-in`: `BC169.IS` is 1.8e-14, unit "A", Estimated, method "derived", source `lib/sim/models/BC169.spice`;
  - `BC169 emission coefficient is carried as an Estimated stand-in`: `BC169.NF` is 0.9955, unit "none", the same class, method and source;
  - under 2(b): `BC169.ISE` 5e-14 "A" and `BC169.NE` 1.46 "none", likewise.
- [ ] **Step 2: Run.** Expected: FAIL (no such designators).
- [ ] **Step 3: Add the parameters.** In `MODEL_SPECS`, the BC169 entry's params become `[["BF", "none"], ["IS", "A"], ["NF", "none"]]`. Under 2(b), add `["ISE", "A"], ["NE", "none"]`. The BC168 entry is unchanged. `parseSpiceNumber` already reads "1.8E-14".
- [ ] **Step 4: Build at the audit commit, in a scratch worktree.**
  - `git -C /home/orion/work/audio-circuits-work/cat22 worktree add --detach <scratchpad>/audio-circuits-a53fdee5 a53fdee55c0750528b93aba15ee6fc7ce9d9c344`.
  - Confirm `git -C <worktree> rev-parse HEAD` is a53fdee5... and `git -C <worktree> status --short circuits/cat22` is empty.
  - If importing `circuits/cat22/composition.ts` fails for a missing package, symlink the cat22 checkout's `node_modules` into the worktree (read only). Do not `bun install` into the cat22 checkout.
  - Run `bun scripts/build-card-values.ts <worktree> a53fdee55c0750528b93aba15ee6fc7ce9d9c344` and `bun scripts/verify-card-values.ts <worktree> > ../../docs/a-type-encoder/research/data/card-values-verify.txt`, both from `tools/a-type-encoder-research`. Expected: 0 mismatches; 337 entries (339 under 2(b)) and 104 semiconductors.
  - Remove the worktree. First delete the `node_modules` symlink if one was made (`rm <worktree>/node_modules`, the link only), because `git worktree remove` refuses a worktree with untracked files. Then `git -C /home/orion/work/audio-circuits-work/cat22 worktree remove <worktree>` and `git -C ... worktree prune`. Never use `--force`. If removal still refuses, stop and report what `git -C <worktree> status --short` lists. Confirm with `git worktree list` that only the cat22 checkout remains, still at d751e113 on feature/cat22.
- [ ] **Step 5: Check the diff by script, not by eye.** Parse `git show HEAD:docs/a-type-encoder/research/data/card-values.json` and the working file. The working file's entries are the committed entries with exactly `BC169.IS` and `BC169.NF` (and under 2(b) `BC169.ISE`, `BC169.NE`) added, every other entry deep-equal, `auditCommit`, `toleranceDefaults` and `semiconductors` unchanged. `git diff --stat` on the file shows only insertions.
- [ ] **Step 6: Provenance rows.**
  - In `provenance-detector.ts`, add two rows in the detector group (four under 2(b)), method "card value":
    - "all bands: Qn09 saturation current IS (detector-elements variants only; enters the increments only through ln(1 + I_C/IS))", card `["BC169.IS"]`;
    - "all bands: Qn09 emission coefficient NF (detector-elements variants only; sets the Vbe slope NF·V_T)", card `["BC169.NF"]`.
  - Under 2(b), two more rows, method "card value":
    - "all bands: Qn09 base-emitter recombination saturation current ISE (detector-elements variants only; the base current's second term ISE·(e^(Vbe/(NE·V_T)) − 1))", card `["BC169.ISE"]`;
    - "all bands: Qn09 base-emitter recombination emission coefficient NE (detector-elements variants only)", card `["BC169.NE"]`.
  - Their `obtained` text states the stand-in's limits (Zetex BC414B set; the drawing prints BC169C; no claim rests on the absolute Vbe). Source: `src/qn09.ts` (created in Task 3); design §4, as amended by decision 2.
  - Run `bun scripts/provenance-table.ts`, then `bun test test/provenance.test.ts`.
- [ ] **Step 7: Run the tests and typecheck.** `bun test test/card-models.test.ts test/card-values.test.ts test/provenance.test.ts`; tsc. Expected: PASS.
- [ ] **Step 8: Commit and push.** Message: "Research: vendor the BC169 stand-in's IS and NF at the audit commit". Paste Step 5's script output and the worktree removal check in the commit body.

### Task 2: Frozen copies of the current detector and compressor

No model change. This task's commit must precede every change to the five files named in Global Constraints, "Bit-identity".

**Files:**
- Create: `test/frozen/detector-steps-<sha>.ts`, `test/frozen/compressor-sim-<sha>.ts`, where `<sha>` is `git rev-parse --short HEAD` at the start of this task (Task 1's commit).
- Modify: `test/detector-step.test.ts`, `test/compressor-sim.test.ts`.

- [ ] **Step 1: Freeze.** As `test/frozen/detector-steps-41bb7ca.ts` and `compressor-sim-41bb7ca.ts` do:
  - copy verbatim with `git show <sha>:tools/a-type-encoder-research/src/<file>`;
  - write a header naming the commit, the source files and the test that uses it, with "not model code: nothing in src/ imports it";
  - import unchanged helpers from `@/`.
  - Copy into `detector-steps-<sha>.ts`:
    - `preIntegratorStep` and `integratorStep` (detector-step.ts);
    - `pwlPreNetwork`, `exponentialPreIntegratorStep`, `junctionPreStep` and their local `junction` (detector-exp.ts);
    - `preAtJunction`, `exponentialPreNetwork`, `exponentialIntegratorStep` (detector-exp-network.ts);
    - `exponentialIntegratorStepJunctions` and `solveRegion` (detector-exp-integrator.ts).
  - `compressor-sim-<sha>.ts` copies `createCompressor` and its types from `CompressorStats` on: `DetectorSample`, `restVolts`, `lastSample`. It calls the frozen steps.
- [ ] **Step 2: Bit-identity tests.**
  - In `test/compressor-sim.test.ts`, add `existing variants unchanged against the frozen <sha> compressor`. Under each variant with no `detectorElements` (filter `DETECTOR_VARIANTS` by `v.options.detectorElements === undefined`; assert there are exactly six, by id), in every band, at −40 and −20 dBV over 0.05 s, side by side, with `toBe` on:
    - `step()` and `controlVolts()` every sample;
    - every `lastSample()` field every sample;
    - `restVolts()`;
    - and `toEqual` on `stats`.
  - Apply the same filter to the existing 41bb7ca test now, so that adding variants in Task 7 cannot feed a frozen compressor an option it ignores.
  - In `test/detector-step.test.ts`, add `the step functions' outputs are unchanged against the frozen <sha> copies`: for every `StepLaw`, bands 2 and 3, `toBe` on `v10`, `i10`, `tp66`, `tp67`, `line`, `i06` and `tp65` every sample, with the integrator also frozen.
  - Until Task 7 the `detectorElements` property does not exist. Write the filter so it typechecks now: `!("detectorElements" in v.options)`. Task 7 switches it to the typed form.
- [ ] **Step 3: Run the two test files and typecheck.** Expected: PASS (nothing has changed yet).
- [ ] **Step 4: Commit and push.** Message: "Research: freeze the detector steps and compressor before the elements".

### Task 3: Qn09's law and the elements circuit

**Files:**
- Create: `src/qn09.ts`, `src/detector-elements-circuit.ts`.
- Test: `test/qn09.test.ts`, `test/detector-elements-circuit.test.ts`.

**Interfaces:**
- `src/qn09.ts` (header: BC169 stand-in parameters; every omitted parameter as decision 2 lists them, and ISE/NE under 2(a)):
  - `interface Qn09Model { is: number; nf: number; bf: number }` (under 2(b) also `ise: number; ne: number`);
  - `qn09Model(): Qn09Model` from `cardValue("BC169.IS")`, `"BC169.NF"`, `"BC169.BF"` (and ISE, NE). `cardValue` already throws on a missing designator.
  - `interface Qn09Point { vbe: number; iC: number; iE: number; iB: number; gE: number; gB: number; active: boolean }`. g is the derivative in Vbe.
  - `qn09AtVbe(m, vbe): Qn09Point`. For vbe ≤ 0: every current and conductance 0, `active` false. Otherwise:
    - iC = IS·expm1(vbe/(NF·V_T)), under 2(a) and 2(b);
    - under 2(a): iB = iC/BF and iE = iC·(BF + 1)/BF;
    - under 2(b): iB = iC/BF + ISE·expm1(vbe/(NE·V_T)) and iE = iC + iB;
    - gE and gB are the exact derivatives of those expressions.
  - `qn09Vbe(m, iE): number`, the inverse for iE ≥ 0, used by tests and the rest diagnostic. It throws for iE < 0.
    - Under 2(a): NF·V_T·log1p(BF/(BF + 1)·iE/IS), in closed form.
    - Under 2(b): `solveIncreasing` on iE(vbe) − iE over [0, the 2(a) inverse at iE]. That bracket holds because the 2(b) iE at any vbe is at least the 2(a) iE, and iE(0) = 0. Tolerance 1e-15 V.
  - `qn09Limit(m): JunctionLimit` for `pnjlim`, built as `junctionLimit` builds a diode's:
    - under 2(a): nvt = NF·V_T and vcrit = nvt·ln(nvt/(√2·IS));
    - under 2(b): nvt = min(NF, NE)·V_T and vcrit = nvt·ln(nvt/(√2·(IS + ISE))), as `junctionLimit` does with is + isr.
  - `JunctionLimit` comes from `@/junction-newton`.
- `src/detector-elements-circuit.ts`:
  - `type RectifierConfig = "single-source" | "two-diodes" | "two-diodes-bias-path"`; `RECTIFIER_CONFIGS`.
  - `type Downstream = "none" | "elements"`. "none": tp66 loads only Rn37/Cn10 (R2 isolated). "elements": Qn09 on the BC169 law with base current, the integrator with the law's diodes, and the leak.
  - `type DriveNode = "splitter" | "tp66"`. "tp66" imposes tp66 as an ideal source (R3), with no rectifier or pre-integrator.
  - `interface ElementsTopology { rectifier: RectifierConfig; downstream: Downstream; drive: DriveNode }`.
  - `CARD_ELEMENTS: ElementsTopology = { rectifier: "two-diodes-bias-path", downstream: "elements", drive: "splitter" }`, the new variants' topology.
  - `type BranchLaw`:
    - `{ kind: "pwl"; thresholdV: number; onOhm: number }`;
    - `{ kind: "junction"; model: DiodeModel }` (one junction, no RS, as `detector-exp.ts`'s rectifier);
    - `{ kind: "junctions"; models: readonly DiodeModel[] }` (in series, each with its RS, as `detector-exp-network.ts`).
  - `interface ElementsCircuit`, all absolute volts:
    - `band`, `law: DiodeLaw`, `topology`, `baselineControlV`;
    - `rail38`, `rail32`, `theveninEb` (rail_9v1·Rn38/(Rn38 + Rn39)), `rb` (Rn38 ∥ Rn39);
    - `r33`, `r34`, `c08`, `c09`, `r35`, `r36`, `r37`, `c10`, `r40`, `c06`;
    - `leakOhm` (Rn10 + Rn11 ∥ Rn12);
    - `singleSource: { restCathodeV: number; r02: number }` (decision 6);
    - `rectifierDiode`, `pre`, `attack`, `release` (each a `BranchLaw`);
    - `qn09: Qn09Model`.
  - `elementsCircuit(band, law: DiodeLaw, topology, baselineControlV): ElementsCircuit`. The branch laws follow the base-variant law mapping (decisions section, review Critical 1), per law:
    - `pwl`: `rectifierDiode`, `pre`, `attack` and `release` are all `kind: "pwl"`, with `detectorCircuit`'s thresholds and on-resistances (`r02`/rectifier, `preThreshold`/`preOhm`, `attackThreshold`/`attackOhm`, `releaseThreshold`/`releaseOhm`);
    - `exponential-rectifier`: `rectifierDiode` is `{ kind: "junction", model: diodeModel("1N914") }`; `pre`, `attack` and `release` are `kind: "pwl"`, exactly as under `pwl`;
    - `exponential-all`: `rectifierDiode` as above; `pre` is `{ kind: "junctions", models: [1N914, 1N914] }` (`diodePair("1N914","1N914").junctions`); `attack` and `release` are `integratorDiodes()`'s junctions.
    - Under the exponential laws, "single-source" builds "two-diodes" (decision 6).
- [ ] **Step 1: Write the failing tests.**
  - `qn09.test.ts`:
    - `qn09Model reads IS, NF and BF from the card values`;
    - `Vbe increment in IC is exact`: Vbe(I_C) − Vbe(I_C0) = NF·V_T·ln((IS + I_C)/(IS + I_C0)), I_C0 = 20 µA, I_C from 1 nA to 1 mA, within 1e-12 V, under 2(a) and 2(b) (Review Focus 4);
    - under 2(a) only: `Vbe increment approximates NF·V_T·ln(IE/IE0)`, with I_E0 = 20 µA, within 1e-9 V for I_E from 1 µA to 1 mA;
    - under 2(a): `base current is IE/(BF + 1)`. Under 2(b): `base current is IC/BF + ISE·expm1(Vbe/(NE·V_T)), and iE = iC + iB`, with the expressions written out in the test;
    - under 2(b): `qn09Vbe's bracket holds` (the 2(b) iE at the 2(a) inverse is at least iE) and `qn09Limit uses IS + ISE and min(NF, NE)`;
    - `at and below Vbe = 0 every current is 0 and active is false; the currents are continuous at 0`;
    - `qn09Vbe inverts qn09AtVbe within 1e-12 V`;
    - `gE and gB match central differences within 1e-6 relative`.
  - `detector-elements-circuit.test.ts`:
    - `leakOhm is Rn10 + Rn11 ∥ Rn12 per band`, from `cardValue`;
    - `theveninEb and rb are the Rn38/Rn39 divider from rail_9v1`;
    - `PWL branch laws equal detectorCircuit's thresholds and on-resistances`, for `pwl`;
    - `exponential-rectifier keeps the PWL pre-integrator and integrator` (review Critical 1): its `pre`, `attack` and `release` are `kind: "pwl"` and equal `detectorCircuit`'s values; only `rectifierDiode` is a junction;
    - `exponential-all's pre is a 1N914 pair and its attack and release are integratorDiodes()'s junctions`;
    - `single-source under an exponential law builds two-diodes` (decision 6);
    - `a band outside 1-4 throws, naming it`.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: Qn09's BC169 law and the detector elements circuit".

### Task 4: The elements system and its solver

**Files:**
- Create: `src/detector-elements-system.ts` (unknowns, residuals, Jacobian), `src/detector-elements-solve.ts` (Newton and the PWL region search).
- Test: `test/detector-elements-solve.test.ts`.

**Interfaces:**
- `detector-elements-system.ts`:
  - `type ElementsNode = "anode1" | "anode2" | "tp67" | "tp66" | "tp65" | "line"`.
  - `interface Companion { k: number; v: number; i: number }`: one capacitor's committed state and k = h/(2C). Its trapezoidal companion is i′ = (v′ − base)/k with base = v + k·i, formed in the module (`baseOf`), so the residual check below can test the base against the committed state (Task 4 review, I3).
  - `type Mode = { kind: "rest" } | { kind: "step"; c08: Companion | null; c09: Companion | null; c10: Companion; c06: Companion | null }`. In "rest" every capacitor is open.
  - `type Drive = { node: "splitter"; a: number } | { node: "tp66"; volts: number }`. The splitter drive is signed, and tp66 is absolute. The anode assignment (review Minor 15) follows design §3.3 and `couplingCorners` (detector-amplifier.ts):
    - anode 1 is Dn03's: driven by the splitter's emitter, +a, through Cn09, and biased by Rn34;
    - anode 2 is Dn02's: driven by the collector, −a, through Cn08, and biased by Rn33.
    - Rn33 = Rn34 = 6.8 K and Cn08 = Cn09 = 10 µF in every band, so no figure depends on the assignment. The reversal test asserts that equality first.
  - Anodes per configuration (review Minor 16):
    - configuration 3: anode 1 and anode 2 are unknowns;
    - configuration 2: they are ideal sources at 3.8 V + a and 3.8 V − a, as detector-exp.ts takes them, not unknowns;
    - configuration 1: there are no anodes. The PWL single source is restCathodeV + |a| behind r02.
  - `interface Layout`: the index of each unknown present for the topology and law. Node voltages first; then the exponential junction voltages (rectifier d1 and d2 under an exponential rectifier law; the pre-integrator pair's junction vj under exponential-all; Qn09's vbe under downstream "elements"; attack a1 and a2 and release r under exponential-all).
  - `layoutFor(circuit): Layout`.
  - `branchLawCurrent(law: BranchLaw, v: number): number`, exported: a branch's current at branch voltage v (PWL max(0, (v − thr)/ohm); a junction's law; a series pair solved for its common current). Task 7's `counterpart laws equal base laws` evaluates the counterpart through it (Task 3 review, Minor 1). What is shared, exactly (Task 4 review, I1): `kclResidualsA` evaluates every branch at its node voltages alone, each PWL branch, the rectifier junction and each junction string (P − Q, T − L, L − T) through `branchLawCurrent`, and Qn09 at Q − T, so the solver's on-return KCL check ties Newton's solution to this function. The Newton rows share it only for the rectifier's single junction; inside a region a PWL branch is its on or off line, and a string is its junctions' own currents at their unknown voltages (its series current would nest a root solve).
  - `type Region = number`: a bit per PWL branch present (rectifier d1, d2 or the single source; pre; attack; release), set when on.
  - `residuals(circuit, layout, mode, drive, region, x): { f: number[]; jac: number[][] }`:
    - KCL rows, in amperes:
      - anode 1 (configuration 3): Cn09's current + (3.8 − A1)/Rn34 − I_Dn03;
      - anode 2 (configuration 3): Cn08's current + (3.8 − A2)/Rn33 − I_Dn02. Each capacitor's voltage is drive side minus anode (+a − A1, −a − A2), with i = (v − base)/k;
      - tp67: rectifier current − (P − 3.2)/Rn35 − pre-integrator current;
      - tp66: pre-integrator current − I_B − Cn10 branch current. Rn37 is in series with Cn10, so in "step" mode the branch current is (Q − base)/(Rn37 + k), and in "rest" mode it is 0;
      - tp65: I_E − (T − theveninEb)/rb − integrator current;
      - line: integrator current − L/leakOhm − Cn06's current (0 in "rest").
    - Junction rows, in volts: each junction voltage against its branch voltage, with RS where the law has it, as `solveRegion` writes them. Qn09: vbe − (Q − T).
    - Under drive "tp66", Q is not an unknown and the rectifier and pre-integrator rows are absent. Under downstream "none", T, L and Qn09 are absent and I_B is 0.
  - `kclResidualsA(circuit, layout, mode, drive, x)`: `Partial<Record<ElementsNode, number>>`, from the node voltages alone (every branch on its own law, no region), and `capacitorResidualsV(...)` for each capacitor in "step" mode: its trapezoidal identity against its committed state, v(n+1) − v(n) − k·(i(n+1) + i(n)), with i(n+1) the current the network (every capacitor open) gives it. Both come from one evaluation (`solutionResiduals`).
- `detector-elements-solve.ts`:
  - `interface Solution { x: Float64Array; region: Region; iterations: number }`;
  - `solveElements(circuit, mode, drive, start: { x: Float64Array; region: Region }, label: string): Solution`:
    - Newton with `solveDenseInPlace` (solveLinear's scaled partial pivoting, in place in a workspace preallocated per circuit; tested bit for bit against `solveLinear`; a singular or non-finite Jacobian, and a non-finite iterate, each end the region with its own outcome, named in the throw), junction steps limited by `limitJunction` (`pnjlim` forward, plus ngspice DEVpnjlim's reverse limit; `junctionLimit` per diode model, `qn09Limit` for vbe) (Task 4 review, I2 and M1);
    - converged when no step is limited and every |Δx| < 1e-14 V;
    - at most 200 iterations per region;
    - PWL region search per decision 7: `start.region` first, then its single-bit flips in ascending bit order, then every other region in ascending order. A region whose Newton does not converge is marked inconsistent, with its outcome recorded, and the search continues. Consistency: an "on" PWL branch has its voltage ≥ threshold − 1e-12 V (the single source: source voltage − P ≥ −1e-12 V); an "off" branch has it ≤ threshold + 1e-12 V;
    - after convergence it checks `kclResidualsA` under 1e-12 A and `capacitorResidualsV` under 1e-12 V;
    - it throws when no region is consistent (listing each region's outcome: inconsistent, or not converged with its last iterate) or on a residual over its limit, with `label`, band, law, topology, drive and the start.
- [ ] **Step 1: Write the failing tests:**
  - `the Jacobian matches central differences of the residuals within 1e-6 relative`: for each law × topology (every `RectifierConfig` × `Downstream`, and drive "tp66"), in "rest" and "step" mode, at a random point (fixed seed) and each region. The point is bounded so no exponential overflows (review Minor 21): every junction voltage in [−1, 0.8] V, node voltages within their rail ranges (anodes and tp67 in [3.0, 4.0] V, tp66 in [2.0, 4.0] V, tp65 and the line in [2.0, 3.5] V), and the splitter drive in [−2, 2] V;
  - `a converged step's KCL residuals are under 1e-12 A at every node and each capacitor's trapezoidal residual is under 1e-12 V`, over a 1 kHz sine splitter drive of 1 V peak, 2000 samples at h = 1/48000, per law, in band 2 (Review Focus 5);
  - `exactly one region is consistent, or every consistent region gives the same solution within 1e-12 V`, under PWL on a grid of drives and committed states (test-only exhaustive search);
  - `the solution does not depend on start.region`: the same solution within 1e-12 V from every start region;
  - `non-convergence in every region throws, naming band, law, topology and drive and listing each region's outcome`, with an iteration cap forced through a test-only parameter (the cap is an argument with no default; the module's call sites pass 200);
  - `a region that does not converge is skipped, not fatal`: with a cap that fails one region but not the consistent one, the step returns the consistent region's solution.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.** Keep each file at 500 lines or fewer; split the residual rows by section (rectifier, pre-integrator, downstream) into helpers if needed.
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: the detector elements' joint Newton system and region search".

### Task 5: The rest solve

**Files:**
- Create: `src/detector-rest.ts`.
- Test: `test/detector-rest.test.ts`.

**Interfaces:**
- `interface DetectorRest`:
  - `band`, `law`, `topology`;
  - `volts: { anode1: number | null; anode2: number | null; tp67: number | null; tp66: number; tp65: number | null; line: number | null }`, all absolute. The anodes are null unless configuration 3; tp67 is null under drive "tp66" (no rectifier or pre-integrator is modelled there; Task 5 review); tp65 and the line are null under downstream "none".
  - `d0: number | null` (tp65 − line); `iE0`, `iB0`, `vbe0: number | null`;
  - `anodeDrops: { anode1: number; anode2: number } | null` (Rn34·I_Dn03 and Rn33·I_Dn02);
  - `currents: { rectifier1: number; rectifier2: number; pre: number; attack: number; release: number; leak: number }`, with absent branches 0 and named in the header;
  - `kclResidualsA: Partial<Record<ElementsNode, number>>`; `maxResidualA: number`;
  - `x: Float64Array; region: Region`: the solution, which the step starts from.
- `detectorRest(circuit: ElementsCircuit, tp66RestVolts: number | null): DetectorRest`: `solveElements` in "rest" mode with zero drive (for drive "tp66", the tp66 of the matching splitter-driven rest, passed in as `tp66RestVolts`, required and finite for that drive, and refused (non-null) otherwise; no default). It starts from a fixed point built from the rails (anodes at 3.8 V, tp67 at 3.4 V, tp66 = tp67, tp65 = tp66 − 0.55 V, line = tp65 − 0.05 V, each junction at its branch voltage, and each junction of a string at its equal share of the string's branch voltage) and region 0, then every region.
- `detectorRestFor(band, law, topology, baselineControlV)`: a convenience that builds the circuit. For drive "tp66" it first solves the `CARD_ELEMENTS` rest of the same band and law for tp66.
- [ ] **Step 1: Write the failing tests:**
  - `the rest's KCL residual is under 1e-12 A at every node`, per band (1-4) × law (three) × topology (every configuration × downstream, and drive "tp66") (Review Focus 2);
  - `PWL CARD_ELEMENTS rest equals a hand solve`. The hand solve is a nested bisection in the test, independent of the module, with the Qn09 law written out in the test:
    - outer in tp67 P: 2·I_k = (P − 3.2)/Rn35 + I_B, with I_k = max(0, (3.8 − P − thr)/(r_on + Rn33));
    - inner in Vbe, given P. The law gives I_C = IS·expm1(Vbe/(NF·V_T)), then:
      - under 2(a): I_B = I_C/BF and I_E = I_C·(BF + 1)/BF;
      - under 2(b): I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T)) and I_E = I_C + I_B.
    - Then T = P − Rn36·I_B − Vbe, and the root is I_E = (T − Eb)/rb + T/(leakOhm + Rn40). It is increasing in Vbe, so it is bracketed in [0, 0.8] V.
    - The test asserts first that d₀ is below the PWL attack threshold, so the integrator diodes are off, and that Rn36·I_B is below the PWL pair's threshold, so the pair is off.
    - Every node agrees within 1e-9 V, I_E0 within 1e-15 A, d₀ = T·Rn40/(leakOhm + Rn40) within 1e-12 V;
  - `exponential-rectifier CARD_ELEMENTS rest equals a hand solve` (review Critical 1): as the PWL hand solve, but with the rectifier diodes on the junction law: I_k solves I_k = diodeCurrent(1N914, 3.8 − Rn33·I_k − P), by bisection. The pre pair and integrator diodes stay PWL, and the test asserts they are off at rest. Within 1e-9 V;
  - `exponential-all CARD_ELEMENTS rest equals a hand solve` using the independent `DiodePair.current` (`diodePair`, `singleDiode`) for the pre pair and the integrator diodes and `diodeCurrent` for the rectifier, with the Qn09 law of 2(a) or 2(b) as above, within 1e-9 V;
  - `the single-source PWL rest is restLevel's rest`: tp67 = `rectifierRest(band, 1e-4).restCathodeV + restLevel(detectorCircuit(...))` within 1e-12 V, downstream "none";
  - `under an exponential law configurations 1 and 2 give the same rest within 1e-12 V` (decision 6);
  - `configuration 3's anodes sit at 3.8 V less Rn33 times their diode's rest current, both equal at zero drive`;
  - `with downstream "none", tp66 equals tp67 and there is no Qn09 rest`.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: the detector's own rest, solved per band and diode law".

### Task 6: The elements step

**Files:**
- Create: `src/detector-elements-step.ts`.
- Test: `test/detector-elements-step.test.ts`, `test/detector-elements-hand.test.ts` (the hand-solved networks, split for size).

**Interfaces:**
- `interface ElementsState`, committed and absolute:
  - `c08: { v: number; i: number } | null`, `c09: ... | null` (configuration 3 only);
  - `c10: { v: number; i: number }`; `c06: { v: number; i: number } | null` (downstream "elements");
  - `start: { x: Float64Array; region: Region }`: the last accepted solution, the next step's Newton start.
- `elementsRestState(rest: DetectorRest): ElementsState`: every capacitor at its rest voltage with zero current. Cn0x's voltage is −anode (the drive side's DC is 0); Cn10's is tp66 (Rn37 carries no rest current); Cn06's is the line.
- `interface ElementsResult`:
  - per node, relative to the rest (decision 3): `tp67`, `tp66`, `tp65`, `line`, `anode1`, `anode2`. The anodes are null in configuration 1; in configuration 2 they are the ideal sources' departures, +a and −a; in configuration 3 they are solved. tp67 is null under drive "tp66"; tp65 and the line are null under downstream "none" (as `DetectorRest.volts`, Task 5 review);
  - `iE`, `iB`, `qn09Active`, each null under downstream "none";
  - `currents` (as `DetectorRest.currents`);
  - `kclResidualsA`, `capacitorResidualsV`;
  - `next: ElementsState`: the state to commit if this trial is accepted.
- `elementsStep(circuit, rest, state, drive: Drive, h): ElementsResult`. It passes each capacitor's committed v and i from `state`, with k = h/(2C), as its `Companion` (the module forms base = v + k·i), calls `solveElements` from `state.start`, and computes `next`. It never mutates `state`. The splitter drive is signed; the drive "tp66" is relative to the rest's tp66, and the step adds it to the absolute rest.
- [ ] **Step 1: Write the failing tests** in `test/detector-elements-step.test.ts`:
  - `zero drive from rest stays at rest within 1e-12 V for 1000 steps`, per law and topology;
  - `d₀ in the PWL conditions` (Review Focus 3), under `pwl` and under `exponential-rectifier` (both have the PWL integrator): drive "tp66", from rest, then ΔV₆₅ − ΔV_line swept through V_attack − d₀ ± 1e-6 V by an imposed tp66 ramp. Attack current is 0 below and positive above. Likewise release at ΔV_line − ΔV₆₅ = V_release + d₀.
    - The comparison with the existing model (review Minor 17): at a step where ΔV₆₅ − ΔV_line lies between V_attack − d₀ and V_attack, the elements step conducts attack. The existing `integratorStep` is given, in its own frame, the new step's ΔV₆₅ + restLevel as its tp66 (it sets tp65 = tp66) and a state with line = the previous ΔV_line + restLevel. It does not conduct attack (its returned line equals its no-bypass region's solution). So the difference is d₀ alone;
  - `exponential integrator diodes carry their law at d₀ + Δ`, under exponential-all only: each step's attack and release currents equal `diodePair("1N914","SFD108").current(d₀ + Δ)` and `singleDiode("1N914").current(−(d₀ + Δ))` within 1e-15 A + 1e-9 relative;
  - `a falling tp66 takes I_E smoothly to 0` (Review Focus 4; review Important 2 and Minor 27), band 2, each law: under drive "tp66", ramp tp66 down by 1 V over 2 ms, then hold.
    - Premise, asserted first: Vbe reaches ≤ 0 during the run, and at least one sample flips `qn09Active` from true to false. Otherwise the test fails as vacuous.
    - I_E is non-increasing to 0, and `qn09Active` turns false once.
    - The line obeys the trapezoidal identity at every step: L(n+1) − L(n) = k·(i(n) + i(n+1)) within 1e-12 V, with k = h/(2·Cn06). Each i is the Cn06 current recomputed in the test from the returned absolute T and L, through the branch laws written in the test: (T − L)/Rn40 + attack − release − L/leakOhm.
    - No jump at the flip: |ΔT| and |ΔL| at the flipping sample are at most twice the largest of the five samples on each side;
  - `the step's KCL and capacitor residuals are under their limits in every accepted step`, over 0.1 s of a 1 kHz sine splitter drive of 1 V peak, per law, `CARD_ELEMENTS`, band 2;
  - `reversing the drive gives the same outputs` (Review Focus 6): asserts first that Rn33 = Rn34 and Cn08 = Cn09 in the band (review Minor 15); then a → −a over 0.1 s gives tp67, tp66, tp65 and line within 1e-12 V, with anode1 and anode2 swapped within 1e-12 V;
  - `with both drives at zero both rectifier diodes carry their rest currents`;
  - `the step never mutates its state` (deep-equal before and after).
- [ ] **Step 2: Write the failing hand-solved tests** in `test/detector-elements-hand.test.ts` (design §8 risk 7). Each derives its expectation in the test from the circuit equations, not from the module:
  - `the leak divider`: PWL, drive "tp66", hold tp66 at rest + 1 mV (checked below V_attack − d₀ so no integrator diode conducts). After 30 τ, ΔL = ΔT·leakOhm/(leakOhm + Rn40) within 1e-12 V, and ΔT = 1 mV − (Vbe(I_E) − Vbe(I_E0)) with I_E from the hand-solved scalar KCL at tp65, within 1e-12 V;
  - `the leak's τ`: the same with a +10 µV hold. The first 200 samples of ΔL follow the trapezoidal recurrence of the hand-linearised two-node network within 1e-4 relative. The network is tp65 with the follower's small-signal conductance dI_E/dVbe at I_E0, 1/rb and 1/Rn40; the line with 1/Rn40, 1/leakOhm and Cn06. The test states that the tolerance covers the linearisation;
  - `the follower with base current at fixed drive`: drive "tp66" held at three absolute values. The hand solve is a bisection in T, at each fixed tp66, with the law written out in the test. Vbe = tp66 − T; I_C = IS·expm1(Vbe/(NF·V_T)). Under 2(a), I_B = I_C/BF and I_E = I_C·(BF + 1)/BF. Under 2(b), I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T)) and I_E = I_C + I_B. The root is KCL at tp65: I_E = (T − Eb)/rb + T/(leakOhm + Rn40). In the steady state, the step's T, I_E and I_B agree within 1e-12 V and 1e-15 A;
  - `tp66 carries Qn09's base current through Rn36` (review Important 4), downstream "elements", splitter drive zero, at rest:
    - PWL and exponential-rectifier (Dn04-Dn05 PWL and off; the test asserts off): tp67 − tp66 = Rn36·I_B0 within 1e-12 V;
    - exponential-all: Dn04-Dn05 is in parallel with Rn36, so tp67 − tp66 = V, where V/Rn36 + diodePair("1N914","1N914").current(V) = I_B0, solved by bisection in the test, within 1e-12 V;
  - `the cut-off network's decay`: after cut-off (from the falling-tp66 run held low), the line follows L(n+1) − L∞ = z·(L(n) − L∞) within 1e-12 V, with z = (1 − h/(2τ))/(1 + h/(2τ)), τ = Cn06·((rb + Rn40) ∥ leakOhm) and L∞ = Eb·leakOhm/(leakOhm + rb + Rn40). The test first asserts that Dn08 stays off (line − tp65 below V_release);
  - `the two-anode rectifier with its bias path in the steady state` (Review Focus 6): configuration 3, downstream "none", a symmetric 1 kHz drive of 1 V peak for 2 s (29 τ of Rn33·Cn08). Over the last 100 cycles, mean(3.8 − A_k) = Rn33·mean(I_dk) within 1e-9 V for each anode, mean(I_d1) = mean(I_d2) within 1e-12 A, and so each drop is Rn33·I/2, with I the model's own mean rectifier current;
  - `zero drive leaves both anodes at rest`;
  - `the drive reaches each anode through its own capacitor` (review Important 8): a hand-solved linear test of the coupling.
    - Setup: PWL, configuration 3, downstream "none", band 2. At rest both rectifier diodes conduct with a headroom of r_on·I_k (about 68 µV by the controller's scratch figure). The test computes the headroom from the rest it solves by hand, as in Task 5, and asserts the drive stays below half of it.
    - Drive: a 20 µV step in a, then a 20 µV, 10 Hz sine, each 2000 samples at h = 1/48000. The test asserts that both diodes stay on in every sample.
    - In that region the network is linear, and the symmetric drive leaves tp67 at its rest exactly, because the two diode currents change by equal and opposite amounts.
    - Each anode is then one node: Cn09 (Cn08) from +a (−a) to the anode, Rn34 (Rn33) to 3.8 V, and r_on to the fixed tp67.
    - Its trapezoidal recurrence is written in the test. A1, A2 and tp67 match it sample by sample within 1e-12 V.
    - A capacitor returned to ground, a wrong drive sign or a wrong companion orientation fails this test.
- [ ] **Step 3: Run.** Expected: FAIL.
- [ ] **Step 4: Implement.**
- [ ] **Step 5: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 6: Commit and push.** Message: "Research: the detector elements' step, tested against hand-solved networks".

### Task 7: The compressor, the new variants and the trial-loop invariants

**Files:**
- Create: `src/detector-model.ts`.
- Modify: `src/compressor-sim.ts` (the detector through `DetectorModel`; `detectorElements`), `src/detector-variants.ts` (six variants).
- Test: `test/detector-model.test.ts`, `test/compressor-sim.test.ts`, `test/detector-variants.test.ts`, `test/compressor-elements.test.ts`.

**Interfaces:**
- `CompressorOptions` gains `detectorElements?: "card"`, documented as "the detector's omitted elements (design 2026-12-14): the control-line leak, Qn09 on the BC169 law with base current, and the two-anode rectifier with Rn33/Rn34 and Cn08/Cn09. Sensitivity only." `detectorElementsOf(options): "none" | "card"` sits beside `detectorGainScaleOf`.
- `src/detector-model.ts`:
  - `interface DetectorModel`:
    - `rest: number`;
    - `trial(drive: number): number`: the stepped line in the detector's own frame (its rest is `rest`: restLevel for the classic PWL law, 0 otherwise). `drive` is signed, gain·mix. It is a pure function of the committed state; the trial's sample is kept.
    - `accept(): void`: commits the last trial;
    - `line(): number`: the committed line;
    - `sample(): { tp67: number; tp66: number; tp65: number; line: number }`: the last trial's nodes, read at accept.
  - `classicDetector(band, baselineControlV, h, diodeLaw: DiodeLaw, placement: RestPlacement): DetectorModel` (as implemented: no `law` parameter, which nothing used; `placement` is "base" or, for the rest-only control, "solved", through `placedCircuit`/`solvedRestEb`). It is the existing `preStep`/`lineStep`/`state` code moved verbatim from `createCompressor`. `trial` takes `Math.abs(drive)` exactly as `phi` does now, and `accept` assigns `state` exactly as `step()` does now.
  - `elementsDetector(band, baselineControlV, h, diodeLaw, observer?: ElementsObserver): DetectorModel` (as implemented), over `elementsCircuit(band, diodeLaw, CARD_ELEMENTS, ...)`, `detectorRest`, `elementsRestState` and the step. `rest` is 0 (decision 3); `trial` keeps the trial; `accept` checks it and commits its `next`. After the decision 13 speed-up (1d7bc59) a trial is `elementsTrial` (the step's solve without its on-return residual check), the accepted trial is checked (`checkElementsTrial`) before its state is committed, and a trial whose drive equals the last trial's bit for bit is that trial; every value is `elementsStep`'s, tested against the frozen b99b7f8 copies.
  - `createCompressor(law, sampleRateHz, options, observer?: CompressorObserver)`: the test-only observer (`trial(drive)`, `elements(result)`).
- `createCompressor` picks `elementsDetector` when `detectorElementsOf(options) === "card"`, and `classicDetector` otherwise. `phi` calls `detector.trial(drive)`, and `step()` calls `detector.accept()`. Everything else (the make-up filter, the limiter, the loop solve, `controlVolts`, `restVolts`, `lastSample`) is unchanged in expression and order.
- `DETECTOR_VARIANTS` gains, after the six, in the design §5 order, each with its base's options plus `detectorElements: "card"`:
  - `block-model-with-elements`: settled `settled-block-model-with-elements`, C6 `c6-block-model-with-elements`;
  - `gain-corrected-with-elements`: `settled-gain-corrected-with-elements`, `c6-gain-corrected-with-elements`;
  - `exponential-rectifier-with-elements`: `settled-exponential-rectifier-with-elements`, `c6-exponential-rectifier-with-elements`;
  - `gain-corrected-exponential-rectifier-with-elements`: `settled-gain-exp-rectifier-with-elements`, `c6-gain-exp-rectifier-with-elements`;
  - `exponential-all-with-elements`: `settled-exponential-all-with-elements`, `c6-exponential-all-with-elements`;
  - `gain-corrected-exponential-all-with-elements`: `settled-gain-exp-all-with-elements`, `c6-gain-exp-all-with-elements`.
  - Each label is its base's label plus ", with the detector's omitted elements (control-line leak, Qn09 BC169 law with base current, two-anode rectifier with its bias path)".
  - `export function baseVariantOf(id: string): DetectorVariant` returns the base of a "-with-elements" id, and throws for an unknown id or a base id.
- Under 4(b) (decision 4), the rest-only controls:
  - `CompressorOptions` gains `detectorRestPlacement?: "solved"`, valid only without `detectorElements` (a compressor given both throws, naming them). `classicDetector` then takes `eb = theveninEb − T_rest`, with T_rest the absolute tp65 of `detectorRestFor(band, diodeLaw, CARD_ELEMENTS, baselineControlV)`. Nothing else changes.
  - `REST_ONLY_CONTROLS: readonly DetectorVariant[]` in `detector-variants.ts`, one per base, with id `<base id>-rest-only`, its base's options plus `detectorRestPlacement: "solved"`, and cache labels `settled-<base cache stem>-rest-only` and `c6-<base cache stem>-rest-only` (used only under 4(c)). They are not in `DETECTOR_VARIANTS`.
- [ ] **Step 1: The move, alone, and commit it** (review Minor 12).
  - Create `src/detector-model.ts` with `DetectorModel` and `classicDetector`. Move the classic code out of `createCompressor` verbatim, and route `phi` and `step()` through it. Add no option, no variant and no test that needs either.
  - Update the `Compressor.restVolts()` doc comment (compressor-sim.ts:65) only in Step 3, when the elements exist.
  - Run `test/compressor-sim.test.ts`, `test/detector-step.test.ts` and `test/block-sim.test.ts`, and typecheck. The six existing variants pass bit-identical against both frozen copies with only the move done.
  - Commit and push: "Research: the compressor reaches its detector through DetectorModel".
- [ ] **Step 2: Write the failing tests** for the elements, the variants and the invariants.
  - `test/detector-model.test.ts`:
    - `a rejected trial leaves every state as it was` (design §10; review Minor 22), per diode law, band 2, over 2000 samples of a 1 kHz drive of 1 V peak. Before each accepted trial, 1-5 rejected trials run (fixed seed), whose signed drives are drawn from two sources:
      - the trial drives a compressor actually generates. A −20 dBV 1 kHz run of the base variant's compressor is recorded through a test-only hook in the test's setup, one run per law;
      - a uniform draw in [−10, 10] V.

      The run gives `toBe` on every accepted sample and line, against one that runs only the accepted trials;
    - the same for `classicDetector`;
    - `continuity across Qn09's boundary in the compressor's trial loop` (review Important 2 and Minor 27), each new variant, band 2. The input is a −10 dBV 1 kHz burst for 50 ms, then silence for 200 ms.
      - Premise, asserted first: at least one accepted sample flips `qn09Active`. It is read through the test-only observer. If no flip occurs, the test fails as vacuous, and the burst level or length is raised in the test, with the reason stated.
      - At each flipping sample, |ΔT| and |ΔL| are at most twice the largest of the five accepted samples on each side;
    - `convergence as h halves` (design §10; review Minor 23): the elements step on a synthetic splitter drive A·sin(2πft), `CARD_ELEMENTS`, each law, bands 2 and 3. **Replaced per decision 13 (operator, 2026-12-15).** The criterion below failed under pwl and exponential-rectifier (the classic detector fails it by more), so it was left out of fc3422b (whose commit body did not say so). Its replacement follows decision 13 (exponential-all: second-order ratios; pwl and exponential-rectifier: within the classic detector's own change, *a clause superseded by the operator's second note of 2026-12-15: printed side by side, unasserted*), with a reference at h/32 and a phase-robust window mean besides L(t). As decided by the operator (decision 13, 2026-12-15), `test/detector-convergence.test.ts` asserts second-order convergence for exponential-all at 1 kHz on the 10-cycle window mean (e(h/2)/e(h) ≤ 0.3, e(h/4)/e(h/2) ≤ 0.3, e(h/2) < 10 µV), and prints, unasserted, the elements and classic detectors' errors side by side for pwl, exponential-rectifier and 5 kHz (both quantities, every h). These errors are carried into the detector-stages report as a stated numerical uncertainty (Task 10).
      - Fixed amplitudes A ∈ {0.3 V, 1.5 V} peak span weak and strong rectifier conduction. The test asserts that the 0.3 V case raises tp67 by more than 1 mV.
      - f ∈ {1 kHz, 5 kHz}, at h = 1/48000, 1/96000 and 1/192000, compared at t = 0.1 s on the shared sample.
      - |L(h/2) − L(h/4)| < |L(h) − L(h/2)|, and |L(h/2) − L(h/4)| < 10 µV;
    - under 4(b): `the rest-only control equals its base bit for bit while Qn09 conducts in both`, over a −40 dBV 1 kHz run, band 2. The test asserts that Qn09 never cuts off in the run. It also checks that the rest-only `eb` equals theveninEb − T_rest;
    - under 4(b): `detectorRestPlacement with detectorElements throws, naming both`.
  - `test/detector-variants.test.ts`:
    - the twelve ids in order;
    - every cache label distinct, including `REST_ONLY_CONTROLS`' under 4(b);
    - each new variant's options equal its base's plus `detectorElements: "card"`;
    - `baseVariantOf`;
    - `counterpart laws equal base laws` (Review Focus 11, review Critical 1). For each new variant, the base's elements are built as `createCompressor` builds them, keyed on `diodeLaw === "exponential-all"`:
      - the PWL values from `detectorCircuit`, or `exponentialPreNetwork(diodePair("1N914","1N914"))` and `integratorDiodes()`.
      - The counterpart's `elementsCircuit(band, diodeLaw, CARD_ELEMENTS, ...)` branch laws must have the same kind.
      - Each must give the same current on a grid of branch voltages (−1 V to 1.2 V in 1 mV steps), within 1e-15 A + 1e-12 relative. PWL is max(0, (v − thr)/ohm). Exponential is the pair's `current(v)`, and for the pre-integrator the network's own current at a fixed Cn10 history.
      - An exponential-rectifier counterpart with exponential integrator diodes fails it;
    - the existing `detectorStagesAt's line agrees with controlVoltsAt` test (detector-variants.test.ts:56) runs over twelve variants. Raise its 600 s timeout to cover them, measured in this task, and state the new value in the commit (review Important 7).
  - `test/compressor-sim.test.ts`: switch Task 2's filter to the typed `detectorElementsOf(v.options) === "none"`; the six existing variants still pass against both frozen copies (Review Focus 1).
  - `test/block-sim.test.ts` (review Important 7), changes to tests, not to the model:
    - `restVolts is the frame's rest` (block-sim.test.ts:146) is extended: 0 when `detectorElementsOf(options) === "card"` (decision 3); otherwise restLevel for PWL and 0 for the exponential laws, as now. Its name becomes "restVolts is the frame's rest: restLevel for PWL, 0 for the exponential laws and for the elements";
    - `lastSample().line equals controlVolts() less the baseline plus restVolts()` (block-sim.test.ts:115) runs over twelve variants. Its initial-sample assertion (every node at `restVolts()`) holds under decision 3 and is kept unchanged;
    - the observer test (block-sim.test.ts:89) runs over twelve. Raise `VARIANTS_TIMEOUT_MS` as measured.
  - `test/compressor-elements.test.ts`:
    - `zero signal holds every node at rest`: under each new variant, x = 0 for 0.2 s. Every `lastSample()` field is within 1 µV of 0, `restVolts()` is 0, and `controlVolts()` is within 1 µV of baselineControlV, per band (Review Focus 2);
    - `KCL and capacitor residuals stay under their limits in the compressor`: a −30 dBV 1 kHz run, 0.1 s, each new variant, band 2. The residuals are read from `elementsDetector`'s last accepted result through the test-only observer.
  - The test-only observer and hook are optional arguments of `createCompressor`, as `BlockObserver` is of `createBlockModel`. They change no output; the bit-identity tests run without them.
- [ ] **Step 3: Implement** the option, `elementsDetector`, the variants and, under 4(b), the rest-only controls.
  - `DetectorModel.trial` returns the stepped line in the detector's own frame, whose rest is `rest` (review Minor 11). `classicDetector` returns `trialLine.line` unchanged, so `controlVolts()` keeps `baseline + state.line − rest` in the same float expression.
  - Update the `Compressor.restVolts()` doc comment to "restLevel for the PWL law, 0 for the exponential laws and for the detector elements (each node relative to its own solved rest)".
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS. Then run the full suite once, detached (Global Constraints), with nothing else running.
- [ ] **Step 5: Benchmark** (decision 13). Write `scripts/bench-detector-elements.ts`, after `bench-detector-exp.ts`.
  - One session, nothing else running. Time 2 s `controlVoltsAt(options, f, level, 48000)` for every variant (twelve; under 4(b) and 4(c), the rest-only controls too), at f ∈ {1000, 5000} Hz and level ∈ {−40, −20} dBV, one at a time.
  - Project per decision 13. Take each base's measured time and the committed report's run time (7852 s for the six), scale by each new variant's measured ratio to its base, and add the replay sections (Task 8 re-runs the benchmark with them) and Task 10's check run.
  - Put the table and the projection in the commit body. If the projection exceeds four hours, the controller stops before Task 12 and presents decision 13's options to the operator.
- [ ] **Step 6: Commit and push.** Message: "Research: six detector variants with the omitted elements".

### Task 8: Replay: the rectifier configurations (R2) and the elements from tp66 (R3)

**Files:**
- Create: `src/detector-replay-elements.ts`.
- Modify: `src/detector-stages-card.ts` (`rebasedTrace`).
- Test: `test/detector-replay-elements.test.ts`.

**Interfaces:**
- `type ReplayForm = "isolated" | "loaded"`; `REPLAY_FORMS`.
- `diodeLawOf(law: RectifierLaw): DiodeLaw` maps `pwl` to `pwl`, `exponential-rectifier` to `exponential-rectifier`, and `exponential-rectifier-and-pre` to `exponential-all`. That is the variant the law stands for in `detector-replay.ts`'s header; the loaded form's integrator diodes follow it.
- `replayRectifierConfig(band, law: RectifierLaw, config: RectifierConfig, form: ReplayForm, a: Float64Array)`. It returns `{ tp67: ReplayWindow; tp66: ReplayWindow; anodeDrops: { anode1: number; anode2: number } | null; rest: DetectorRest }`:
  - `anodeDrops` is null outside configuration 3, as `DetectorRest.anodeDrops` is: configuration 2's anodes are ideal sources at 3.8 V ± a, not nodes, and configuration 1 has none (Task 6 review);
  - the topology is `{ rectifier: config, downstream: form === "isolated" ? "none" : "elements", drive: "splitter" }`;
  - it runs at `REPLAY_SAMPLE_RATE_HZ` for `REPLAY_SAMPLES` from the topology's own rest, the signed `a` repeated periodically (`checkInput` as `detector-replay.ts`);
  - it reads `REPLAY_WINDOW_SAMPLES` windows (rises relative to that rest) and each anode's mean drop below 3.8 V over the last window.
- `replayElementsFromTp66(band, law: DiodeLaw, tp66: Float64Array)`. It returns `{ tp65: ReplayWindow; line: ReplayWindow; tp66: ReplayWindow; qn09CutOffSamples: number; rest: DetectorRest }`:
  - the topology is `{ rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" }`, its rest from `detectorRestFor` (decision 10);
  - `tp66` is already rebased onto the model's absolute tp66 rest; the drive passed to the step is its departure from that rest.
- `rebasedTrace(trace: StageTrace, node: TraceNode, zeroMean: number, modelRest: number): Float64Array`: any node's trace rebased onto a model rest, the same arithmetic as `replayFollower`. `replayFollower` itself is left unchanged.
- Reuse `detector-replay.ts`'s `Windows`, `checkInput`, `periodic` and `integratorStepFor` by exporting them from that file (review Minor 20). It is an export change only: no change to their bodies or to the existing functions.
- Under 4(b): `replayIntegratorRestOnly(band, law: IntegratorLaw, rectifierLaw: RectifierLaw, follower: Float64Array)`. It is `replayIntegrator`'s loop over the same law's circuit with `eb` placed by the solved rest: theveninEb − T_rest, with T_rest from `detectorRestFor(band, diodeLawOf(rectifierLaw), CARD_ELEMENTS, ...)`. It returns the same shape as `replayIntegrator`, and gives R3's existing integrator replay its rest-only row (decision 4(b)).
- [ ] **Step 1: Write the failing tests:**
  - `configuration-1 isolated replay agrees with replayRectifier within 1e-9 V` for each law, on the vendored band 2 −40 dBV drive (Review Focus 8);
  - `under the exponential laws configurations 1 and 2 give the same replay within 1e-12 V` (decision 6);
  - `replay of the zero-signal splitter traces leaves tp67 and tp66 at rest within 1 µV`, for every law × configuration × form (Review Focus 8);
  - `replayElementsFromTp66 of the zero-signal pre-integrator trace leaves tp65 and the line at rest within 1 µV`, per diode law;
  - `the loaded and isolated forms differ only downstream` (review Important 4), under configuration 3:
    - the isolated rest's tp67 − tp66 is 0;
    - the loaded rest's, under PWL and exponential-rectifier (the pair PWL and off, which the test asserts), is Rn36·I_B0 within 1e-12 V;
    - under exponential-all it is V, with V/Rn36 + diodePair("1N914","1N914").current(V) = I_B0, solved by bisection in the test, within 1e-12 V. The pair is in parallel with Rn36, so V ≤ Rn36·I_B0;
  - under 4(b): `replayIntegratorRestOnly equals replayIntegrator while Qn09 conducts throughout` (asserted: zero cut-off samples in both), within 1e-12 V on the vendored band 2 −40 dBV follower trace;
  - `replays use 64 kHz, 128000 samples and 6400-sample windows`;
  - `replayElementsFromTp66 on the vendored band 2 −40 dBV trace is stable: |lastWindowChangeVolts| < 1 mV`, per law.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Re-run the benchmark** with the replay sections (decision 13): one band, one level, each law × configuration × form, and each law of R3 under the elements. Update the projection in the commit body; the gate applies as in Task 7.
- [ ] **Step 6: Commit and push.** Message: "Research: replay of the rectifier configurations and of the elements from tp66".

### Task 9: The comparison under the new rows

Depends on decisions 4, 8-11 and 17 being approved; it implements them as approved. Row labels come from the requested configuration, never from `rest.topology` or `circuit.topology`, which report the effective one (configuration 1 under an exponential law is "two-diodes") (Task 3 review note).

**Files:**
- Modify: `src/detector-stages-rules.ts` (the new reading literals), `src/detector-stages-closed-loop.ts` (the ratios under the new variants).
- Create: `src/detector-stages-elements.ts` (R2 configuration rows, the tested anode-bias increment, the loading effect, R3 element rows, the rest diagnostic).
- Test: `test/detector-stages-closed-loop.test.ts`, `test/detector-stages-elements.test.ts`.

**Interfaces:**
- Rules:
  - `R2_CONFIG_HEADING(law, config, form)`: decision 8's heading;
  - `R3E_READINGS = { weakens, supports, departsBelow }`, with decision 10's wording;
  - `type ElementsReading` added to `StageReading`.
- Closed loop:
  - `ClosedLoopTransferRow["quantity"]` widens to `"rectifier efficiency" | "tp66/tp67" | "tp65/tp66" | "line/tp65"`;
  - `bandRows` takes the variant's `detectorElementsOf(options)`. Under "card" the three ratios are `kind: "transfer"` rows read by `transferReading` (decision 9). Under "none" they stay `kind: "constructed"` rows, unchanged;
  - `variantScale` keeps reading `DETECTOR_VARIANTS`, now twelve.
- `src/detector-stages-elements.ts`:
  - `interface ConfigRow extends ReplayStageRow`-like fields, with `config`, `form`, `heading`;
  - `compareReplayConfig(band, level, law, config, form, replay, card, circuit, gainLaw, seam): ConfigRow[]`: decision 4's R2 rule, unchanged in thresholds, eligibility and discriminating;
  - `anodeBiasTested(config3: ConfigRow, config2: ConfigRow, card, circuit, gainLaw, estimateIncrementVolts): { incrementVolts; lineEquivalentVolts; gainEffectDb; estimateIncrementVolts }`, unscored;
  - `loadingEffect(loaded: ConfigRow, isolated: ConfigRow, ...)`, unscored;
  - `interface ElementsR3Row`: tp65 and line rows with decision 4's raw figures, `agrees`, `nearBoundary`, `discriminating`, `excluded`, the reading; plus descriptive `modelTp65OverTp66`, `modelLineOverTp65` beside the card's;
  - `compareElementsR3(band, level, law: DiodeLaw, replay, card, circuit, gainLaw, seam: boolean): ElementsR3Row[]` (decision 10; the pre-integrator trace seam excludes);
  - `interface RestDiagnosticRow` (decision 11) and `restDiagnostic(band, law, rest: DetectorRest, zeroMeans, anodeBiasZeroSignal, baselineControlV): RestDiagnosticRow`, with no reading field. It includes the base variant's implied Qn09 rest current and cut-off margin beside the counterpart's (decision 4);
  - `countedOnce(row: ConfigRow): { counted: boolean; note: string | null }` (decision 17): configuration-1 isolated rows note "already counted in the parent R2 table", and exponential-law configuration-2 rows note "same circuit as configuration 1, not counted again". Both are printed with their figures and readings, and left out of the counts;
  - under 4(b): `restOnlyRows(variant, stages: readonly BandStages[], level, card, drives, circuits, laws)`. These are the (C) rows of a rest-only control, with every figure as `compareClosedLoop` gives it but `reading: null`, `agrees: null` and no count. Beside each base row, the two step differences: base to rest-only, and rest-only to counterpart.
- [ ] **Step 1: Write the failing tests:**
  - `under the existing variants the (C) ratios still read "no reading: ... by construction"` (Review Focus 9);
  - `under a new variant a ratio that agrees reads "weakens tp66/tp67, under this variant, ..."`, `above reads "supports ..."`, `below reads "... departs below the card"`, on hand-built `BandStages`;
  - `a configuration row reads by decision 4's R2 rule under its heading`;
  - `the tested anode-bias increment is configuration 3 less configuration 2, carried at the card's downstream transfer, and carries no reading`;
  - `the loading effect is loaded less isolated and carries no reading`;
  - `an R3 element row reads by the 0.25 dB stage rule; a pre-integrator trace seam excludes it; a non-discriminating row is marked so`;
  - `the rest diagnostic carries no reading and enters no score`;
  - `eligible counts include the new rows per table, per band and in total`;
  - `duplicate rows are printed but counted once` (decision 17; review Important 9): a configuration-1 isolated row and an exponential configuration-2 row carry their notes and are absent from the counts, and the counts equal those of the distinct circuits;
  - under 4(b): `rest-only rows carry no reading and no count`, and `the two step differences sum to the base-to-counterpart difference within 1e-15`.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.** Keep `detector-stages-closed-loop.ts` at 500 lines or fewer.
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: the comparison's readings of the detector elements".

### Task 10: The detector-stages report under the elements

**Files:**
- Create: `src/detector-stages-elements-report.ts` (formatting of the new sections; it scores and reads nothing).
- Modify: `scripts/detector-stages-comparison.ts` (stays at 500 lines or fewer; the new sections' loops call the replays and `detector-stages-elements.ts`, and the lines come from the formatter).
- Test: `test/detector-stages-report.test.ts` (formatter cases).

- [ ] **Step 1: Write the formatter and its tests.** The report gains, and states:
  - in its header: this plan's approved decisions 4, 8-11 and 17, quoted verbatim from this plan file at run time (`planSection`), with the plan's blob hash, beside the parent's quotes. The script refuses to run if a quoted decision still carries "(proposal;" (review Minor 26);
  - under 4(b): each rest-only control's (C) rows between its base and its counterpart, and its R3 integrator replay row beside the existing one, unscored, with the step differences;
    - **Operator, 2026-12-15 (Task 10 review):** R3's rest-only rows print only the base-to-rest-only step, with the stated reason: R3 under the elements is driven from the card's tp66, not from its follower, so the counterpart is a different replay. Kept as built.
  - the rest diagnostic (decision 11), per band and law;
  - (R2) per law, configuration and form: the rows under decision 8's heading. Beside configuration 3: the tested anode-bias increment and the card-side estimate. Beside each loaded row: the loading effect. Under the exponential laws, decision 6's note that configurations 1 and 2 are one circuit. The counts per law, configuration and form;
  - (R3) the existing sections unchanged, then "R3 under the elements" per law: the rows, the descriptive ratios, the cut-off count, and the statement of decision 10 that R3 does not test the base-current omission;
  - (C) under all twelve variants, each new variant after its base, with the ratio readings of decision 9;
  - the omissions that remain, listed: the splitter's source resistance (design §9, approved); every stand-in parameter decision 2 lists as omitted (RB, RE, RC, VAF, VAR, IKF, IKR, ISC, NC, BR, NR, XTI, XTB, EG, the charge parameters), with VAF's order of size (decision 2), unscored; ISE/NE under 2(a); the rectifier diodes' RS (as `detector-exp.ts`); Cn07;
  - the duplicate rows' counting rule (decision 17), stated beside the R2 counts;
  - the summary: the readings the outcomes meet, as "supports", "weakens" or "departs below", never as a cause found.
- [ ] **Step 1b: The numerical uncertainty (decision 13, operator 2026-12-15).** The report states the elements detector's discretisation error at 48 kHz as a numerical uncertainty, printed beside the readings and unscored: per diode law, the error at h = 1/48000 s against the h/32 reference, from `test/detector-convergence.test.ts`'s method, on both quantities (the line at the shared sample, and the 10-cycle window mean). The classic detector's error is printed beside it. Where 48 kHz has no sample-synchronous window (5 kHz), the report says so. No reading uses it, and it enters no count. The formatter test covers the lines.
- [ ] **Step 2: Run the formatter tests and typecheck.** Expected: PASS.
- [ ] **Step 3: Run the script once as a check, detached, with (C) limited to the six existing variants** (decision 14; review Minor 24): `nohup bun scripts/detector-stages-comparison.ts --existing-variants-only > <scratchpad>/stages.log 2>&1 &`, not concurrently with the full test suite. The flag restricts only (C); every replay section runs in full. Without the flag the script runs all twelve, and the flag is refused by name in any other position. Record the run time for decision 13's projection.
  - Before running, the controller confirms the operator's approval is recorded in this plan (decisions section), so the quoted text is the approved text.
  - It completes.
  - Its (C) control-line means for the six existing variants still equal `data/control-voltage-comparison.txt`'s, to the printed digits (`lineMeanMismatches`). The new variants' are checked in Task 12, once the control-voltage report has them.
  - Its base-variant lines are unchanged against the committed report apart from the fingerprint, run time and the header additions.
  - The report it writes is not committed here; Task 12 regenerates it at the final fingerprint. Restore the committed file with `git checkout -- docs/a-type-encoder/research/data/detector-stages-comparison.txt`.
- [ ] **Step 4: Commit and push** the formatter, the script and the tests. Message: "Research: the detector-stages report under the elements".

### Task 11: The sensitivity and control-voltage scripts under twelve variants

This task changes scripts only (review Minor 13). If a `src/` change proves necessary here, it lands in this task, before Step 4 records the final fingerprint.

**Files:**
- Modify: `scripts/detector-sensitivity.ts`, `scripts/control-voltage-comparison.ts`.

- [ ] **Step 1: Sensitivity script.**
  - The header says twelve variants.
  - Each new variant is printed beside its base: the C3 summary lines and the mean error per level as pairs (`baseVariantOf`). The per-variant C3 by-level blocks and the C6 tables include all twelve (decision 12).
  - The rest block prints, beside the exponential rest points, the solved absolute rest per band and diode law (decision 11's model columns).
  - Existing lines keep their exact text.
- [ ] **Step 2: Control-voltage script.**
  - "six" becomes "twelve" in its header and text.
  - The new variants' rows follow the existing ones, each after its base.
  - The rules and their text are unchanged; (i) is unchanged by construction.
- [ ] **Under 4(c) only:** both scripts also run `REST_ONLY_CONTROLS`, each printed between its base and its counterpart, labelled as controls, with C3/C6 and (i)-(iv) as for a variant. No reading is drawn from a control beyond what each report's unchanged rules give, and the report states that the controls are diagnostics.
- [ ] **Step 3: Typecheck.** Run each script's argument and fixture checks with a dry start: start each detached and kill it after its header is written. Confirm the header with `head`, and do not commit the outputs.
- [ ] **Step 4: Check that no `src/` change is pending** (`git status --short tools/a-type-encoder-research/src` is empty) and record `modelFingerprint()`: this is the final fingerprint.
- [ ] **Step 5: Commit and push.** Message: "Research: the sensitivity and control-voltage scripts under twelve variants".

### Task 12: The invariants, then the reports at the final fingerprint

No new code.

- [ ] **Step 1: The invariants first** (design §10: "these run before the regeneration starts").
  - Run the full `bun test` detached and wait with bounded waits. Every test passes, including Review Focus 1-11's.
  - Nothing else runs meanwhile.
  - The decision 13 gate has been applied: either the projection is under four hours, or the operator has chosen how to run it.
- [ ] **Step 2: Regenerate, detached, in order, one at a time** (each `nohup ... > <scratchpad>/<name>.log 2>&1 &`, watched with bounded waits, resumable from `.plausibility-cache/`):
  1. `bun scripts/plausibility.ts`;
  2. `bun scripts/detector-sensitivity.ts`;
  3. `bun scripts/control-voltage-comparison.ts`;
  4. `bun scripts/detector-stages-comparison.ts`.
- [ ] **Step 3: Check, by script where a figure is involved.**
  - All four reports print `modelFingerprint()`'s value.
  - `plausibility-report.txt`: `git diff` shows only the fingerprint and run-time lines (decision 14).
  - The other three: every pre-existing line for the block model and the six existing variants is unchanged, apart from the fingerprint, run time and the wording this plan changes. List each changed pre-existing line with its classification. Apply the parent's decision 6 rule to any number-only change.
  - The detector-stages report's (C) control-line means equal the control-voltage report's model means, to the printed digits, for all twelve variants.
  - Any other change stops the task and is reported to the operator.
- [ ] **Step 4: Commit and push** the four reports, with Step 3's classification in the commit body. Message: "Research: reports regenerated at the detector-elements fingerprint".

### Task 13: Record the outcomes

**Files:**
- Modify: `docs/a-type-encoder/research/detector.md` ("Corrections not in the record": the leak, Qn09 and the anode-bias path now available as variants, with pointers; line 8's card-value list gains `BC169.IS`, `BC169.NF` (and under 2(b) `ISE`, `NE`) and the verifier's new count).
- Modify: `docs/a-type-encoder/research/open-questions.md` (A1, A2 and A3: "Since compared (detector elements)").
- Modify: `docs/a-type-encoder/research/plausibility.md` (a "Detector elements against the card" section).
- Modify: `docs/a-type-encoder/research/README.md` (the data rows for the three reports say twelve variants; the P8 row points to this plan and the new section).
- Modify: `tools/a-type-encoder-research/README.md` (the new modules and the benchmark script).

- [ ] **Step 1: Write decision 15's additions.**
  - Every figure is quoted from the regenerated reports. Every reading is one of the approved rules, applied as written: the parent's decisions 3 and 4, and decisions 4, 8-11 and 17.
  - State whether band 2's excess closes under the new variants, as the reports give it, stage by stage, without concluding beyond the rules.
  - Nothing is adopted.
- [ ] **Step 2: Check every figure** in the additions, and every figure the documents already quote from the four regenerated reports, against those reports with a script, not by eye. Update any figure that moved (decision 14). Expected: all match.
- [ ] **Step 3: Commit and push.** Message: "Research: detector-elements outcomes in the open questions".

### Task 14: Hand-off

- [ ] **Step 1:** The controller reports to the operator:
  - the outcomes per the approved rules;
  - whether band 2's excess closes under the new variants, and stage by stage where the change lands (R2 per configuration and form, R3 under the elements, (C) under twelve);
  - the run-time figures;
  - any line Task 12 classified.

  What follows for A1-A3, and whether any variant is taken further, is the operator's call.

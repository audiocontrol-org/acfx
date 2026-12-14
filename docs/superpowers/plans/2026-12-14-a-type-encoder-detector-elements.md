# A-Type Encoder Detector Elements Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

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

**Not yet approved.** The design settles these, and they are not reopened: all four elements; as new variants, one per existing variant; the three reruns; the zero-signal rest mapped onto the gain law's baselineControlV, with the elements acting on departures from rest; NF and IS vendored beside BF; the splitter's source resistance left out and listed as an omission in the report (design §9, approved). Each decision below is a recommendation from the controller, for the operator to approve or change. Decisions 2, 4 and 6 come from grounding the design in the code. Each says plainly what the code showed. Decisions 8-11 are the new reading rules the design leaves to this plan (design §6, §9).

1. **Vendoring BC169.IS and BC169.NF.** As the design says (§4), through `MODEL_SPECS` in `src/audit-models.ts` and `scripts/build-card-values.ts`.
   - The local audio-circuits checkout (`/home/orion/work/audio-circuits-work/cat22`, branch feature/cat22) is at d751e113, not at the audit commit. The build script refuses unless HEAD is the audit commit. So Task 1 adds a temporary detached `git worktree` at a53fdee5 in the session scratchpad and builds from it. It removes the worktree afterwards (`git worktree remove`, then `git worktree prune`). The feature/cat22 checkout is never switched, and nothing is committed in audio-circuits.
   - The diff of `card-values.json` must show exactly two added entries, `BC169.IS` (1.8e-14 A) and `BC169.NF` (0.9955), each Estimated, method "derived", source `lib/sim/models/BC169.spice`. Under 2(b) it shows four.
   - `card-values-verify.txt` is regenerated from the same worktree: 337 entries (339 under 2(b)), 0 mismatches.
   - Two provenance rows (design §7): `BC169.IS` and `BC169.NF`, each a "card value" row in the detector group, used only by the elements variants.
2. **Qn09's base current: the stand-in's own recombination term.**
   - The design's law gives I_B = I_E/(BF + 1). `BC169.spice` also carries ISE = 5.0e-14 and NE = 1.46, a base-emitter recombination current ISE·(e^(Vbe/(NE·V_T)) − 1), which the card's ngspice simulation includes.
   - The controller's scratch calculation (not a result of this plan) puts Qn09's rest at about 19 µA under the PWL rectifier rest and about 25 µA under the exponential. There the ISE term is about 71 and 86 nA, against 48 and 63 nA from BF. As designed, the model's base current would be about 40% of what the card's own device model draws at the same emitter current.
   - Options:
     - (a) As designed: IS, NF and BF only. The ISE/NE omission is stated in the code header and the report, unsized.
     - (b) Also vendor `BC169.ISE` and `BC169.NE`, and take I_B = I_C/BF + ISE·(e^(Vbe/(NE·V_T)) − 1). This amends design §3.2 and §4: four entries, not two, in the card-values diff (decision 1).
   - **Recommended: (b).** The base current is one of the four elements the operator chose to add. As designed it would be undersized against the card's own device model by more than half, and R2-loaded and (C) would read that undersized element. The cost is two vendored values and one term. Tasks 1 and 3 carry the (b) changes as marked steps ("under 2(b)"). They are skipped if (a) is chosen.
   - The other stand-in parameters stay omitted under either option, and the report lists them: RB, RE and RC (under 1 Ω), VAF (Early effect), IKF (high injection), and the charge parameters.
3. **The rest frame.** The design says "every node's rest in the relative frame is its DC value less that solution's". The plan reads that as each node relative to its own solved rest. So every node is 0 at rest, `restVolts()` is 0 for the new variants, and `controlVolts()` is baselineControlV + line. The probe's rises (mean less `restVolts()`) then stay correct for every node. The other reading, one common shift by the line's rest, would give every node a different rest, which `DetectorSample` and `detectorStagesAt` cannot carry. **Recommended: the per-node reading.** Both readings give the same control voltage.
4. **What the absolute rest solve changes by itself.** Taking no rest quantity from the card (design §3) has two consequences the operator should see.
   - Rn38 ∥ Rn39's Thevenin voltage (9.1 V·Rn38/(Rn38 + Rn39), about 2.171 V) is placed against the solved absolute tp65. The existing variants place it against baselineControlV (`detectorCircuit`'s `eb`). So the new variants' Qn09 rest current, and so their cut-off boundary, are the solve's own, not the existing variants'.
   - The PWL rectifier's own rest cathode is 3.353 V; the exponential's is 3.584 V (detector-sensitivity-report.txt). So the PWL counterparts' solved tp65 sits about 0.22 V below the exponential counterparts'. Qn09's rest current then differs between laws: about 19 against 25 µA, and d₀ about 48 against 52 mV (controller's scratch figures, not results).
   - **Recommended: as designed.** The report prints every solved rest beside the card's (decision 11), and the absolute offset stays out of every reading through the mapping.
5. **Qn09's cut-off is the law's own boundary.** The law is Vbe = NF·V_T·ln(1 + I_C/IS), so Vbe(0⁺) = 0. The step evaluates I_E = 0 for Vbe ≤ 0 and the law above it, so tp65 and the line are continuous across the boundary by construction. In absolute volts, cut-off is tp65 ≥ tp66. In the relative frame it is ΔV₆₅ − ΔV₆₆ ≥ Vbe(I_E0). The step reports `qn09Active` (Vbe > 0). **Recommended.**
6. **The three rectifier configurations (design §3.3) in the code.**
   - *Single source, PWL law.* The present |a| behind r_02 is restated in absolute volts, exactly as `preIntegratorStep`'s regions define it. It is an ideal source at `rectifierRest(band, 1e-4).restCathodeV` + |a|, behind `r02`, that can only source current. Pulled to 3.2 V through Rn35, it reproduces `restLevel`'s rest.
   - *Single source, exponential laws.* There is no |a|-behind-r_02 model to restate. `exponentialPreIntegratorStep` already models two diodes on ideal anodes at 3.8 V ± a (`I(u + s − p) + I(u − s − p)`). So under the exponential laws, configurations 1 and 2 are one circuit. The code builds configuration 1 as configuration 2 under those laws, a test pins that they agree, and R2 prints both rows with the note "configurations 1 and 2 are one circuit under this law (detector-exp.ts already has two diodes on ideal anodes)". The topology change (1 to 2) is then read only under PWL. **Recommended**; the alternative, a new one-diode exponential construct, is not in the present model and would be a model change of its own.
   - Under PWL, two diodes on their own anodes both conduct at rest (the 0.6 V bias exceeds the 0.446 V threshold). Near rest the drive's two halves then cancel, until |a| exceeds the anode headroom. This is the topology effect design §3.3 names, and it is reported, not corrected.
7. **The solver.**
   - One Newton system per sample over every node voltage and every exponential junction voltage. Junctions are limited by `pnjlim`, as `detector-exp-integrator.ts` does. Qn09's Vbe is one of those junctions. The rest solve is the same system with every capacitor open.
   - PWL branches (the PWL rectifier diodes, the PWL Dn04-Dn05 pair, Dn06-Dn07 and Dn08) are handled by region search. Each region fixes every PWL branch on or off, and Newton solves the region (smooth, since Qn09 and any exponential junction are smooth). The first consistent region is accepted. The search tries the committed sample's region first, then the rest in a fixed order. This follows the existing PWL steps' "try the regions and keep the consistent one". No root solve is nested inside another (ruling R5, `detector-exp-network.ts`).
   - The Newton start is a function of the committed state only, never of an earlier trial. A rejected trial therefore cannot change any later result (design §10).
   - On return, the step checks every KCL residual under 1e-12 A and every capacitor's trapezoidal residual under 1e-12 V. It throws on a larger residual, on non-convergence or on no consistent region, naming band, law, topology, drive and committed state.
   - **Recommended** (for the reviewer to check against the design; it is a technical choice, not a scope one).
8. **R2 under the configurations (proposal; design §6, §10).**
   - R2 runs each rectifier law × the three configurations × two forms:
     - *isolated*: the rectifier and pre-integrator only, tp66 loaded by Rn37/Cn10 alone (Qn09 absent), so the configurations alone differ;
     - *loaded*: the full downstream network the law's variant uses (Qn09 on the BC169 law with base current, the integrator with the law's diodes, and the leak), held the same across the pair.
   - Each row reads by decision 4's R2 rule, unchanged. The reading's heading names the law, configuration and form: "the rectifier stage as modelled: <law>, <configuration>, <form>". The isolated single-source rows keep the parent's tp66 note that they include Qn09's base-current omission. The loaded rows carry no such note.
   - Beside each configuration-3 row, unscored and without a reading:
     - the tested anode-bias increment (the configuration-3 rise less the configuration-2 rise, same law and form), carried to the line, with its gain effect;
     - beside it, the parent's card-side estimate (`anodeBiasEstimateVolts`, the increment) for comparison.
   - Beside each loaded row, unscored and without a reading: the loading effect (loaded less isolated, same configuration). It is the base current's effect on tp67 and tp66 at the card's drive.
9. **(C) under the new variants (proposal; design §6).**
   - Under the six new variants, tp66/tp67, tp65/tp66 and line/tp65 are no longer 1 by construction. Each reads by decision 4's (C) rule, as the rectifier efficiency does:
     - agrees: "weakens <ratio>, under this variant, as a source of the excess";
     - otherwise, with a positive gain effect: "supports <ratio>, under this variant, as a source of the excess";
     - with a negative one: "<ratio>, under this variant, departs below the card".
   - Under the six existing variants the three rows stay as they are: "no reading: the model's ratio is 1 by construction; ...".
10. **R3 under the elements (proposal; design §6, §10).**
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
11. **The rest diagnostic (proposal; design §3).** Per band and diode law, the report prints the new variants' solved absolute rest:
    - both anodes, tp67, tp66, tp65 and the line;
    - d₀, I_E0, I_B0 and Vbe(I_E0); each anode's drop; every quiescent diode current;
    - the largest KCL residual.

    Beside them, the card's zero-signal means (rectifier, pre-integrator, follower, control), the card's tp65 − line, and the parent's card-side anode-drop estimate at zero signal (2.7234 mV in bands 1-2). It is a diagnostic. It enters nothing and gives no reading.
12. **The C3 sensitivity under twelve variants.**
    - `scripts/detector-sensitivity.ts` already runs C3 stock gain and C6 at 48 kHz for every variant. It does so for all twelve. Each new variant is printed beside its base (design §6), and the rules are C3's and C6's, unchanged.
    - C6 for the six new variants roughly doubles that part of the run. The design names only C3. **Recommended: run C6 for all twelve as well**, as the script does for every variant now. The alternative is C3 only for the new six. It is the operator's call.
    - The script also prints the rest diagnostic's absolute rest per band and law (decision 11), beside the exponential rest points it prints now.
13. **Run-time gate.**
    - Task 7 measures the cost of one 2 s `controlVoltsAt` run per new variant against its base and projects the regeneration's run time.
    - The design expects about two hours for the four reports. If the projection exceeds four hours, the controller reports the projection to the operator before Task 12 starts. Nothing is dropped to shorten it.
14. **Fingerprint and regeneration.** As the parent plan's decision 6.
    - `modelFingerprint()` hashes all of `src/` and `card-values.json`, so Tasks 1-11 each move it. Task 12 regenerates all four reports at the final fingerprint, a full recompute. No `src/` change follows Task 12; any that does requires another regeneration.
    - In the regenerated reports, every figure of the block model and of the six existing variants is unchanged. In `plausibility-report.txt` only the fingerprint and run-time lines may change. In the other three, the base variants' existing lines must be unchanged, apart from the fingerprint and run time and the wording this plan changes. The new lines are additions.
    - The platform-drift rule of the parent's decision 6 applies, operator 2026-12-14. Any changed base line is classified as number-only, with no count, status or verdict changed, and committed with that evidence. Anything else stops the task and is reported to the operator, not explained away.
    - The committed reports were regenerated on Linux (05d061e), on this machine, so no drift is expected.
15. **Documents.** As design §7.
    - detector.md, "Corrections not in the record": the leak, Qn09 (Vbe law and base current) and the anode-bias path are available as variants, with a pointer to their results.
    - open-questions.md A1, A2 and A3 each gain a "Since compared (detector elements)" bullet.
    - plausibility.md gains a "Detector elements against the card" section.
    - README.md's data rows and P8 row are updated.
    - provenance.md is regenerated (decision 1).
    - They state outcomes against the approved rules, and no conclusion beyond them.
16. **Execution.** Subagent-driven, with a separate implementer and reviewer per task, as the parent plan.

## Global Constraints

- **Where.** Work in `/home/orion/work/acfx-work/dolby-a-encoder` (branch feature/dolby-a-encoder); the research tool is `tools/a-type-encoder-research`.
- **Bun** is at `~/.bun/bin`, not on PATH: `export PATH=$HOME/.bun/bin:$PATH`.
- **Checks.**
  - Typecheck: `bunx tsc --noEmit -p tools/a-type-encoder-research`.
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
  - After Task 2, no task changes a helper the frozen copies import from `@/` (`diode.ts`, `junction-newton.ts`, `detectorCircuit`/`restLevel`/`restState`, `exponentialRectifier`/`exponentialCircuit`/`exponentialRestState`, `limiter-table.ts`, `gain-law.ts`, `gain-element.ts`, `bilinear.ts`, `analog.ts`, `detector.ts`). A task that must change one first freezes it the same way.
  - Comparisons are side by side on the running machine, never against stored hashes (memory: platform last-ulp drift).
- **Tests of the new elements** use independently derived circuit equations: hand-solved networks, the existing independent implementations, identities of the circuit. They never use agreement with the card (design §8 risk 7). No test asserts a card-agreement outcome.
- **Long runs.** Task 12's regeneration runs detached with nohup, uses the run caches (resumable), and is watched with bounded waits. Expect about two hours (decision 13).
- **Process.**
  - Commit and push each coherent unit. Commit messages end with the session's trailer lines; there is no other AI attribution.
  - No git hooks; never `--no-verify`; never bare `git stash`.
  - An agent never authors acceptance criteria for its own artifact. The reading rules are the operator's (decisions 8-11 once approved; the parent's decisions 3 and 4).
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
   - The rest solve is checked against an independent hand solve (nested scalar bisection in the test) for the PWL and exponential-all laws.
3. **d₀'s sign** (design §3.1, §8 risk 3). Tests (Task 6), under PWL:
   - attack current is zero for ΔV₆₅ − ΔV_line < V_attack − d₀ − 1e-9 V and positive above V_attack − d₀ + 1e-9 V;
   - release likewise at ΔV_line − ΔV₆₅ = V_release + d₀;
   - a step with ΔV₆₅ − ΔV_line between V_attack − d₀ and V_attack conducts attack, which the existing `integratorStep` would not.
   - Under the exponential laws, each integrator diode's current equals its law (the independent `DiodePair.current` of `detector-exp-network.ts`) at d₀ + Δ. No threshold is asserted.
4. **Qn09's law and cut-off** (design §8 risk 4). Tests (Tasks 3 and 6):
   - Vbe(I_E) − Vbe(I_E0) equals NF·V_T·ln(I_E/I_E0) within 1e-10 V for I_E ≥ 1 µA;
   - I_B = I_E/(BF + 1) (plus the ISE term under 2(b));
   - a falling tp66 drives I_E monotonically to 0 with tp65 and the line continuous;
   - after cut-off, the line decays as the hand-solved cut-off network does.
5. **The joint solve and the trial loop** (design §8 risk 5, §10). Tests (Tasks 6 and 7):
   - every KCL residual (both anodes, tp67, tp66, tp65, the line) under 1e-12 A, and every capacitor's trapezoidal residual under 1e-12 V, in every accepted step of a −30 dBV run;
   - a run with rejected trials interleaved gives bit-identical results to the same run without them;
   - continuity across Qn09's boundary;
   - convergence as h halves, at representative C3 frequencies and levels.
6. **The anode-bias path and the topology** (design §8 risks 6 and 8). Tests (Task 6):
   - zero drive leaves both anodes at rest;
   - in the periodic steady state under a symmetric drive, each anode's mean drop is Rn33 times its diode's mean current, and that is Rn33·I/2 with I the model's own mean rectifier current (the circuit identity, not the card's estimate);
   - reversing the drive (a → −a) gives the same tp67, tp66, tp65 and line within 1e-12 V, with the anodes swapped;
   - at zero drive both diodes carry their rest currents.
7. **Solver correctness kept apart from agreement** (design §8 risk 7). The new elements' tests check against hand-solved networks and circuit identities only (Global Constraints). The reviewer checks that no test of Tasks 3-8 reads a card value other than component values and rails.
8. **Frames in replay.**
   - Tests (Task 8): an R2 replay of the zero-signal splitter traces leaves tp67 and tp66 at rest within 1 µV, in every configuration and form.
   - An R3 replay of the zero-signal pre-integrator trace leaves tp65 and the line at rest within 1 µV.
   - Every rise is a model mean less that configuration's own solved rest.
   - The configuration-1 isolated replay agrees with the existing `replayRectifier` within 1e-9 V (an independent cross-check of the new solver).
9. **Readings only where approved.** Tests (Task 9):
   - under the six existing variants, the (C) ratio rows still read "no reading: ... by construction";
   - under the new variants they read by decision 9;
   - R2 and R3 rows read by decisions 8 and 10, and the unscored sizes (anode-bias increment, loading effect, rest diagnostic) carry no reading.
10. **The card-values diff.** Task 1's diff of `card-values.json` adds exactly two entries (four under 2(b)) and changes nothing else.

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
  - Remove the worktree: `git -C /home/orion/work/audio-circuits-work/cat22 worktree remove <worktree>`, then `git -C ... worktree prune`. Confirm with `git worktree list` that only the cat22 checkout remains, still at d751e113 on feature/cat22.
- [ ] **Step 5: Check the diff by script, not by eye.** Parse `git show HEAD:docs/a-type-encoder/research/data/card-values.json` and the working file. The working file's entries are the committed entries with exactly `BC169.IS` and `BC169.NF` (and under 2(b) `BC169.ISE`, `BC169.NE`) added, every other entry deep-equal, `auditCommit`, `toleranceDefaults` and `semiconductors` unchanged. `git diff --stat` on the file shows only insertions.
- [ ] **Step 6: Provenance rows.**
  - In `provenance-detector.ts`, add two rows in the detector group (four under 2(b)), method "card value":
    - "all bands: Qn09 saturation current IS (detector-elements variants only; enters the increments only through ln(1 + I_C/IS))", card `["BC169.IS"]`;
    - "all bands: Qn09 emission coefficient NF (detector-elements variants only; sets the Vbe slope NF·V_T)", card `["BC169.NF"]`.
  - Their `obtained` text states the stand-in's limits (Zetex BC414B set; the drawing prints BC169C; no claim rests on the absolute Vbe). Source: `src/qn09.ts` (created in Task 3); design §4.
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
- `src/qn09.ts` (header: BC169 stand-in parameters; omitted RB, RE, RC, VAF, IKF and the charge parameters, and ISE/NE under 2(a)):
  - `interface Qn09Model { is: number; nf: number; bf: number }` (under 2(b) also `ise: number; ne: number`);
  - `qn09Model(): Qn09Model` from `cardValue("BC169.IS")`, `"BC169.NF"`, `"BC169.BF"` (and ISE, NE). `cardValue` already throws on a missing designator.
  - `interface Qn09Point { vbe: number; iC: number; iE: number; iB: number; gE: number; gB: number; active: boolean }`. g is the derivative in Vbe.
  - `qn09AtVbe(m, vbe): Qn09Point`. For vbe ≤ 0: every current and conductance 0, `active` false. Otherwise:
    - iC = IS·expm1(vbe/(NF·V_T));
    - iE = iC·(BF + 1)/BF;
    - iB = iC/BF (plus ISE·expm1(vbe/(NE·V_T)) under 2(b), with iE = iC + iB).
  - `qn09Vbe(m, iE): number`, the inverse for iE ≥ 0: NF·V_T·log1p(BF/(BF + 1)·iE/IS) under 2(a); a bracketed solve under 2(b), used only by tests and the rest diagnostic. It throws for iE < 0.
  - `qn09Limit(m): JunctionLimit` for `pnjlim` (vt = NF·V_T, vcrit from IS), with `JunctionLimit` from `@/junction-newton`.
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
  - `elementsCircuit(band, law: DiodeLaw, topology, baselineControlV): ElementsCircuit`. The PWL laws reuse `detectorCircuit`'s thresholds and on-resistances. The exponential laws use `diodeModel("1N914")` for the rectifier (`junction`), a 1N914 pair for the pre-integrator under exponential-all (`junctions`), and `integratorDiodes()`'s junctions for attack and release. Under the exponential laws, "single-source" builds "two-diodes" (decision 6).
- [ ] **Step 1: Write the failing tests.**
  - `qn09.test.ts`:
    - `qn09Model reads IS, NF and BF from the card values`;
    - `Vbe increment is NF·V_T·ln(IE/IE0) within 1e-10 V for IE from 1 µA to 1 mA` (Review Focus 4);
    - `base current is IE/(BF + 1)` (under 2(b): plus ISE·expm1(Vbe/(NE·V_T)), and iE = iC + iB);
    - `at and below Vbe = 0 every current is 0 and active is false; the currents are continuous at 0`;
    - `qn09Vbe inverts qn09AtVbe within 1e-12 V`;
    - `gE and gB match central differences within 1e-6 relative`.
  - `detector-elements-circuit.test.ts`:
    - `leakOhm is Rn10 + Rn11 ∥ Rn12 per band`, from `cardValue`;
    - `theveninEb and rb are the Rn38/Rn39 divider from rail_9v1`;
    - `PWL branch laws equal detectorCircuit's thresholds and on-resistances`;
    - `exponential-all's attack and release are integratorDiodes()'s junctions`;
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
  - `interface Companion { k: number; base: number }`, the trapezoidal companion of one capacitor: i = (v − base)/k, with k = h/(2C).
  - `type Mode = { kind: "rest" } | { kind: "step"; c08: Companion | null; c09: Companion | null; c10: Companion; c06: Companion | null }`. In "rest" every capacitor is open.
  - `type Drive = { node: "splitter"; a: number } | { node: "tp66"; volts: number }`. The splitter drive is signed: anode 1 is driven by +a and anode 2 by −a. tp66 is absolute.
  - `interface Layout`: the index of each unknown present for the topology and law. Node voltages first; then the exponential junction voltages (rectifier d1 and d2 under an exponential rectifier law; the pre-integrator pair's junction vj under exponential-all; Qn09's vbe under downstream "elements"; attack a1 and a2 and release r under exponential-all).
  - `layoutFor(circuit): Layout`.
  - `type Region = number`: a bit per PWL branch present (rectifier d1, d2 or the single source; pre; attack; release), set when on.
  - `residuals(circuit, layout, mode, drive, region, x): { f: number[]; jac: number[][] }`:
    - KCL rows, in amperes:
      - each anode (configuration 3): Cn0x's current + (3.8 − A)/Rn33 − I_d;
      - tp67: rectifier current − (P − 3.2)/Rn35 − pre-integrator current;
      - tp66: pre-integrator current − I_B − Cn10 branch current. Rn37 is in series with Cn10, so in "step" mode the branch current is (Q − base)/(Rn37 + k), and in "rest" mode it is 0;
      - tp65: I_E − (T − theveninEb)/rb − integrator current;
      - line: integrator current − L/leakOhm − Cn06's current (0 in "rest").
    - Junction rows, in volts: each junction voltage against its branch voltage, with RS where the law has it, as `solveRegion` writes them. Qn09: vbe − (Q − T).
    - Under drive "tp66", Q is not an unknown and the rectifier and pre-integrator rows are absent. Under downstream "none", T, L and Qn09 are absent and I_B is 0.
  - `kclResidualsA(...)`: `Partial<Record<ElementsNode, number>>` at a solution, and `capacitorResidualsV(...)` for each capacitor in "step" mode (v − base − k·i).
- `detector-elements-solve.ts`:
  - `interface Solution { x: Float64Array; region: Region; iterations: number }`;
  - `solveElements(circuit, mode, drive, start: { x: Float64Array; region: Region }, label: string): Solution`:
    - Newton with `solveLinear`, junction steps limited by `pnjlim` (`junctionLimit` per diode model, `qn09Limit` for vbe);
    - converged when no step is limited and every |Δx| < 1e-14 V;
    - at most 200 iterations per region;
    - PWL region search per decision 7: `start.region` first, then every other region in ascending order. Consistency: an "on" PWL branch has its voltage ≥ threshold − 1e-12 V (the single source: source voltage − P ≥ −1e-12 V); an "off" branch has it ≤ threshold + 1e-12 V;
    - after convergence it checks `kclResidualsA` under 1e-12 A and `capacitorResidualsV` under 1e-12 V;
    - it throws on non-convergence, on no consistent region or on a residual over its limit, with `label`, band, law, topology, drive and the start.
- [ ] **Step 1: Write the failing tests:**
  - `the Jacobian matches central differences of the residuals within 1e-6 relative`: for each law × topology (every `RectifierConfig` × `Downstream`, and drive "tp66"), in "rest" and "step" mode, at a random point (fixed seed) and each region;
  - `a converged step's KCL residuals are under 1e-12 A at every node and each capacitor's trapezoidal residual is under 1e-12 V`, over a −30 dBV 1 kHz drive sequence of 2000 samples, per law, in band 2 (Review Focus 5);
  - `exactly one region is consistent, or every consistent region gives the same solution within 1e-12 V`, under PWL on a grid of drives and committed states (test-only exhaustive search);
  - `the solution does not depend on start.region`: the same solution within 1e-12 V from every start region;
  - `non-convergence throws, naming band, law, topology and drive`, with an iteration cap forced through a test-only parameter (the cap is an argument with no default; the module's call sites pass 200).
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
  - `volts: { anode1: number | null; anode2: number | null; tp67: number; tp66: number; tp65: number | null; line: number | null }`, all absolute. The anodes are null unless configuration 3; tp65 and the line are null under downstream "none".
  - `d0: number | null` (tp65 − line); `iE0`, `iB0`, `vbe0: number | null`;
  - `anodeDrops: { anode1: number; anode2: number } | null` (each Rn33·I_k);
  - `currents: { rectifier1: number; rectifier2: number; pre: number; attack: number; release: number; leak: number }`, with absent branches 0 and named in the header;
  - `kclResidualsA: Partial<Record<ElementsNode, number>>`; `maxResidualA: number`;
  - `x: Float64Array; region: Region`: the solution, which the step starts from.
- `detectorRest(circuit: ElementsCircuit): DetectorRest`: `solveElements` in "rest" mode with zero drive (for drive "tp66", the tp66 of the matching splitter-driven rest, passed in as `tp66RestVolts`, required for that drive and refused otherwise). It starts from a fixed point built from the rails (anodes at 3.8 V, tp67 at 3.4 V, tp66 = tp67, tp65 = tp66 − 0.55 V, line = tp65 − 0.05 V, junctions at their branch voltages) and region 0, then every region.
- `detectorRestFor(band, law, topology, baselineControlV)`: a convenience that builds the circuit. For drive "tp66" it first solves the `CARD_ELEMENTS` rest of the same band and law for tp66.
- [ ] **Step 1: Write the failing tests:**
  - `the rest's KCL residual is under 1e-12 A at every node`, per band (1-4) × law (three) × topology (every configuration × downstream, and drive "tp66") (Review Focus 2);
  - `PWL CARD_ELEMENTS rest equals a hand solve`. The hand solve is a nested bisection in the test, independent of the module:
    - outer in tp67 P: 2·I_k = (P − 3.2)/Rn35 + I_B, with I_k = max(0, (3.8 − P − thr)/(r_on + Rn33));
    - inner in I_E: T = (P − Rn36·I_E/(BF + 1)) − NF·V_T·ln(1 + BF/(BF + 1)·I_E/IS) and I_E = (T − Eb)/rb + T/(leakOhm + Rn40);
    - it asserts first that d₀ is below the PWL attack threshold, so the integrator diodes are off, and that the pre pair is off.
    - The test also asserts that no card-agreement value is read. Every node agrees within 1e-9 V, I_E0 within 1e-15 A, d₀ = T·Rn40/(leakOhm + Rn40) within 1e-12 V;
  - `exponential-all CARD_ELEMENTS rest equals a hand solve` using the independent `DiodePair.current` (`diodePair`, `singleDiode`) for the pre pair and the integrator diodes and `diodeCurrent` for the rectifier, within 1e-9 V;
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
  - per node, relative to the rest (decision 3): `tp67`, `tp66`, `tp65`, `line`, `anode1`, `anode2` (null where absent);
  - `iE`, `iB`, `qn09Active`;
  - `currents` (as `DetectorRest.currents`);
  - `kclResidualsA`, `capacitorResidualsV`;
  - `next: ElementsState`: the state to commit if this trial is accepted.
- `elementsStep(circuit, rest, state, drive: Drive, h): ElementsResult`. It builds each capacitor's companion from `state` (base = v + k·i), calls `solveElements` from `state.start`, and computes `next`. It never mutates `state`. The splitter drive is signed; the drive "tp66" is relative to the rest's tp66, and the step adds it to the absolute rest.
- [ ] **Step 1: Write the failing tests** in `test/detector-elements-step.test.ts`:
  - `zero drive from rest stays at rest within 1e-12 V for 1000 steps`, per law and topology;
  - `d₀ in the PWL conditions` (Review Focus 3): drive "tp66" with a PWL integrator, from rest, then ΔV₆₅ − ΔV_line swept through V_attack − d₀ ± 1e-6 V by an imposed tp66 ramp. Attack current is 0 below and positive above. Likewise release at ΔV_line − ΔV₆₅ = V_release + d₀. A step where ΔV₆₅ − ΔV_line lies between V_attack − d₀ and V_attack conducts attack, and the existing `integratorStep`, given the same relative tp66 and line, does not;
  - `exponential integrator diodes carry their law at d₀ + Δ`: each step's attack and release currents equal `diodePair("1N914","SFD108").current(d₀ + Δ)` and `singleDiode("1N914").current(−(d₀ + Δ))` within 1e-15 A + 1e-9 relative;
  - `a falling tp66 takes I_E smoothly to 0`: under drive "tp66", ramp tp66 down by 1 V over 2 ms. I_E is non-increasing to 0, `qn09Active` turns false once, and tp65 and the line change by no more than the hand bound per step (|ΔT| ≤ |Δtp66| + 1e-9 V; |ΔL| ≤ |ΔT|·h/(Cn06·Rn40) + 1e-12 V) (Review Focus 4);
  - `the step's KCL and capacitor residuals are under their limits in every accepted step`, over 0.1 s of a −30 dBV 1 kHz splitter drive, per law, `CARD_ELEMENTS`, band 2;
  - `reversing the drive gives the same outputs` (Review Focus 6): a → −a over 0.1 s gives tp67, tp66, tp65 and line within 1e-12 V, with anode1 and anode2 swapped within 1e-12 V;
  - `with both drives at zero both rectifier diodes carry their rest currents`;
  - `the step never mutates its state` (deep-equal before and after).
- [ ] **Step 2: Write the failing hand-solved tests** in `test/detector-elements-hand.test.ts` (design §8 risk 7). Each derives its expectation in the test from the circuit equations, not from the module:
  - `the leak divider`: PWL, drive "tp66", hold tp66 at rest + 1 mV (checked below V_attack − d₀ so no integrator diode conducts). After 30 τ, ΔL = ΔT·leakOhm/(leakOhm + Rn40) within 1e-12 V, and ΔT = 1 mV − (Vbe(I_E) − Vbe(I_E0)) with I_E from the hand-solved scalar KCL at tp65, within 1e-12 V;
  - `the leak's τ`: the same with a +10 µV hold. The first 200 samples of ΔL follow the trapezoidal recurrence of the hand-linearised two-node network within 1e-4 relative. The network is tp65 with the follower's small-signal conductance dI_E/dVbe at I_E0, 1/rb and 1/Rn40; the line with 1/Rn40, 1/leakOhm and Cn06. The test states that the tolerance covers the linearisation;
  - `the follower with base current at fixed drive`: drive "tp66" held at three absolute values. In the steady state I_B = I_E/(BF + 1) (or the 2(b) law) and T = tp66 − Vbe(I_E), with I_E from the hand-solved KCL, within 1e-12 V;
  - `tp66 carries Qn09's base current through Rn36`: splitter drive zero, PWL, configuration 1, downstream "elements". At rest tp67 − tp66 = Rn36·I_B0 within 1e-12 V (Dn04-Dn05 off);
  - `the cut-off network's decay`: after cut-off (from the falling-tp66 run held low), the line follows L(n+1) − L∞ = z·(L(n) − L∞) within 1e-12 V, with z = (1 − h/(2τ))/(1 + h/(2τ)), τ = Cn06·((rb + Rn40) ∥ leakOhm) and L∞ = Eb·leakOhm/(leakOhm + rb + Rn40). The test first asserts that Dn08 stays off (line − tp65 below V_release);
  - `the two-anode rectifier with its bias path in the steady state` (Review Focus 6): configuration 3, downstream "none", a symmetric 1 kHz drive of 1 V peak for 2 s (29 τ of Rn33·Cn08). Over the last 100 cycles, mean(3.8 − A_k) = Rn33·mean(I_dk) within 1e-9 V for each anode, mean(I_d1) = mean(I_d2) within 1e-12 A, and so each drop is Rn33·I/2, with I the model's own mean rectifier current;
  - `zero drive leaves both anodes at rest`.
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
    - `trial(drive: number): number`: the stepped line, relative to the rest. `drive` is signed, gain·mix. It is a pure function of the committed state; the trial's sample is kept.
    - `accept(): void`: commits the last trial;
    - `line(): number`: the committed line;
    - `sample(): { tp67: number; tp66: number; tp65: number; line: number }`: the last trial's nodes, read at accept.
  - `classicDetector(band, law, baselineControlV, h, diodeLaw: DiodeLaw): DetectorModel`. It is the existing `preStep`/`lineStep`/`state` code moved verbatim from `createCompressor`. `trial` takes `Math.abs(drive)` exactly as `phi` does now, and `accept` assigns `state` exactly as `step()` does now.
  - `elementsDetector(band, law, baselineControlV, h, diodeLaw): DetectorModel`, over `elementsCircuit(band, diodeLaw, CARD_ELEMENTS, ...)`, `detectorRest`, `elementsRestState` and `elementsStep`. `rest` is 0 (decision 3); `trial` keeps the `ElementsResult`; `accept` commits its `next`.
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
- [ ] **Step 1: Write the failing tests.**
  - `test/detector-model.test.ts`:
    - `a rejected trial leaves every state as it was` (design §10). Over 2000 samples of a −30 dBV 1 kHz drive, per diode law, an elements detector that runs 1-5 extra rejected trials (fixed seed, drives from 0 to 4 V) before each accepted one gives `toBe` on every accepted sample and line, against one that runs only the accepted trials;
    - the same for `classicDetector`;
    - `continuity across Qn09's boundary in the compressor's trial loop`: a −20 dBV burst then silence, band 2. tp65 and the line have no step larger than the hand bound of Task 6 at any sample where `qn09Active` changes;
    - `convergence as h halves` (design §10): elements step on a synthetic splitter drive A·sin(2πft), bands 2 and 3, f ∈ {1 kHz, 5 kHz}, A at the −40 and −30 dBV cells' drive amplitudes (taken from a short `detectorStagesAt` run's `driveRms`·√2, recorded in the test's own setup), at h = 1/48000, 1/96000 and 1/192000, compared at t = 0.1 s on the shared sample. |L(h/2) − L(h/4)| < |L(h) − L(h/2)|, and |L(h/2) − L(h/4)| < 10 µV.
  - `test/compressor-sim.test.ts`: switch Task 2's filter to the typed `detectorElementsOf(v.options) === "none"`; the six existing variants still pass against both frozen copies (Review Focus 1).
  - `test/detector-variants.test.ts`:
    - the twelve ids in order;
    - every cache label distinct;
    - each new variant's options equal its base's plus `detectorElements: "card"`;
    - `baseVariantOf`.
  - `test/compressor-elements.test.ts`:
    - `zero signal holds every node at rest`: under each new variant, x = 0 for 0.2 s. Every `lastSample()` field is within 1 µV of 0, `restVolts()` is 0, and `controlVolts()` is within 1 µV of baselineControlV, per band (Review Focus 2);
    - `KCL and capacitor residuals stay under their limits in the compressor`: a −30 dBV 1 kHz run, 0.1 s, each new variant, band 2. The residuals are read from `elementsDetector`'s last accepted result through a test-only observer argument.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.** Move the classic code first. Run Review Focus 1's tests before adding `elementsDetector`; they must pass bit-identical with only the move done. Commit that move on its own ("Research: the compressor reaches its detector through DetectorModel"), then add the elements and the variants.
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS. Also run `test/block-sim.test.ts`, whose observer test loops over every variant; raise its timeout if the twelve need it, and state the new timeout in the commit.
- [ ] **Step 5: Benchmark** (decision 13).
  - Time one 2 s `controlVoltsAt(options, 1000, -40, 48000)` per variant, all twelve, one at a time, with nothing else running. Write `scripts/bench-detector-elements.ts`, after `bench-detector-exp.ts`.
  - Project the regeneration's run time from each new variant's ratio to its base and the parent's 48-minute sensitivity run.
  - Put the table and the projection in the commit body. If the projection exceeds four hours, the controller reports it to the operator before Task 12.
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
  - the topology is `{ rectifier: config, downstream: form === "isolated" ? "none" : "elements", drive: "splitter" }`;
  - it runs at `REPLAY_SAMPLE_RATE_HZ` for `REPLAY_SAMPLES` from the topology's own rest, the signed `a` repeated periodically (`checkInput` as `detector-replay.ts`);
  - it reads `REPLAY_WINDOW_SAMPLES` windows (rises relative to that rest) and each anode's mean drop below 3.8 V over the last window.
- `replayElementsFromTp66(band, law: DiodeLaw, tp66: Float64Array)`. It returns `{ tp65: ReplayWindow; line: ReplayWindow; tp66: ReplayWindow; qn09CutOffSamples: number; rest: DetectorRest }`:
  - the topology is `{ rectifier: "two-diodes-bias-path", downstream: "elements", drive: "tp66" }`, its rest from `detectorRestFor` (decision 10);
  - `tp66` is already rebased onto the model's absolute tp66 rest; the drive passed to the step is its departure from that rest.
- `rebasedTrace(trace: StageTrace, node: TraceNode, zeroMean: number, modelRest: number): Float64Array`: any node's trace rebased onto a model rest, the same arithmetic as `replayFollower`. `replayFollower` itself is left unchanged.
- Reuse `detector-replay.ts`'s `Windows` and `checkInput` by exporting them from that file (an export change only; no change to their bodies or to the existing functions).
- [ ] **Step 1: Write the failing tests:**
  - `configuration-1 isolated replay agrees with replayRectifier within 1e-9 V` for each law, on the vendored band 2 −40 dBV drive (Review Focus 8);
  - `under the exponential laws configurations 1 and 2 give the same replay within 1e-12 V` (decision 6);
  - `replay of the zero-signal splitter traces leaves tp67 and tp66 at rest within 1 µV`, for every law × configuration × form (Review Focus 8);
  - `replayElementsFromTp66 of the zero-signal pre-integrator trace leaves tp65 and the line at rest within 1 µV`, per diode law;
  - `the loaded and isolated forms differ only downstream`: under configuration 3 the loaded rest's tp67 − tp66 = Rn36·I_B0 + the pre pair's quiescent drop (exponential-all) within 1e-12 V, and the isolated rest's is 0;
  - `replays use 64 kHz, 128000 samples and 6400-sample windows`;
  - `replayElementsFromTp66 on the vendored band 2 −40 dBV trace is stable: |lastWindowChangeVolts| < 1 mV`, per law.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: replay of the rectifier configurations and of the elements from tp66".

### Task 9: The comparison under the new rows

Depends on decisions 8-11 being approved; it implements them as approved.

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
  - `interface RestDiagnosticRow` (decision 11) and `restDiagnostic(band, law, rest: DetectorRest, zeroMeans, anodeBiasZeroSignal): RestDiagnosticRow`, with no reading field.
- [ ] **Step 1: Write the failing tests:**
  - `under the existing variants the (C) ratios still read "no reading: ... by construction"` (Review Focus 9);
  - `under a new variant a ratio that agrees reads "weakens tp66/tp67, under this variant, ..."`, `above reads "supports ..."`, `below reads "... departs below the card"`, on hand-built `BandStages`;
  - `a configuration row reads by decision 4's R2 rule under its heading`;
  - `the tested anode-bias increment is configuration 3 less configuration 2, carried at the card's downstream transfer, and carries no reading`;
  - `the loading effect is loaded less isolated and carries no reading`;
  - `an R3 element row reads by the 0.25 dB stage rule; a pre-integrator trace seam excludes it; a non-discriminating row is marked so`;
  - `the rest diagnostic carries no reading and enters no score`;
  - `eligible counts include the new rows per table, per band and in total`.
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
  - in its header: this plan's approved decisions 8-11, quoted verbatim from this plan file at run time (`planSection`), with the plan's blob hash, beside the parent's quotes;
  - the rest diagnostic (decision 11), per band and law;
  - (R2) per law, configuration and form: the rows under decision 8's heading. Beside configuration 3: the tested anode-bias increment and the card-side estimate. Beside each loaded row: the loading effect. Under the exponential laws, decision 6's note that configurations 1 and 2 are one circuit. The counts per law, configuration and form;
  - (R3) the existing sections unchanged, then "R3 under the elements" per law: the rows, the descriptive ratios, the cut-off count, and the statement of decision 10 that R3 does not test the base-current omission;
  - (C) under all twelve variants, each new variant after its base, with the ratio readings of decision 9;
  - the omissions that remain, listed: the splitter's source resistance (design §9, approved); the stand-in's RB, RE, RC, VAF, IKF and charge parameters; ISE/NE under 2(a); the rectifier diodes' RS (as `detector-exp.ts`); Cn07;
  - the summary: the readings the outcomes meet, as "supports", "weakens" or "departs below", never as a cause found.
- [ ] **Step 2: Run the formatter tests and typecheck.** Expected: PASS.
- [ ] **Step 3: Run the script once as a check, detached** (`nohup bun scripts/detector-stages-comparison.ts > <scratchpad>/stages.log 2>&1 &`, not concurrently with the full test suite).
  - It completes.
  - Its (C) control-line means for the six existing variants still equal `data/control-voltage-comparison.txt`'s, to the printed digits (`lineMeanMismatches`). The new variants' are checked in Task 12, once the control-voltage report has them.
  - Its base-variant lines are unchanged against the committed report apart from the fingerprint, run time and the header additions.
  - The report it writes is not committed here; Task 12 regenerates it at the final fingerprint. Restore the committed file with `git checkout -- docs/a-type-encoder/research/data/detector-stages-comparison.txt`.
- [ ] **Step 4: Commit and push** the formatter, the script and the tests. Message: "Research: the detector-stages report under the elements".

### Task 11: The sensitivity and control-voltage scripts under twelve variants

The last task that may change `src/`: only the provenance check below. Otherwise this task changes scripts only.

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
- [ ] **Step 3: Typecheck.** Run each script's argument and fixture checks with a dry start: start each detached and kill it after its header is written. Confirm the header with `head`, and do not commit the outputs.
- [ ] **Step 4: Check that no `src/` change is pending** (`git status --short tools/a-type-encoder-research/src` is empty) and record `modelFingerprint()`: this is the final fingerprint.
- [ ] **Step 5: Commit and push.** Message: "Research: the sensitivity and control-voltage scripts under twelve variants".

### Task 12: The invariants, then the reports at the final fingerprint

No new code.

- [ ] **Step 1: The invariants first** (design §10: "these run before the regeneration starts").
  - Run the full `bun test` detached and wait with bounded waits. Every test passes, including Review Focus 1-9's.
  - Nothing else runs meanwhile.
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
  - Every figure is quoted from the regenerated reports. Every reading is one of the approved rules, applied as written: the parent's decisions 3 and 4, and decisions 8-11.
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

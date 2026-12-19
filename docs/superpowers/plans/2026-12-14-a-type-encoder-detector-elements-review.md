# Review: A-Type Encoder Detector Elements Implementation Plan

Plan reviewed: `docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md` at 88529eb.
Design: `docs/superpowers/specs/2026-12-14-a-type-encoder-detector-omissions-design.md` (approved ab2f386, recorded 76c588c).
Code read: `tools/a-type-encoder-research/src` (detector-step.ts, detector-exp.ts, detector-exp-network.ts, detector-exp-integrator.ts, detector-amplifier.ts, compressor-sim.ts, detector-replay.ts, detector-variants.ts, block-sim.ts, junction-newton.ts, diode.ts, audit-models.ts, detector-stages-*.ts, run-cache.ts), the tests they name, `card-values.json`, the committed reports, and audio-circuits `git show HEAD:lib/sim/models/BC169.spice` (HEAD d751e113; no diff against a53fdee5).

Counts: 1 Critical, 9 Important, 17 Minor.

## The four design problems the author flagged

**Decision 2 (Qn09's base current is undersized without ISE/NE): confirmed.**
- BC169.spice carries `ISE=5.0E-14 NE=1.46` beside `IS=1.8E-14 NF=0.9955 BF=400`.
- Rest emitter current, PWL rest: tp67 ≈ 3.353 V and Vbe ≈ 0.535 V give T ≈ 2.82 V, and (T − 2.171)/35.8 k + T/2.748 M ≈ 19.3 µA. Exponential rest: tp67 ≈ 3.584 V gives T ≈ 3.04 V and I_E ≈ 25.4 µA.
- I_E/(BF + 1) is 48 and 63 nA. ISE·e^(Vbe/(NE·V_T)) is 71 and 86 nA. So BF alone gives 40-42% of the stand-in's base current at the same I_E.
- The figures are reproduced.

**Decision 6 (under the exponential laws, configurations 1 and 2 are one circuit): confirmed.**
- `exponentialPreIntegratorStep` (detector-exp.ts:104-109) already solves I(u + s − p) + I(u − s − p): two diodes on ideal anodes at 3.8 V ± a, with no Rn33/Rn34 and no Cn08/Cn09. That is design configuration 2.
- No |a|-behind-r_02 construct exists for the exponential laws.

**Decision 4 (the absolute rest solve moves more than the four elements): confirmed.**
- `detectorCircuit` places the Thevenin voltage against baselineControlV: `eb = thevenin − baselineControlV` (detector-step.ts:78). baselineControlV is 2.98 V in bands 1-2 (gain-law-fit.json). So the existing variants' Qn09 rest current is (2.981 − 2.171)/35.8 k ≈ 22.6 µA.
- The solved rests give about 19.3 µA (PWL) and 25.4 µA (exponential). The cut-off margin moves by about ±0.1 V relative to the base variants.
- d₀ is 48 mV (PWL) and 52 mV (exponential).
- This contradicts design §3.2's "The PWL counterparts change only by the four elements". The conflict is inside the design: §3 (review finding 1) against §3.2.

**Decision 3 (per-node or common-shift rest frame): confirmed.**
- `Compressor.restVolts()` is one scalar (compressor-sim.ts:66, 212).
- `detectorStagesAt` takes every node's rise as mean − restVolts() (detector-variants.ts:249-256), and the block-sim tests assert that one rest for every node.
- A common shift would need a per-node rest, which is an interface change. "Cannot carry" really means "cannot carry without changing the interface".
- The per-node reading agrees with the design's own "Δ = departure from rest" (§3.1). Both readings give the same control voltage.

## Findings

### Critical

**1. Under exponential-rectifier, the elements circuit would get exponential integrator diodes (and, by implication, the wrong pre-integrator).**
- *Where:* Task 3, `elementsCircuit` interface, the sentence "The exponential laws use `diodeModel("1N914")` for the rectifier (`junction`), a 1N914 pair for the pre-integrator under exponential-all (`junctions`), and `integratorDiodes()`'s junctions for attack and release". Also Review Focus 3, last bullet ("Under the exponential laws, each integrator diode's current equals its law"), and the Task 6 test `exponential integrator diodes carry their law`.
- *What's wrong:* "under exponential-all" qualifies only the pre-integrator. Read literally, exponential-rectifier gets exponential attack and release diodes. But the base variant `exponential-rectifier` uses the PWL Dn04-Dn05 and the PWL `integratorStep`:
  - compressor-sim.ts:89-102: `preNetwork` and `intDiodes` are non-null only for "exponential-all";
  - detector-replay.ts header: "exponential-rectifier ... (exponential rectifier, PWL Dn04-Dn05)"; IntegratorLaw "pwl" covers the exponential-rectifier variants.
  
  The two exponential-rectifier counterparts would then differ from their bases by an integrator-law change as well as the four elements. No planned test catches it: Task 3 tests only exponential-all's attack and release, and Task 5 hand-solves only PWL and exponential-all.
- *Fix:*
  - State the mapping per law: pwl = PWL rectifier, pre, attack and release; exponential-rectifier = junction rectifier, PWL pre, PWL attack and release; exponential-all = all exponential.
  - Add Task 3 tests that exponential-rectifier's `pre`, `attack` and `release` are `kind: "pwl"` and equal `detectorCircuit`'s.
  - Add a Task 5 rest hand solve for exponential-rectifier, or a check that its integrator diodes are off at rest.
  - In Review Focus 3, say "under exponential-all" for the exponential integrator check. Run the PWL d₀ test under exponential-rectifier as well, since its integrator is PWL.

### Important

**2. The continuity "hand bound" on the line is not a circuit bound, so a correct implementation fails it.**
- *Where:* Task 6, `a falling tp66 takes I_E smoothly to 0`: "|ΔL| ≤ |ΔT|·h/(Cn06·Rn40) + 1e-12 V". Task 7, `continuity across Qn09's boundary` ("the hand bound of Task 6").
- *What's wrong:* The line's step is set by the integrator current, about h·(T − L)/(Rn40·Cn06) plus the diode currents. That depends on the accumulated T − L, not on that sample's ΔT.
- *Evidence (numbers):* Band 2 at h = 1/48000, with a 1 V ramp over 2 ms (96 steps), so |ΔT| ≈ 10.4 mV per step:
  - the bound is 10.4 mV × (1/48000)/(47 k × 2.2 µF) ≈ 2 µV;
  - once T − L reaches −0.4 V, a correct step moves L by about 0.4 × 2.0e-4 ≈ 80 µV.
  
  If Dn08 conducts, the step is larger still. An implementer facing this test is pushed to bend the model.
- *Fix:* Use continuity bounds that hold, for example:
  - |ΔL| ≤ k·|i_prev + i_new|, where k = h/(2·Cn06) and i is the integrator current, computed independently from the returned node voltages;
  - or the jump in T and L at the sample where `qn09Active` flips is no larger than at the neighbouring samples, within a stated factor.
  
  In Task 7, also assert that at least one sample flips `qn09Active`. Otherwise the test is vacuous.

**3. The Vbe-increment test fails as specified under 2(a) and does not apply under 2(b).**
- *Where:* Task 3 `Vbe increment is NF·V_T·ln(IE/IE0) within 1e-10 V for IE from 1 µA to 1 mA`; Review Focus 4, first bullet.
- *What's wrong:*
  - (a) The law is ln(1 + I_C/IS), not ln(I_C/IS). At I_C ≈ 1 µA, ln(1 + x) − ln x ≈ IS/I_C = 1.8e-8, which is 4.6e-10 V after NF·V_T, more than the 1e-10 V tolerance. IE0 is also not stated.
  - (b) Under 2(b), I_E = I_C + I_C/BF + ISE·e^(Vbe/(NE·V_T)) with NE ≠ NF, so ln(I_E/I_E0) is not the law. The error is about 70 µV between 19 µA and 1 mA.
  - Design §8 risk 4 says "for I_E ≫ IS": it is an approximation, not an identity.
- *Fix:* Test the exact identity Vbe(I_C) − Vbe(I_C0) = NF·V_T·ln((IS + I_C)/(IS + I_C0)), in I_C, with IE0 stated (for example 20 µA). Keep NF·V_T·ln(I_E/I_E0) as a looser check under 2(a) only (for example 1e-9 V for I_E ≥ 1 µA). Mark the 2(b) form explicitly.

**4. Task 8's loaded-rest identity is physically wrong for exponential-all.**
- *Where:* Task 8 `the loaded and isolated forms differ only downstream`: "the loaded rest's tp67 − tp66 = Rn36·I_B0 + the pre pair's quiescent drop (exponential-all)".
- *What's wrong:* Dn04-Dn05 is in parallel with Rn36, not in series (detector-exp-network.ts `preAtJunction`: i = x/Rn36 + I_j). So tp67 − tp66 = V, where V/Rn36 + I_pair(V) = I_B0. That is at most Rn36·I_B0, never Rn36·I_B0 plus a drop.
- *Fix:*
  - PWL and exponential-rectifier (pair off): tp67 − tp66 = Rn36·I_B0.
  - exponential-all: V/Rn36 + diodePair("1N914","1N914").current(V) = I_B0, solved in the test, within 1e-12 V.

**5. Decision 4 is not presented as options, and its effect on attribution is not handled.**
- *Where:* Decision 4, "Recommended: as designed", with no alternative.
- *What's wrong:*
  - The design's intent (§1) is "stage by stage where the change lands". The solved rest moves Qn09's rest current by −15% (PWL) or +12% (exponential) relative to the base variants, and with it the cut-off margin. That effect is not one of the four elements and is mixed into every base-to-counterpart difference.
  - It also amends design §3.2's sentence, which the plan should say explicitly.
  - Commandment 5: decisions are to be options with a recommendation.
- *Fix:* Present at least:
  - (a) as designed, stated as an amendment to §3.2;
  - (b) as designed, plus an unscored diagnostic that separates the rest placement. Examples: the classic integrator replay (R3's existing `replayIntegrator`) with `eb` rebased onto the solved T, or the existing variants' cut-off sample counts beside the counterparts';
  - (c) report the base-versus-counterpart rest currents and cut-off margins in the rest diagnostic (decision 11), with a statement that counterpart differences include them.
  
  Recommend one.

**6. The run-time basis is stale, and the projection is likely to trip the gate.**
- *Where:* Decision 13; Task 7 Step 5 ("the parent's 48-minute sensitivity run"); Global Constraints "Expect about two hours"; design §6 cost.
- *Evidence:* The committed sensitivity report at 05d061e says "Run time 7852 s" (2.2 h for six variants). The 48 minutes (2890 s) is from 3a28d81. Plausibility took 733 s at 05d061e against 202 s at 3a28d81, so this shared machine varies about 3-4× with load.
- *What's wrong:*
  - Twelve variants at the most recent rate is over 4 h before counting the new variants' extra cost. Each new trial is a dense Newton solve over 6-11 unknowns, with a PWL region search of up to 32 regions, about 10 trials per sample.
  - A single 1 kHz −40 dBV benchmark cell may under-represent the high-level cells, where regions switch more often.
- *Fix:*
  - Cite both run times and the load variance.
  - Benchmark at least two levels (−40 and −20 dBV) and two frequencies.
  - Project from the base variants' own measured times in the same session, not from a stored figure.
  - Expect the four-hour report to the operator to be likely, and say so.

**7. An existing test will fail with the new variants, and the plan does not say how it changes.**
- *Where:* Task 7 Step 4 mentions only `test/block-sim.test.ts`'s timeout.
- *Evidence:* block-sim.test.ts:146-156 `restVolts is the frame's rest: restLevel for PWL, 0 for the exponential laws` loops over every variant. It asserts `restLevel` when `diodeLaw` is undefined or "pwl", which fails for `block-model-with-elements` and `gain-corrected-with-elements` (rest 0, decision 3).
- *Also affected:*
  - the `Compressor.restVolts()` doc comment (compressor-sim.ts:65);
  - detector-variants.test.ts:56 (600 s timeout, two 2 s runs per variant);
  - block-sim.test.ts:115 (asserts the initial `lastSample()` equals `restVolts()` for every node, which holds under decision 3 but should be checked).
- *Fix:* Name these tests in Task 7. Extend the restVolts test to "0 when `detectorElementsOf(options) === "card"`" and state this as a test change, not a model change. Revisit both timeouts.

**8. The anode-bias tests pass with a wrong capacitor coupling.**
- *Where:* Task 6 `the two-anode rectifier with its bias path in the steady state`; Review Focus 6.
- *What's wrong:*
  - mean(3.8 − A_k) = Rn33·mean(I_dk) and mean(I_d1) = mean(I_d2) hold for any implementation that conserves charge: the mean capacitor current is zero in any periodic steady state. That stays true if Cn08/Cn09 were returned to ground instead of the drive, or if the drive sign or companion orientation were wrong.
  - The test therefore does not check design §3.3's "a_k = drive_k through C_k", which R2's tested anode-bias increment relies on.
- *Fix:* Add a hand-solved linear test. Under PWL near rest, both diodes conduct and the configuration-3 network is linear for |a| ≲ 1 mV (the anode headroom is about (Rn33 + r_on)·I_k). Drive a 100 µV, 10 Hz sine, or a 100 µV step, and compare A_k and tp67 sample by sample with the trapezoidal recurrence of the hand-written linear network (C_k from drive_k to A_k, Rn33 to 3.8 V, r_on to P, Rn35, Rn36 + Rn37 + Cn10), within 1e-12 V.

**9. Duplicate R2 rows are counted twice, and that choice is resolved silently.**
- *Where:* Decision 6 ("R2 prints both rows"); decision 8; Task 9 `eligible counts include the new rows`.
- *What's wrong:*
  - Under the two exponential laws, configurations 1 and 2 are the same circuit, so their rows are identical.
  - Configuration-1 isolated is also, by Review Focus 8, the parent's existing R2 row (within 1e-9 V).
  - If all of these are counted, the eligible and agreeing counts double-count the same readings. Whether they count once, twice, or are printed unscored is a reading-rule choice for the operator.
- *Fix:* Add to decision 8 an explicit proposal, for example "configuration-2 rows under the exponential laws, and configuration-1 isolated rows already in the parent R2 table, are printed but not counted again". Test it in Task 9.

**10. Decision 2(b) does not carry through all the steps it affects.**
- *Where:* Tasks 1, 3, 5 and 6.
- *What's missing:*
  - The Task 5 PWL hand solve hard-codes I_B = I_E/(BF + 1) ("Rn36·I_E/(BF + 1)").
  - Task 6's "follower with base current" says "(or the 2(b) law)" but its I_E inverse is unspecified.
  - `qn09Vbe`'s "bracketed solve" has no bracket or tolerance.
  - `qn09Limit`'s vcrit "from IS" (under 2(b), SPICE-style IS + ISE, as `junctionLimit` does with is + isr).
  - The provenance row texts for ISE and NE are not written (Task 1 gives only IS and NF).
  - The Review Focus 4 bullet "(plus the ISE term under 2(b))" leaves iE = iC + iB unstated there.
  
  A subagent given 2(b) has to invent these pieces.
- *Fix:* Write the 2(b) form of each item next to its 2(a) form.

### Minor

**11. `DetectorModel.trial` is documented as returning the line "relative to the rest".**
- *Where:* Task 7.
- *Problem:* For bit-identity, `classicDetector.trial` must return `trialLine.line` unchanged: the PWL frame's raw value, which is restLevel at rest, not 0. The compressor keeps `baseline + c − rest` (compressor-sim.ts:121, 210). Returning line − rest would change the float expression.
- *Fix:* Say "in the detector's frame (its rest is `rest`)".

**12. Task 7's commit order breaks the typecheck.**
- *Problem:* Step 1 writes failing tests, including the typed `detectorElementsOf` filter and `elementsDetector` tests. Step 3 then commits the move on its own, so the move commit would carry tests that do not typecheck.
- *Fix:* Do the move and its bit-identity run first and commit them. Then write the elements tests.

**13. Task 11's opening sentence points to a step that does not exist.**
- *Problem:* "The last task that may change `src/`: only the provenance check below" has no provenance step in Task 11.
- *Fix:* Remove the sentence or add the step.

**14. Removing the scratch worktree can fail.**
- *Where:* Task 1 Step 4.
- *Problem:* If `node_modules` is symlinked into the worktree, `git worktree remove` refuses, because of the untracked file.
- *Fix:* Delete the symlink first; do not use `--force` silently.

**15. The anode resistor and capacitor assignment is not stated.**
- *Where:* Task 4 residuals.
- *Problem:* "(3.8 − A)/Rn33" is written for each anode. Which anode uses Rn34, and which capacitor is Cn08 or Cn09 (the emitter, +a, drives Dn03 through Cn09; design §3.3), is unstated.
- *Note:* The values are equal in every band (6.8 K, 10 µF; card-values.json), so no number changes. But the reversal test (Review Focus 6) relies on that symmetry, so assert it in the test first.

**16. Configuration 2's anode voltages are not defined in the system.**
- *Where:* Task 4.
- *Problem:* The residuals list anode rows "(configuration 3)" only. Configuration 2's anodes should be stated as ideal 3.8 V ± a (as detector-exp.ts).
- *Fix:* State whether anode1 and anode2 are null in configuration 2 in `ElementsResult`.

**17. The d₀ test feeds the wrong quantity to the existing `integratorStep`.**
- *Where:* Task 6.
- *Problem:* It says "the existing `integratorStep`, given the same relative tp66 and line, does not [conduct]". The existing step sets tp65 = tp66, so it must be given the new step's ΔV₆₅ as its tp66, in its own frame (offset by restLevel), for the comparison to isolate d₀.

**18. The plan changes design §8 risk 6's test without saying so.**
- *Problem:* Risk 6 says the anode drop should match "the estimate the previous comparison printed" (a card-side estimate). The plan replaces this with the model's own identity, which is right under risk 7. State it as a resolution of the conflict between risk 6 and risk 7 (design §8), so the operator sees it.

**19. Review Focus 7 contradicts Task 8's tests.**
- *Problem:* Review Focus 7 says "no test of Tasks 3-8 reads a card value other than component values and rails". Task 8's tests use the vendored card traces as drives.
- *Fix:* Reword it to "no test asserts agreement with a card value".

**20. The region search is underspecified.**
- *Where:* Task 4 / decision 7.
- *Problems:*
  - Whether non-convergence in a candidate region throws, or marks that region inconsistent, is not stated.
  - Trying regions in ascending order means up to 31 Newton solves at every transition. Try the single-bit flips of the committed region first, then the rest; the result is unchanged by the uniqueness test.
  - Exported `periodic` (detector-replay.ts) is also needed beside `Windows` and `checkInput`.

**21. The Jacobian test's random point needs bounds.**
- *Where:* Task 4.
- *Problem:* A random point can overflow the exponentials, which gives NaN in the central differences.
- *Fix:* Bound junction voltages, for example to [−1, 0.8] V, and node voltages to their rail ranges.

**22. The rejected-trial drive range may be too narrow.**
- *Where:* Task 7.
- *Problem:* Rejected trials use drives "from 0 to 4 V". The loop's bracket expansion can produce larger drives at high levels.
- *Fix:* Use the trial drives the compressor actually generates in a −20 dBV run, or widen the range, for example to ±10 V signed, since the elements detector takes signed drives.

**23. The convergence test's amplitude setup is heavy and unclear.**
- *Where:* Task 7, convergence as h halves.
- *Problem:* Taking A from "a short `detectorStagesAt` run" is not short: it is a fixed 2 s, four-band closed-loop run. "Recorded in the test's own setup" is unclear.
- *Fix:* Use a fixed amplitude per cell, stated in the plan, or read it from the committed detector-stages report.

**24. Task 10 Step 3's check run costs time the gate does not count.**
- *Problem:* It runs the full detector-stages script, including (C) under twelve variants, at a non-final fingerprint. Its caches are discarded, and its cost is not in decision 13's projection.
- *Fix:* Count it, or limit the check to the existing six variants.

**25. The omissions list is incomplete.**
- *Where:* Decision 2 and Task 10's list.
- *Missing:* ISC/NC, BR/NR, and the temperature parameters (XTI, XTB, EG) are absent from the list.
- *Unsized:* VAF = 80 V raises the effective β at Qn09's Vce by roughly 1 + Vce/VAF (about 10-20%), comparable to the base-current element itself.
- *Fix:* Consider naming its size in the report, unscored.

**26. The quoted decisions carry the "not yet approved" wording.**
- *Where:* Task 10 header quotes.
- *Problem:* Decisions 8-11 are quoted "verbatim from this plan file at run time", but they currently carry "(proposal; ...)" and the section says "Not yet approved."
- *Fix:* Record the approval in the plan before Task 10, so the report quotes approved text.

**27. Task 7's continuity test can be vacuous, and the Task 6 ramp should check its own premise.**
- *Problem:* Task 7's continuity test (a −20 dBV burst, then silence) does not check that Qn09 cuts off. With the smooth law, cut-off needs Vbe ≤ 0.
- *Task 6 ramp:* My estimate is that the 1 V ramp does reach Vbe ≈ −0.08 V in band 2 under PWL: T_cut ≈ 2.43 V and tp66 ≈ 2.35 V. The test should still assert the premise.
- *Fix:* Assert at least one flip (see finding 2).

## Checks that passed

- **d₀ signs.** In decision 5 and Review Focus 3 they match design §3.1: attack at Δ ≥ V_attack − d₀, release at −Δ ≥ V_release + d₀. d₀ = T·Rn40/(leakOhm + Rn40) with the integrator diodes off is correct.
- **KCL rows (Task 4).** All correct:
  - tp67: rectifier − Rn35 − pre;
  - tp66: pre − I_B − (Q − base)/(Rn37 + k);
  - tp65: I_E − (T − Eb)/rb − integrator;
  - line: integrator − L/leak − Cn06;
  - anode: the capacitor companion, i = (v − base)/k with base = v + k·i and k = h/(2C).
- **Hand-solved networks.** All correct: the leak divider, the leak's τ, Rn36·I_B0 under PWL, and the cut-off decay. For the decay: z = (1 − h/2τ)/(1 + h/2τ), τ = Cn06·((rb + Rn40) ∥ leak), and L∞ = Eb·leak/(leak + rb + Rn40).
- **Task 5 PWL rest hand solve.** Correct under 2(a): I_k = (3.8 − P − thr)/(r_on + Rn33). Configuration 3 PWL reproduces `rectifierRest`'s 3.353 V cathode.
- **Single source under PWL.** Restating it as restCathodeV + |a| behind r02, with Rn35 to 3.2 V, reproduces `restLevel` exactly.
- **Trial/accept invariant.** Building the Newton start from committed state only, never mutating state, and committing `next` on accept satisfies design §10. The compressor's final `phi(c)` makes the last trial the accepted one (compressor-sim.ts:184), so `sample()` read at accept is correct.
- **Signed versus |drive|.** The classic path keeps `Math.abs(drive)`. The elements path takes the signed drive. `replayDrive`'s a is signed (detector-stages-card.ts:174).
- **Bit-identity scaffolding.** Frozen copies before any change; the refactor-move as its own commit; side-by-side comparison, not stored hashes; the filter for the 41bb7ca test.
- **Names and counts.** File and function names exist: `MODEL_SPECS`, `parseSpiceNumber`, `planSection`, `lineMeanMismatches`, `ReplayStageRow`, `anodeBiasEstimateVolts`, `anodeBiasZeroSignalVolts`, `rebasedTrace` (new), `junctionLimit`, `pnjlim`, `solveLinear`, `diodePair`, `singleDiode`, `integratorDiodes`, `rectifierRest`, `restLevel`. The card-values count is right: 335 now, so 337 or 339. BC169.spice is unchanged since a53fdee5. The local checkout is at d751e113 on feature/cat22.
- **Fingerprint.** It covers `src/*.ts` and `card-values.json` (run-cache.ts:21-35). Scripts-only changes in Task 11 keep the fingerprint final.
- **Card agreement.** No planned test asserts agreement with the card. The rest diagnostic and the card estimates are unscored.

## Response

The plan was revised after this review: `2026-12-14-a-type-encoder-detector-elements.md`, revision committed with this section. Every finding is resolved in the plan. None is left unchanged.

| # | Finding | Resolution |
|---|---|---|
| 1 | The exponential-rectifier counterparts would get exponential integrator diodes | Fixed: a base-variant law mapping stated per law in the decisions section; Task 3 (`elementsCircuit` per law, and a test that exponential-rectifier's pre, attack and release are PWL and equal `detectorCircuit`'s); Task 5 (exponential-rectifier rest hand solve, integrator off at rest); Task 7 (`counterpart laws equal base laws`, evaluated on a voltage grid against the base's own elements, built through `createCompressor`'s condition); Review Focus 3 (exponential-all only for the exponential integrator check; the PWL d₀ test also under exponential-rectifier) and new Review Focus 11. |
| 2 | The continuity "hand bound" is not a circuit bound | Fixed in Task 6 (the trapezoidal identity on the line, with the Cn06 current recomputed in the test from the returned T and L; no jump at the flip larger than twice its neighbours) and Task 7 (the same flip criterion, with at least one flip asserted); Review Focus 4. |
| 3 | The Vbe-increment test fails under 2(a) and does not apply under 2(b) | Fixed in Task 3 and Review Focus 4: the exact identity in I_C with I_C0 = 20 µA within 1e-12 V under 2(a) and 2(b); the ln(I_E/I_E0) approximation only under 2(a), with I_E0 = 20 µA, within 1e-9 V for I_E ≥ 1 µA; the 2(b) law written out. |
| 4 | The loaded-rest identity adds the parallel pair's drop | Fixed in Task 8 (and the same test in Task 6): Rn36·I_B0 with the pair off; under exponential-all V/Rn36 + pair(V) = I_B0, solved in the test. |
| 5 | Decision 4 offers no options and does not separate the rest change | Fixed in decision 4: it states that it amends design §3.2's sentence, and gives options (a) accept with the diagnostic, (b) plus a rest-only control (classic detector with only `eb` placed by the solved rest) in (C) and the R3 integrator replay, (c) the controls also in the C3 sensitivity and control-voltage comparison, (d) keep the base placement (not recommended). Recommended (b). Carried through Tasks 7, 8, 9, 10 and 11 as marked steps; decision 11's diagnostic adds the base's implied rest current and cut-off margin. |
| 6 | The run-time basis is stale | Fixed in decision 13 and Global Constraints: 7852 s (05d061e) beside 2890 s (3a28d81); the 3-4× load variation; benchmark at 1 and 5 kHz, −40 and −20 dBV, bases measured in the same session (Task 7), replays added (Task 8); the gate is stated as likely to trip; above four hours the controller stops and presents options (parts across sessions, an operator-chosen order, idle-machine runs, C6 for the new six as a separate run). Nothing is dropped without the operator's decision. |
| 7 | Existing tests break with the new variants | Fixed in Task 7: block-sim.test.ts:146 extended to 0 under the elements (a test change, not a model change); block-sim.test.ts:115 kept, with its initial-sample assertion holding under decision 3; detector-variants.test.ts:56 and block-sim's timeouts raised as measured; the `restVolts()` doc comment updated. |
| 8 | The anode-bias tests pass with a wrong capacitor coupling | Fixed in Task 6: a hand-solved linear test of the drive-to-anode path (PWL, configuration 3, both diodes on, a 20 µV step and 10 Hz sine within half the computed headroom), sample by sample within 1e-12 V; Review Focus 6. |
| 9 | Duplicate R2 rows are counted silently | Operator decision 17: (a) print, count once (recommended), (b) count all with the double counting stated, (c) print unscored. Tested in Task 9; stated in the Task 10 report. |
| 10 | 2(b) is not carried through all steps | Fixed as marked steps: Task 1 (four entries, ISE and NE provenance row texts); Task 3 (the 2(b) law, `qn09Vbe`'s bracket and tolerance, `qn09Limit` with IS + ISE and min(NF, NE)); Task 5 (hand solve parameterised in Vbe with the 2(b) law); Task 6 (follower hand solve with the law written out); Review Focus 4. |
| 11 | `trial` documented as relative to the rest | Fixed in Task 7: "in the detector's own frame (its rest is `rest`)"; `classicDetector` returns `trialLine.line` unchanged. |
| 12 | Task 7's commit order breaks the typecheck | Fixed: Task 7 Step 1 is the move alone with its bit-identity run and its own commit; the elements tests follow in Step 2. |
| 13 | Task 11 points to a provenance step that does not exist | Fixed: the sentence now says the task changes scripts only, and any necessary `src/` change lands there before the fingerprint is recorded. |
| 14 | Removing the worktree can fail | Fixed in Task 1: delete the `node_modules` symlink first; never `--force`; stop and report if removal still refuses. |
| 15 | Anode resistor and capacitor assignment unstated | Fixed in Task 4: anode 1 is Dn03's (+a through Cn09, Rn34), anode 2 is Dn02's (−a through Cn08, Rn33); the reversal test asserts Rn33 = Rn34 and Cn08 = Cn09 first. |
| 16 | Configuration 2's anodes undefined | Fixed in Task 4 (ideal sources 3.8 V ± a, not unknowns) and Task 6 (`ElementsResult` anodes: null in configuration 1, ±a in configuration 2, solved in configuration 3). |
| 17 | The d₀ test feeds the wrong quantity to `integratorStep` | Fixed in Task 6: the existing step gets the new step's ΔV₆₅ + restLevel as its tp66 and the previous ΔV_line + restLevel as its line, in its own frame. |
| 18 | The plan changes design §8 risk 6 without saying so | Operator decision 18: the conflict between risks 6 and 7 is stated and resolved in favour of risk 7, with the card estimate printed beside the tested increment; recommended, the operator may choose otherwise. |
| 19 | Review Focus 7 contradicts Task 8 | Fixed: "the vendored card traces may drive a replay, but no test asserts agreement with any card value". |
| 20 | The region search is underspecified | Fixed in decision 7 and Task 4: a non-converging region is marked inconsistent and the search continues; order is the committed region, its single-bit flips, then the rest; a throw lists every region's outcome; a test that a failing region is skipped. `periodic` (and `integratorStepFor`) exported in Task 8. |
| 21 | The Jacobian test's random point needs bounds | Fixed in Task 4: junctions in [−1, 0.8] V, nodes within stated rail ranges, the drive in [−2, 2] V. |
| 22 | The rejected-trial drive range is too narrow | Fixed in Task 7: drives recorded from a −20 dBV compressor run plus a uniform draw in [−10, 10] V, signed. |
| 23 | The convergence test's amplitude setup is heavy | Fixed in Task 7: fixed amplitudes 0.3 V and 1.5 V peak, with an assertion that 0.3 V raises tp67 by more than 1 mV. |
| 24 | Task 10's check run is uncounted | Fixed in Task 10 and decision 14: (C) limited to the six existing variants by `--existing-variants-only`, replays in full, run time counted in decision 13's projection. |
| 25 | The omissions list is incomplete | Fixed in decision 2 and Task 10: ISC/NC, BR/NR, VAR, IKR, XTI/XTB/EG added; VAF named with its order of size (1 + V_CE/VAF, 10-20%), unscored, computed from Qn09's collector rail if card-values carries it, otherwise stated unsized with the reason. |
| 26 | The quoted decisions carry the "not yet approved" wording | Fixed: the approval is recorded in the plan before Task 1, the proposal markers are replaced before Task 10, and the script refuses to quote a decision still marked "(proposal;". |
| 27 | Task 7's continuity test can be vacuous; the Task 6 ramp should check its premise | Fixed in Tasks 6 and 7: each asserts that Vbe reaches ≤ 0 and that at least one sample flips `qn09Active`, and fails as vacuous otherwise. |

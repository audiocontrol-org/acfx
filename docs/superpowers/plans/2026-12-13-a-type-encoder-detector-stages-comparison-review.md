A-type encoder detector-stages comparison plan review
=====================================================

Reviewed the [detector-stages comparison plan](2026-12-13-a-type-encoder-detector-stages-comparison.md), as uncommitted at 64fcca8. I checked it against the CAT22 detector-stages fixture, traces and report at audio-circuits d751e113, the current detector code (detector-step.ts, detector-exp*.ts, compressor-sim.ts, block-sim.ts, detector-variants.ts, control-voltage-comparison.ts, fixtures.ts) and `data/control-voltage-comparison.txt`. Figures marked "scratch" come from read-only computations on the traces and the model code. They are not results of the plan.

1. **High: The ±10% rise and ratio rules are coarser than the excess the plan is trying to locate. They will return "weakens" for stages that carry the remainder.**
   - **The size of the excess.** In band 2, the closed-loop control-rise excess is ratio 1.12-1.15 under the block model. Under gain-corrected-exponential-rectifier it is 1.025-1.038 (+10.9 mV at −40 dBV, a +0.63 dB gain effect). That remainder already "agrees" under rule (ii). A ±10% stage screen therefore cannot place it.
   - **The card's own chain is not unity after the rectifier.** Band 2 at −40 dBV, from the fixture:
     - tp66/tp67 = 0.9977 (the Qn09 base current through Rn36);
     - tp65/tp66 = 0.9768 (Qn09's Vbe rising with current: 10.7 mV);
     - line/tp65 = 0.9835 (detector.md, "Control-line leak", predicts 0.983 from R110 + R111∥R112, which the model omits). The card's rest data agrees: its follower sits 51 mV above its control line at zero signal.
   - **The model's chain is.** In the model each of these ratios is 1 by construction: Vbe folded into the rest point, no base current, no leak. The structural gap is about 4.2% of the rise, about 19 mV at band 2 −40 dBV. That is more than the whole 10.9 mV remainder. Every (C) transfer ratio still "agrees" under the ±10% rule, so decision 4 would read the follower and integrator as weakened.
   - **The rectifier law shows the same problem (scratch).** A 0.488 V RMS sine (the card's splitter amplitude) through the exponential rectifier and PWL pre-integrator gives a tp66 rise of 0.4683 V against the card's 0.4608 V. That is +7.4 mV, ratio 1.016: it "agrees", yet it is about two-thirds of the remainder. The PWL law gives 0.5735 V, which the rule does catch.
   - **Fix (decision 4, Task 5):**
     - Express every stage-rise difference and every transfer-ratio difference as its equivalent control-line difference. The model's post-rectifier chain has unity DC transfer, so this is close to 1:1. Then give its gain effect with `riseGainEffectDb`, as already done for the line.
     - Propose a screen in dB tied to A1's offset (for example 0.25 dB), for the operator to approve.
     - At the least, give no "weakens" reading where the ±10% band is wider than the control-line excess it is meant to locate. Report the known structural ratios (Vbe, base current, leak) as model omissions with their mV, not as agreement.

2. **High: (R3) compares the card against itself, so its follower and integrator readings are fixed in advance.**
   - **tp65.** The model's tp65 equals its tp66 while Qn09 conducts. Its tp66 in R3 is the card's tp66, rebased. The R3 "tp65 rise" is therefore exactly the card's pre-integrator rise, and the comparison is card preIntegratorRise against card followerRise. At band 2 −40 dBV that is 10.7 mV, ratio 1.024, "agrees", and the reading becomes "weakens follower".
   - **The line.** The model's integrator has no DC load (the R110 leak is omitted), and the 0.757 V attack diodes do not conduct on this ripple. So the line mean equals the tp65 mean, and the line comparison measures the card's leak.
   - **The plan's claim.** Decision 3 says R3 "tests that simplification directly". It does not test the model's follower or integrator. It shows the card's departure from them, and then scores that departure as agreement.
   - **Fix (decision 3 R3, decision 4 readings):**
     - Present R3 as two named structural omissions, each with the card's own transfer (0.9768 and 0.9835 at band 2 −40 dBV), its mV and its gain effect: the folded Vbe (constant) and the omitted control-line leak. Do not give them supports/weakens readings.
     - Keep the dynamic part of R3 (the line's ripple and lastWindowChange under each integrator law). That is the only thing R3 tests in the model.

3. **High: The seam rule excludes the band 2 cells, which are the only cells where the excess changes the gain.**
   - **Why it trips.** Each trace starts at the sine's steepest phase. For a perfectly periodic trace, |v[first] − v[last]| equals the step at that phase, which is also the largest step. Any µV drift tips the comparison over.
   - **Measured on the vendored traces:**
     - band 2 −45 dBV is flagged on compressorInput, compressorOutput, splitterCollector and splitterEmitter (seam / largest step 1.0001-1.0008);
     - band 2 −40 dBV on compressorInput, splitterCollector and splitterEmitter;
     - band 2 −30 dBV on compressorInput;
     - no other band and level.
   - **How small the real departure is.** The seam's excess over the periodic step at the same phase (v[0] − v[N−1] minus v[64] − v[63]) is 1.2e-4 V on a 6.8e-2 V step, about 0.2%.
   - **Effect.** Under decision 3 as written, R2 loses band 2 at −45 and −40 dBV. R1 loses all of band 2 if the rule covers R1's nodes. R1 is not time-stepped, so no seam applies to it.
   - **Fix (decision 3 eligibility, Task 3 `seamJump`, its test):**
     - Compare the seam with the periodic expectation: the step at the same phase one cycle on. Flag only when the difference exceeds a stated fraction of that step (proposed 1%, for the operator).
     - Apply the rule only to the nodes that R2 and R3 replay.
     - Add a test that the vendored band 2 −40 dBV splitter traces are not flagged, and that a synthetic sine cut at its steepest phase is not flagged.

4. **Medium: The closed-loop "first stage that does not agree" is driven by the thresholds and by feedback, not by where the excess arises.**
   - **The drive is not an independent stage.** In the model, drive = gain·mix exactly. Yet the mix is screened at 0.5 dB and the drive at 0.25 dB. A mix that is +0.4 dB off ("agrees") with a perfect gain gives a drive that "does not agree", and the excess is placed at the amplifier.
   - **Under the ideal gain, "drive" comes first in every cell.** The card's Thevenin gain is 21.12 dB and the ideal is 22.26 dB (scratch, all bands and levels), so the drive is about +1.1 dB off whatever happens downstream.
   - **Feedback.** The loop is closed, so a downstream excess changes y, and through y the mix. The first stage to disagree in signal order is not where the excess arose.
   - **Fix (decision 3 C, decision 4 readings):**
     - In (C), score the running gain (drive RMS / Thevenin-mix RMS) at 0.25 dB rather than the drive level, or state that it duplicates R1.
     - Keep the mix under the 0.5 dB level rule.
     - Drop "first stage" as a reading, or qualify it as "first in signal order under these thresholds; not a cause". Localisation then rests on the transfer ratios, scored as in finding 1.
     - Keep tp67-rise / drive-RMS (rectifier efficiency). It is the one (C) quantity that the loop does not dominate.

5. **Medium: (R2) attributes to "the rectifier, under this law" an outcome that also contains the omitted Rn33/Rn34 DC path, which grows with drive.**
   - **The plan's basis.** detector-exp.ts puts the omission at "about 2 mV at the rest current". That figure holds only at rest.
   - **Under drive (scratch).** All the rectifier's DC current comes through Rn33/Rn34, because Cn08/Cn09 block DC. That current is Rn35's current plus Qn09's base current: (tp67 − 3.2 V)/Rn35 plus (tp67 − tp66)/Rn36.
     - Band 2 −40 dBV: about 1.7 µA, so the anode DC sits about 6 mV low.
     - Band 3 −30 dBV: about 7 mV.
   - **Why it matters.** This is the same order as the 10.9 mV remainder, and as the +7.4 mV exponential-law difference in finding 1.
   - **Fix (decision 3 R2, decision 4 readings, Task 6):**
     - Compute this estimate per cell from the card's own columns and print it beside each R2 row.
     - Word the R2 reading "the rectifier stage as modelled (law, with Cn08/Cn09 and Rn33/Rn34 omitted)".
     - Whether to add a replay variant that includes the anode bias resistors is the operator's call. Present it as an option.

6. **Medium: Absolute-rule cells in bands 1 and 4 cannot discriminate, yet they would carry "weakens" readings and fill the counts.**
   - **The rule.** These cells are scored within 1 mV absolute.
   - **The card's rises are much smaller than that.** They are 0.05-1.9 mV in band 1 and 0.14-5.1 mV in band 4, so the tolerance is 20-2000% of the quantity. A stage that rose ten times the card's would still "agree".
   - **Fix (decision 4, Task 5 `eligibleCounts`, Task 6):**
     - Give no supports/weakens reading from an absolute-rule cell. Mark it "not discriminating at this level".
     - Report counts per band as well as in total, so agreements in bands 1 and 4 do not outweigh band 2.

7. **Low: Decision 6 understates the fingerprint churn, and Task 7 is a full recompute, not a resume.**
   - **Which tasks change `src/`.** `modelFingerprint()` hashes all of `src/` (run-cache.ts). Tasks 1 (fixtures.ts, detector-stages-traces.ts) and 3 (detector-stages-card.ts) change it too, not only Tasks 2, 4 and 5.
   - **The caches.** They are keyed by fingerprint, so Task 7 starts with empty caches.
   - **Fix:** list every task that changes `src/`, budget Task 7 as a full run, and forbid `src/` changes after Task 7 (or require a further regeneration).

8. **Low: Some interfaces are underspecified or invite the confusion that Review Focus 3 guards against.**
   - **`BandStages.mixRms`.** It is the Thevenin mix but carries the fixture's name for the Cn07-plate mix. Rename it `theveninMixRms`.
   - **`compareReplay(...)`.** It has no signature.
   - **`riseGainEffectDb`.** It needs a `CircuitCell` (control-voltage-circuit.ts), and the plan does not say where that comes from. Take it from the vendored control-voltage fixture (identical per acceptance (b)), and test that the two fixtures' control columns are equal.
   - **`acRms`.** Moving it into detector-stages-card.ts makes detector-variants.ts depend on the fixture and traces module. Put it in a small numeric module instead.
   - **`StageTrace`.** It drops `nodeMap` and `launchCommit`. Keep them, and check each band's nets against the per-band test points (rectifier tp67/tp40/tp21/tp3, and so on).
   - **The gain figures.** "(12.97, 22.26 dB)" in decision 2 reads as two gains. It is one gain, linear and in dB.

9. **Low: Part of the request's measured data is not used, and the plan does not say so.**
   - **What is unused.** The fixture carries Qn07's operating point: collector 4.437 V and 1.0009 mA, against `amplifierOperatingPoint`'s 4.378 V and 1.023 mA (scratch). A2's "Would close it" names this. The splitter and collector `ChangeVolts` columns are also unused, although R1, R2 and the (C) drive rely on those nodes (band 2 −40 dBV: 0.79 mV).
   - **Fix:** under Commandment 5, list these as options for the operator rather than leaving them out silently. Either report the operating point unscored beside A2, or state that it is out of this plan by the operator's choice. Either add the splitter changes to eligibility, or state why not.

Checked and sound:
- **Symmetric drive.** The common mode is 0.16-0.35% of a's AC RMS in every cell, and the mean of max(e, c) equals the mean of |a| to five digits.
- **Timebase.** It is uniform to 2e-12 relative.
- **Traces against the fixture.** The trace means match the fixture's 100-cycle means.
- **Thevenin gain.** The card's value is 21.12-21.13 dB (emitter) and 21.09-21.10 dB (collector) in every band and level, so R1 can tell the ideal gain from the corrected one. Against the corrected gain the difference is −0.16 dB, which will be marked near the boundary.
- **Sample rate.** Replaying at 64 kHz against the closed loop at 48 kHz moves a PWL tp66 rise by only 0.1 mV (scratch, 48/64/192 kHz).
- **The observer.** The bit-identical observer test and the step-function golden test are adequate for Review Focus 1.

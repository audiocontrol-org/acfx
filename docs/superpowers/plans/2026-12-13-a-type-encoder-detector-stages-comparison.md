# A-Type Encoder Detector-Stages Comparison Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Vendor the operator-approved CAT22 detector-stages fixture and its replay traces from audio-circuits, and set the block model's detector stages beside the running card's, per band, level and detector variant, two ways: in the closed loop, and stage by stage in open-loop replay driven by the card's own stage inputs. The comparison rules are the operator's (decision 4).

**Architecture:**
- The fixture, its traces and its report are copied byte for byte, with a VENDORED.md, as the control-voltage fixture was (4d47f43). The research loader learns the `detector-stages` curve id and the traces' own format.
- The detector's step functions also return the two stage voltages they compute but do not return now (tp67, tp65). A detector observer reports each compressor's stage voltages per sample. Neither changes any model output.
- A card-side module derives, from the fixture and the traces, what the model's own definitions need: the card's Thevenin mix and its amplifier gain against it, and each stage's input in the model's frame.
- A replay module drives each model stage open loop with the card's own input to that stage.
- A closed-loop probe measures each stage in the running model, as `controlVoltsAt` measures the control line.
- A comparison module applies decision 4's rules; a script writes `data/detector-stages-comparison.txt`.
- The committed reports are regenerated, because any `src/*.ts` change moves the model fingerprint.
- The research documents record the outcomes against the approved rules, and nothing else.

**Tech Stack:** TypeScript (strict) on Bun, `bun test`, in `tools/a-type-encoder-research`.

**Spec:**
- The request: `docs/a-type-encoder/research/detector-stages-request.md`, "Expectations" and "How acfx uses it".
- The fixture, traces and acceptance report in audio-circuits (oletizi/audio-circuits, branch feature/cat22, commit d751e113):
  - `circuits/cat22/reference/fixtures/detector-stages.json` and `detector-stages-traces.json`;
  - `docs/cat22/detector-stages.md`, approved by the operator 2026-12-13 at 81ac05a8, with the Rn30 collector-balance departure.
- Open questions A1, A2 and A3 in `docs/a-type-encoder/research/open-questions.md`; the control-voltage comparison `data/control-voltage-comparison.txt`.

## Operator decisions for this plan

**Approved by the operator, 2026-12-14** ("approved": decisions 1-8 as revised in fcd1bb9 after the review, with option 8(a) taken and 8(b) left out as recommended, and subagent-driven execution with a separate agent and reviewer per task). Scope (both closed loop and replay) and the A2 gain definition (the Thevenin gain from the traces) were chosen by the operator on 2026-12-13. Each decision below is a recommendation from the controller, for the operator to approve or change. Decisions 3, 4, 6 and 8 were revised after the review ([2026-12-13-a-type-encoder-detector-stages-comparison-review.md](2026-12-13-a-type-encoder-detector-stages-comparison-review.md)); every finding is addressed there or listed in decision 8.

1. **Vendoring.** As the control-voltage precedent:
   - Copy `detector-stages.json`, `detector-stages-traces.json` and `docs/cat22/detector-stages.md` byte for byte from audio-circuits at d751e113 to `tests/fixtures/a-type-encoder/detector-stages/`.
   - Write a `VENDORED.md` there giving:
     - the source commit and sha256 of each file;
     - the class "diagnostic (not fitting data, not an acceptance curve)";
     - the approval (2026-12-13, at 81ac05a8), and the Rn30 departure, approved; the fixture's own notes still call it pending, because they were written before the approval;
     - the null cells, the columns and the traces' layout.
   - Nothing is fitted to it, and no variant is adopted from it.
2. **The amplifier gain (A2) is the gain against the Thevenin mix** (operator's choice).
   - The model's gain, `amplifierGain(band)` (12.97, that is 22.26 dB) times the variant's `detectorGainScale`, is defined from the Thevenin mix `w_in·x + w_out·y` (`detectorWeights`) to the splitter's output.
   - The fixture's `mixRms` is read at Cn07's + plate. That node sits near Qn07's virtual ground, so `ampGainEmitterDb` (about 45.5 dB) is a different quantity. It is reported, unscored, with the definitional difference stated.
   - The card's Thevenin gain is computed from the traces: the AC RMS of the splitter output over the AC RMS of `w_in·compressorInput + w_out·compressorOutput`, sample by sample over the 20 traced cycles, for the emitter and for the collector.
   - A scratch calculation by the controller (not a result of this plan) gave about 21.12 dB for the emitter in every band and level, about −1.14 dB from the ideal. Task 3's test pins the value the code computes, not this one.
3. **What is compared.** For each band and driven level (−45, −40 and −30 dBV at 1 kHz). A *rise* is a stage's mean minus its zero-signal mean in the same frame. Revised after the review (findings 1-6).
   - **(R) Replay, open loop.** A model stage is driven by the card's own input to that stage, taken from the traces. Each trace is 20 settled cycles at 64 points per cycle. It is repeated periodically for 2 s at 64 kHz (h = 1/64000). The model stage runs from its rest, and its output is read over the last 100 cycles, the fixture's window.
     - **(R1) Amplifier.** The card's Thevenin gain (decision 2) beside the model's gain, ideal and corrected. No time stepping is needed.
     - **(R2) Rectifier and pre-integrator.** They are one stage in the model: the pre-integrator's current loads tp67 (KCL at tp67). The drive is the card's splitter output, AC only: a(t) = (emitter(t) − collector(t))/2, each about its window mean, so s = |a| as the model takes it.
       - The common-mode part (emitter + collector)/2 is reported as its AC RMS against a's, as a diagnostic of the symmetric-drive assumption.
       - Outputs: the model's tp67 and tp66 rises beside the card's `rectifierRiseVolts` and `preIntegratorRiseVolts`.
       - Run under each rectifier law and pre-integrator network the variants use: PWL; exponential rectifier; exponential rectifier and exponential pre-integrator pair.
       - **What R2 reads is the rectifier stage as modelled.** The model omits the coupling capacitors Cn08 and Cn09 and the anode bias resistors Rn33 and Rn34. Cn08/Cn09 block DC, so all of the rectifier's DC current comes through Rn33/Rn34, each carrying only its own diode's share, and lowers each anode's DC by (Rn33 ∥ Rn34)·I (Rn33·I/2 for the symmetric drive; corrected during Task 3 from Rn33·I, which counted the whole current through each resistor). I is Rn35's current plus Qn09's base current: (tp67 − 3.2 V)/Rn35 + (tp67 − tp66)/Rn36. Per cell this estimate is computed from the card's own columns and printed beside the R2 row, with its gain effect. **Operator, 2026-12-14:** the gain effect carries the increment, the driven drop minus the zero-signal drop, because the zero-signal drop cancels in every rise; the whole drop and its zero-signal value are printed beside it (Task 5 review I2). The R2 reading is worded "the rectifier stage as modelled (law, with Cn08/Cn09 and Rn33/Rn34 omitted)".
     - **(R3) Follower and integrator: model omissions, sized by the card.** In the model these stages have unity DC transfer by construction. Qn09's Vbe is folded into the rest point and it draws no base current, so tp65 = tp66 while it conducts. The control-line leak (R110 + R111∥R112, detector.md, "Control-line leak", predicted 0.983) is omitted, so the line's mean follows tp65's. Driving them with the card's tp66 would only compare the card with itself (review finding 2). R3 therefore reports, unscored and without supports/weakens readings, each omission with the card's own transfer, its mV at the card's rise, and its gain effect:
       - Qn09's base current: the card's tp66/tp67;
       - the follower's Vbe rising with current: the card's tp65/tp66;
       - the control-line leak: the card's line/tp65, beside detector.md's 0.983.
       - The integrator's dynamics are the only part of R3 that tests the model. The card's follower trace (tp65) is fed to the model's integrator, its follower being unity. The line's ripple (min, max) and its lastWindowChange are given under each integrator diode law, beside the card's control ripple. The mean is not scored, because it is the leak above. **Operator, 2026-12-14:** beside the min/max ripple, the report gives the card control's 1 kHz and 2 kHz components and the model line's 2 kHz component (each as the amplitude of that harmonic over the window), with a note that the card's control ripple is almost all at 1 kHz, which a full-wave rectifier through an RC integrator cannot produce, so it arrives by another path (Task 4 review: card tp48 4.724 mV at 1 kHz, 0.046 mV at 2 kHz; model about 32 µV at 2 kHz).
   - **(C) Closed loop.** The running model at 48 kHz for 2 s from rest (the `controlVoltsAt` probe), under each of the six detector variants, over the last 100 ms:
     - the Thevenin mix AC RMS, beside the card's;
     - the running gain, drive RMS over Thevenin-mix RMS, beside the card's Thevenin gain. It duplicates R1 in the model, where drive = gain·mix exactly, and is shown so;
     - the tp67, tp66, tp65 and control-line rises, beside the card's;
     - the rectifier efficiency, tp67's rise over the drive's AC RMS, beside the card's rectifier rise over a's AC RMS. It is the one closed-loop quantity the loop does not dominate;
     - the transfer ratios tp66/tp67, tp65/tp66 and line/tp65, beside the card's.
     - The loop is closed, so every stage sees the compressor output the whole loop sets (the request's Expectations). No "first stage" is named: under feedback, the first stage to disagree in signal order is not where an excess arises.
   - **Eligibility.** A cell is scored only when every one of these holds. Otherwise it is listed with its reason, never scored, and counts are out of the eligible cells:
     - every card node the cell reads is stable: |`<node>ChangeVolts`| and |`<node>ZeroSignalChangeVolts`| under 1 mV, for the stage nodes and, for R1, R2 and the (C) drive, the splitter outputs. The control line keeps its `riseValid`;
     - the model output's last two 100-cycle (R) or 100 ms (C) window means agree within 1 mV;
     - for R2 and the R3 integrator, the periodic seam of each replayed node: the seam step v[first] − v[last] departs from the step at the same phase one cycle on (v[64] − v[63]) by no more than 1% of that step. A larger departure is listed as "trace seam". The rule does not apply to R1, which is not time-stepped. **Operator, 2026-12-14:** for the R3 integrator replay, which gives no reading, a flagged cell is not excluded: it is reported with its seam figures and a "trace seam" flag beside it. For R2 the rule excludes, as approved.
   - **Discriminating cells.** A cell can give a supports or weakens reading only when it is discriminating:
     - the gain law is not flat over the row's own difference: `riseGainEffectDb(law, cell, lineEquivalent)` is non-zero, where lineEquivalent is that row's own line-equivalent difference. Below the law's knee every control-line difference has a +0.0000 dB effect, which is the law's result, not a measured agreement. **Operator, 2026-12-14:** replaces the approved +1 mV probe, which classed band 2 at −45 dBV as flat although the card sits only 7.7 mV below the knee there (Task 5 review I1). Whether a row is discriminating therefore depends on its own difference; the report states this;
     - and the card's rise is at least 10 mV (bands 1 and 4 at these levels are 0.05-5.1 mV).
     - A non-discriminating cell's raw figures are still reported, marked "not discriminating at this level". Counts are given per band as well as in total.
4. **Comparison rules.** These are **screening thresholds**: they sort outcomes for reading, and none is a measured uncertainty of these nodes. Revised after the review (finding 1): the ±10% rise rule is coarser than the excess being placed (band 2's remainder under gain-corrected-exponential-rectifier is 2.5-3.8% of the rise, +10.9 mV at −40 dBV), so the screen is in dB of the band's gain.
   - **Gain effect for every stage.** Each stage difference is turned into its equivalent control-line difference, and that into a gain effect in dB by `riseGainEffectDb`, at the card's operating point, beside A1's offset of about 2-3 dB.
     - A stage rise difference, model minus card, carries to the line at the card's own downstream transfer (the product of the card's later transfer ratios).
     - A transfer-ratio difference is (model ratio − card ratio) × the card's rise into that stage, carried the same way.
   - **A stage agrees** when the absolute value of its gain effect is at most **0.25 dB**.
     - Why: the remainder to be placed is +0.47 to +0.63 dB. Its parts must be resolvable at half the size of the whole, and 0.25 dB is half of C3's 0.5 dB scale.
   - **A gain agrees** (R1, and the (C) running gain) within **±0.25 dB**.
     - Why: no approved scale exists for a gain inside the detector. The ideal and corrected gains differ by 0.97 dB, so a threshold must be under half of that (0.485 dB) for a reading to tell them apart. 0.25 dB is about half of that bound.
   - **A Thevenin mix level agrees** (C) within 0.5 dB, the control-voltage comparison's level rule (iv).
   - **Descriptive columns.** The control-voltage comparison's rule (ii) (±10% where |card rise| ≥ 10 mV, 1 mV absolute below) is printed beside every rise for continuity with that report. It gives no reading here.
   - **Raw figures.** Every raw difference is reported in mV, % and dB. Any cell within ±50% of its threshold is marked "near the boundary".
   - **Readings.** They support or weaken a hypothesis; they do not find a cause. They come only from eligible, discriminating cells.
     - R1: the card's gain agrees with the ideal, the corrected, both or neither; each is stated as such.
     - R2: agrees: "weakens the rectifier stage as modelled, under this law, as a source of the excess"; does not agree with the model above the card: "supports ..."; below: "the rectifier stage as modelled, under this law, departs below the card".
     - R3: no readings. Each omission's gain effect is stated beside the 0.25 dB screen, as a size, not a verdict.
     - (C): a transfer ratio or the rectifier efficiency that does not agree, with the model above the card, supports that stage, under that variant, as a source of the excess; with the model below the card, "<stage>, under this variant, departs below the card" (**operator, 2026-12-14**, Task 5 review I3); one that agrees weakens it. The rises and the mix are reported, not read. **Operator, 2026-12-14 (Task 6 review I1):** the three ratios whose model value is 1 by construction (tp66/tp67, tp65/tp66, line/tp65) give no reading in (C). Each row reads "no reading: the model's ratio is 1 by construction; this is R3's omission '<Qn09 base current | follower Vbe | control-line leak>', sized there (same in every variant)". Only the rectifier efficiency reads in (C). The R2 tp66 row carries a note that it includes the Qn09 base-current omission, with that omission's gain effect.
   - No variant is adopted, and no parameter is tuned, from any outcome. What follows is the operator's call.
5. **Documents.**
   - `open-questions.md` A1, A2 and A3 each gain a "Since compared (detector stages)" bullet stating the outcomes under decision 4.
   - `plausibility.md` gains a "Detector stages against the card" section.
   - `README.md`'s P8 row points to the comparison.
   - They state outcomes against the approved rules, not conclusions beyond them.
6. **Fingerprint.** `modelFingerprint()` hashes all of `src/`, so Tasks 1-5 each move it. `data/plausibility-report.txt`, `data/detector-sensitivity-report.txt` and `data/control-voltage-comparison.txt` are regenerated at the final fingerprint in Task 7. The run caches are keyed by the fingerprint, so Task 7 is a full recompute, not a resume. No `src/` change follows Task 7; any that does requires another regeneration. Only the reports' fingerprint and run-time lines may change; any other change is reported to the operator, not explained away. **Operator, 2026-12-14 (Task 7):** the same code gives slightly different numbers on macOS and Linux. The plausibility report regenerated on Linux differs from the committed macOS one in 66 lines, numbers only, 1.4e-6 to 2.2e-4 relative, in C6 afterDrive timings and C3 stock 15 kHz cells above the band limit, with no count, status or verdict changed; the code at 3a28d81 run on Linux reproduces the Linux report exactly (0 lines different). The operator accepts the Linux regenerations, provided every changed line is classified as number-only with no count, status or verdict change, with that evidence in the commit. Task 8 also checks every figure the research documents already quote from the regenerated reports, and updates those that moved.
7. **Execution.** Subagent-driven, with a separate implementer and reviewer per task, as the previous plan.
8. **Options the review raised (Commandment 5: the operator's call).** Each is listed with the controller's recommendation; none is in the tasks until the operator chooses.
   - **(a) Qn07's operating point.** The fixture gives its collector at 4.437 V and 1.0009 mA; `amplifierOperatingPoint` gives 4.378 V and 1.023 mA (review, scratch). A2's "Would close it" names this. Recommended: report both, unscored, in the R1 section and in A2 (a small addition to Tasks 3 and 6). **Taken.**
   - **(b) A replay variant with the anode bias resistors.** R2 with Rn33/Rn34 and Cn08/Cn09 included would separate the rectifier law from the omitted DC path (decision 3, R2). It is a new model element, used only in replay. Recommended: not in this plan; the per-cell estimate is printed instead, and the variant is proposed in a later plan if R2's readings depend on it. **Left out, as recommended.**
   - **(c) The splitter outputs' stability.** Added to eligibility (decision 3), because R1, R2 and the (C) drive read those nodes. Listed here because the review found the plan had left it out.

## Global Constraints

- Work in `/home/orion/work/acfx-work/dolby-a-encoder` (branch feature/dolby-a-encoder); the research tool is `tools/a-type-encoder-research`. Bun is at `~/.bun/bin` (put it on PATH). Checks: `bunx tsc --noEmit -p tools/a-type-encoder-research` and `bun test` in that directory. The full `bun test` takes more than eight minutes: run it detached, with bounded waits.
- **Fixture values** used in tests are read from the vendored files, except where a test pins a published value. Pinned card values, band 2 at −40 dBV (`detector-stages.json`): rectifier rise 0.461899 V, pre-integrator rise 0.460822 V, follower rise 0.450127 V, control rise 0.442679 V (each to 1e-6); zero-signal rectifier mean 3.573804 V in bands 1-2 and 3.544273 V in bands 3-4.
- **Code.**
  - Strict TS, `@/` imports, no `any`, no `as Type`, no `@ts-ignore`.
  - Files at 500 lines or fewer.
  - No fallbacks or defaults outside tests: a missing column, band, run, trace or node throws, naming it.
  - Null cells stay null.
- **Long runs.** The report regeneration in Task 7 runs detached with nohup, uses the run caches (resumable), and is watched with bounded waits.
- **Process.**
  - Commit and push each coherent unit.
  - No AI attribution; no git hooks; never --no-verify; never bare git stash.
  - An agent never authors acceptance criteria for its own artifact: decision 4 is the operator's.
  - Never read anything in audio-circuits' private `cat22-sources`. The vendored files come from the public audio-circuits repository only, by `git show d751e113:<path>` in `/home/orion/work/audio-circuits-work/cat22`.
  - No temporal project-management terms, no "production-ready", no baseless statistics.

## Review Focus

1. **The observer changes what it measures.** Returning tp67 and tp65 from the step functions and observing the detector must not change any model output, or every committed figure would move. Test: `createBlockModel` with and without the detector observer gives bit-identical taps and control voltages, under every variant, over 0.2 s of a −40 dBV 1 kHz sine at 48 kHz (Task 2). Task 7's report diffs check the same at full scale.
2. **Frames.** The model's stage voltages are relative to its own rest (the PWL `restLevel`, 0 for the exponential laws); the card's are absolute. A replay input or a rise taken in the wrong frame shifts every reading. Tests (Tasks 3-4): a replay drive equal to the card's zero-signal trace leaves every model stage at its rest to 1 µV; each rise is a model mean minus the model's own rest, never minus a card value.
3. **The two mixes.** `mixRms` (Cn07's + plate) and the Thevenin mix differ by about 23 dB. Using one for the other would put the whole difference into A2. Test: the card's Thevenin mix is computed from `compressorInput` and `compressorOutput` with `detectorWeights`, and the module never reads `mixRms` for a gain (Task 3).
4. **Trace alignment and periodicity.** Each trace entry is keyed by band and run; its nodes are named in `volts` and `nodeMap`. Tests: entries are selected by `band` and `inputDbv`, never by position, and a reordered traces file gives the same result; the timebase is uniform at 64 points per cycle, and a non-uniform one is refused; the seam check compares the seam with the step at the same phase one cycle on, so a sine cut at its steepest phase and the vendored band 2 −40 dBV splitter traces are not flagged, and a trace with a 2% seam departure is (Tasks 1 and 3).
5. **Null cells and eligibility.** The zero-signal row holds null for the rises, the AC RMS values and the running gains. Tests: the card module refuses a null where it needs a number, naming the column; a stage with |change| ≥ 1 mV, a drifting model output and a trace seam are each excluded with their reason; counts use the eligible denominator and are given per band; a cell where the gain law is flat, or the card's rise is under 10 mV, gives no reading (Tasks 3 and 5).
6. **Wrong file.** A different file under a vendored name must not load silently. Test: the loader refuses a `detector-stages` curve whose class is not diagnostic or whose tolerances are not empty, and a traces file of another format; the vendoring test checks each file's sha256 against VENDORED.md (Task 1).
7. **Carrying a stage difference to the line.** A stage difference carried at the wrong transfer, or a model ratio of exactly 1 read as agreement with a card ratio of 0.977, would hide the remainder. Tests (Task 5): a rise difference is carried by the product of the card's later transfer ratios; a transfer-ratio difference is multiplied by the card's rise into that stage; the R3 omissions are reported with their gain effects and carry no reading.
8. **The control-voltage columns used for the gain effect.** `riseGainEffectDb` takes a `CircuitCell` (control-voltage-circuit.ts). It is built from the vendored control-voltage fixture, which acceptance (b) found identical to the detector-stages fixture's control columns. Test: the two fixtures' 18 control columns are equal in every band and run (Task 3).

---

### Task 1: Vendor the fixture and traces; teach the loader

**Files:**
- Create: `tests/fixtures/a-type-encoder/detector-stages/detector-stages.json`, `detector-stages-traces.json`, `detector-stages.md`, `VENDORED.md`.
- Modify: `tools/a-type-encoder-research/src/fixtures.ts`.
- Create: `tools/a-type-encoder-research/src/detector-stages-traces.ts`.
- Test: `test/fixtures.test.ts`, `test/detector-stages-traces.test.ts`.

**Interfaces:**
- Produces:
  - `CurveId` gains `"detector-stages"`; `loadFixture` requires the diagnostic class and empty tolerances for it, as for `control-voltage`;
  - `DETECTOR_STAGES_DIR`;
  - `type TraceNode = "compressorInput" | "compressorOutput" | "mix" | "splitterCollector" | "splitterEmitter" | "rectifier" | "preIntegrator" | "follower" | "control"`;
  - `interface StageTrace { band: Band; run: "zero-signal" | "driven"; inputDbv: number | null; stopSeconds: number; settled: boolean; launchCommit: string; timebaseSeconds: Float64Array; nodeMap: Record<TraceNode, string>; volts: Record<TraceNode, Float64Array> }`;
  - `loadDetectorStagesTraces(path: string): readonly StageTrace[]`: refuses any format but `cat22-detector-stages-traces`, a missing node, unequal lengths or a non-uniform timebase (step not within 1e-9 relative of 1/64000 s), naming what is wrong;
  - `traceFor(traces, band: Band, inputDbv: number | null): StageTrace`: selects by band and level, and throws on none or more than one.

- [ ] **Step 1: Copy the files.** Use `git -C /home/orion/work/audio-circuits-work/cat22 show d751e113:<path> > <target>` for all three. Write `VENDORED.md` in the control-voltage file's layout (decision 1).
- [ ] **Step 2: Write the failing tests:**
  - `detector-stages fixture loads with the diagnostic class and four band series`;
  - `detector-stages with another class is refused`; `detector-stages with tolerances is refused`;
  - `traces load: 16 entries, 9 nodes, 1280 samples each, uniform at 64 points per cycle`;
  - `a traces file of another format is refused`; `a non-uniform timebase is refused`;
  - `traceFor selects by band and level, and a reordered file gives the same trace` (Review Focus 4);
  - `each band's node map names its own nets` (rectifier tp67/tp40/tp21/tp3, pre-integrator tp66/tp39/tp20/tp1, follower tp65/tp38/tp19/tp2, control tp75/tp48/tp29/tp11, as the fixture notes give them);
  - `vendored detector-stages files match the sha256 in VENDORED.md` (Review Focus 6).
- [ ] **Step 3: Run the tests.** Expected: FAIL.
- [ ] **Step 4: Implement.**
- [ ] **Step 5: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 6: Commit and push.** Message: "Vendor the CAT22 detector-stages fixture and traces (diagnostic)".

### Task 2: The stage voltages and the detector observer

**Files:**
- Modify: `src/detector-step.ts` (`preIntegratorStep` also returns tp67; `integratorStep` also returns tp65), `src/detector-exp.ts`, `src/detector-exp-network.ts`, `src/detector-exp-integrator.ts` (the same for the exponential laws), `src/compressor-sim.ts`, `src/block-sim.ts`.
- Test: `test/detector-step.test.ts`, `test/block-sim.test.ts`.

**Interfaces:**
- Produces:
  - the pre-integrator steps return `{ v10, i10, tp66, tp67 }`; the integrator steps return `{ line, i06, tp65 }`. tp65 is tp66 while Qn09 conducts, and the network's value when it is cut off. No other returned value changes.
  - `interface DetectorSample { mix: number; drive: number; tp67: number; tp66: number; tp65: number; line: number }`, in the model's relative frame; `mix` is the Thevenin mix `w_in·x + w_out·y`, `drive` is `gain·mix` (signed; the rectifier takes |drive|).
  - `Compressor` gains `restVolts(): number` (the frame's rest: `restLevel` for PWL, 0 for the exponential laws) and `lastSample(): DetectorSample` (the accepted sample, after `step`).
  - `BlockObserver` gains an optional `detector?(band: Band, sample: DetectorSample): void`, called after each compressor step.
- [ ] **Step 1: Write the failing tests:**
  - `the step functions' existing outputs are unchanged`: for each law, bit-identical `v10`, `i10`, `tp66`, `line`, `i06` against the pre-change functions over a recorded drive (keep the recorded expectation in the test);
  - `tp65 equals tp66 while Qn09 conducts, and is the network's value when it is cut off`;
  - `observer does not change the model`, under every variant (Review Focus 1);
  - `lastSample().line equals controlVolts() less the baseline plus restVolts()`.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: the detector's stage voltages, observed without changing the model".

### Task 3: The card side

**Files:**
- Create: `src/detector-stages-card.ts`; `src/ac-rms.ts` (the numeric helper, moved from detector-variants.ts, not copied).
- Test: `test/detector-stages-card.test.ts`.

**Interfaces:**
- Consumes: Task 1; `detectorWeights` (detector.ts); `circuitCells` and the vendored control-voltage fixture (control-voltage-circuit.ts); `cardValue` (Rn33, Rn35, Rn36).
- Produces:
  - `type Stage = "rectifier" | "preIntegrator" | "follower" | "control"`;
  - `interface CardStageCell { band: Band; inputDbv: DrivenLevel; rises: Record<Stage, number>; changes: Record<Stage, { at: number; zeroSignal: number }>; splitterEmitterRms: number; splitterCollectorRms: number; fixtureAmpGainEmitterDb: number }` (control's change is `controlChangeVolts` at the stop; zero-signal from the zero-signal row);
  - `cardStageCells(fixture): { driven: readonly CardStageCell[]; zeroMeans: ReadonlyMap<Band, Record<Stage, number>> }`, selected by the `band` coordinate and the `run`/`inputDbv` columns; throws on a null where a number is needed, naming the column;
  - `theveninMix(trace: StageTrace): Float64Array` (`w_in·compressorInput + w_out·compressorOutput`, sample by sample);
  - `acRms(x: Float64Array): number` in `src/ac-rms.ts` (about the mean, two passes), imported by detector-variants.ts and this module;
  - `cardTheveninGainDb(trace): { emitter: number; collector: number }`;
  - `replayDrive(trace): { a: Float64Array; commonModeRms: number; differentialRms: number }` (decision 3, R2);
  - `replayFollower(trace, zeroMean: number, modelRest: number): Float64Array`: the card's follower trace rebased onto the model's rest, fed to the model's integrator as its tp66 (decision 3, R3);
  - `seamCheck(trace, node: TraceNode): { seamStep: number; periodicStep: number; departure: number; flagged: boolean }`: seamStep = v[0] − v[N−1], periodicStep = v[64] − v[63], flagged when |seamStep − periodicStep| > 0.01·|periodicStep|;
  - `anodeBiasEstimateVolts(cell: CardStageCell, band: Band): number`: (Rn33 ∥ Rn34) times ((tp67 − 3.2 V)/Rn35 + (tp67 − tp66)/Rn36), from the card's means (decision 3, R2);
  - `cardTransfers(cell): { tp66OverTp67: number; tp65OverTp66: number; lineOverTp65: number }` (decision 3, R3 and C);
  - `circuitCellFor(controlVoltage: CircuitCells, band: Band, level: DrivenLevel): CircuitCell` (Review Focus 8);
  - `cardOperatingPoint(fixture, band: Band): { collectorVolts: number; collectorCurrentAmps: number }` from the zero-signal row's `ampCollectorMeanVolts` and `ampCollectorCurrentAmps` (decision 8(a), unscored).
- [ ] **Step 1: Write the failing tests:**
  - `cardStageCells reads the pinned band 2 -40 dBV rises` and `the zero-signal rectifier means` (Global Constraints);
  - `cardStageCells refuses a null where a number is needed, naming the column` (Review Focus 5);
  - `the Thevenin mix uses compressorInput and compressorOutput with detectorWeights, never mixRms` (Review Focus 3): checked against a hand-built trace;
  - `cardTheveninGainDb of the vendored band 2 -40 dBV trace` equals the value the function computes from the vendored file by an independent two-line loop in the test (no pinned scratch value);
  - `replayDrive of a trace with collector = −emitter has zero common mode and a = emitter AC`;
  - `seamCheck does not flag a sine cut at its steepest phase, nor the vendored band 2 -40 dBV splitter traces, and flags a 2% seam departure` (Review Focus 4);
  - `replayFollower of the zero-signal trace is the model rest to 1 µV` (Review Focus 2);
  - `anodeBiasEstimateVolts is (Rn33 ∥ Rn34) times the card's DC current`, checked by hand on band 2 −40 dBV;
  - `the detector-stages and control-voltage fixtures' control columns are equal` (Review Focus 8).
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: the card's detector stages in the model's terms".

### Task 4: Open-loop replay

**Files:**
- Create: `src/detector-replay.ts`.
- Test: `test/detector-replay.test.ts`.

**Interfaces:**
- Consumes: Tasks 2 and 3; the step functions of detector-step.ts, detector-exp.ts, detector-exp-network.ts and detector-exp-integrator.ts; `loadGainLaws`, `lawFor` (for `baselineControlV`, which `detectorCircuit` needs).
- Produces:
  - `type RectifierLaw = "pwl" | "exponential-rectifier" | "exponential-rectifier-and-pre"`; `type IntegratorLaw = "pwl" | "exponential"`;
  - `interface ReplayWindow { meanVolts: number; lastWindowChangeVolts: number }` (relative to the stage's model rest: a rise);
  - `replayRectifier(band: Band, law: RectifierLaw, a: Float64Array): { tp67: ReplayWindow; tp66: ReplayWindow }`: repeats `a` periodically for 2 s at 64 kHz from rest, feeds s = |a| to the law's pre-integrator step, and reads the last 100 cycles and the 100 before;
  - `replayIntegrator(band: Band, law: IntegratorLaw, follower: Float64Array): { line: ReplayWindow; lineMinVolts: number; lineMaxVolts: number }`: the same for the integrator step, driven by the card's follower as the model's tp66 (its follower being unity); the line's ripple is read over the last 100 cycles (decision 3, R3);
  - `modelGainDb(band: Band, scale: number): number` (R1; `20·log10(amplifierGain(band)·scale)`).
- [ ] **Step 1: Write the failing tests:**
  - `replay from the zero-signal traces leaves every stage at rest to 1 µV`, for every law (Review Focus 2);
  - `replay of a constant drive equals the closed-form PWL equilibrium` (PWL rectifier: tp67 for a DC drive s from the region-1 node equation, to 1e-9 V);
  - `the replay uses 64 kHz and 128000 samples, and its windows are 6400 samples`;
  - `replayIntegrator on the vendored band 2 -40 dBV trace is stable: |lastWindowChangeVolts| < 1 mV` for each law.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: open-loop replay of the detector stages from the card's traces".

### Task 5: The closed-loop probe and the comparison module

**Files:**
- Modify: `src/detector-variants.ts` (`detectorStagesAt`; `acRms` from `src/ac-rms.ts`).
- Create: `src/detector-stages-comparison.ts`.
- Test: `test/detector-variants.test.ts`, `test/detector-stages-comparison.test.ts`.

**Interfaces:**
- Consumes: Tasks 2-4; `riseAgreement`, `nearBoundary`, `riseGainEffectDb`, `levelAgrees` (control-voltage-comparison.ts); `DETECTOR_VARIANTS`.
- Produces (probe):
  - `interface BandStages { band: Band; theveninMixRms: number; driveRms: number; rises: Record<"tp67" | "tp66" | "tp65" | "line", number>; lastWindowChanges: Record<"tp67" | "tp66" | "tp65" | "line", number> }`;
  - `detectorStagesAt(options, frequencyHz, levelDbv, sampleRateHz): BandStages[]`: the `controlVoltsAt` run with the detector observer, over the same last 100 ms; rises are means less `restVolts()`. Its `line` rise plus the baseline equals `controlVoltsAt`'s mean to 1e-12 V.
- Produces (comparison):
  - `gainAgrees(differenceDb: number): boolean` (|d| ≤ 0.25); `stageAgrees(gainEffectDb: number): boolean` (|e| ≤ 0.25);
  - `lineEquivalentVolts(stageDifferenceVolts: number, downstream: readonly number[]): number` (the difference times the product of the card's later transfer ratios); `ratioLineEquivalentVolts(modelRatio, cardRatio, cardRiseIntoStage, downstream)`;
  - `discriminating(law: GainLaw, cell: CircuitCell, cardRiseVolts: number): boolean` (decision 3: the law's +1 mV gain effect is non-zero and the card's rise is at least 10 mV);
  - `type StageExclusion = "card node not stable" | "model not stable" | "trace seam"`;
  - `type StageReading` = the readings of decision 4, as string literals, plus `"not discriminating at this level"`;
  - `interface ReplayRow` and `interface ClosedLoopRow`, each with the raw figures (mV, %, dB), the descriptive rule (ii) columns, the gain effect, `agrees: boolean | null` (null when excluded or not discriminating), the exclusion, `nearBoundary` per scored quantity, and the reading;
  - `interface OmissionRow { band; inputDbv; omission: "Qn09 base current" | "follower Vbe" | "control-line leak"; cardTransfer: number; lineEquivalentVolts: number; gainEffectDb: number }` (R3, no reading);
  - `compareReplayGain(band, level, card: CardStageCell, cardGain: { emitter: number; collector: number }): ReplayRow[]` (R1);
  - `compareReplayRectifier(band, level, law: RectifierLaw, replay: ReturnType<typeof replayRectifier>, card: CardStageCell, circuit: CircuitCell, gainLaw: GainLaw, anodeBiasVolts: number, seam: boolean): ReplayRow[]` (R2);
  - `omissions(band, level, card: CardStageCell, circuit: CircuitCell, gainLaw: GainLaw): OmissionRow[]` (R3);
  - `compareClosedLoop(variant: string, stages: readonly BandStages[], level: DrivenLevel, card: readonly CardStageCell[], circuits: CircuitCells, laws): ClosedLoopRow[]` (C);
  - `eligibleCounts(rows): { perBand: ReadonlyMap<Band, { eligible: number; discriminating: number; agrees: number }>; total: ...; excluded: readonly { row; reason: StageExclusion }[] }`.
- [ ] **Step 1: Write the failing tests:**
  - `detectorStagesAt's line agrees with controlVoltsAt to 1e-12 V` under each variant;
  - `a stage with |change| ≥ 1 mV is excluded`; `a drifting model output is excluded`; `a trace seam is excluded`; `eligibleCounts uses the eligible denominator` (Review Focus 5);
  - `gainAgrees and stageAgrees at 0.25 dB and not above`;
  - `a cell where the gain law is flat gives "not discriminating at this level"`; `a cell with a card rise under 10 mV gives the same`; `counts are per band and in total` (Review Focus 5);
  - `lineEquivalentVolts carries by the card's later transfer ratios`; `a model ratio of 1 against a card ratio of 0.977 is carried at the card's rise into that stage` (Review Focus 7);
  - `omissions report the card's transfers with their gain effects and carry no reading` (Review Focus 7);
  - `a rectifier replay above the card that does not agree reads "supports the rectifier stage as modelled ..."`, `below reads "... departs below the card"`, `agreeing reads "weakens ..."`.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: closed-loop detector-stage probe and comparison module".

### Task 6: The comparison report

**Files:**
- Create: `scripts/detector-stages-comparison.ts`; `docs/a-type-encoder/research/data/detector-stages-comparison.txt` (generated).

- [ ] **Step 1: Write the script.** Its report states:
  - its header: the fingerprint; the vendored files' source commit and sha256; decision 4's rules verbatim, with the line that they are screening thresholds;
  - (R1) per band and level: the card's Thevenin gain (emitter and collector), the model's ideal and corrected gains, the differences, and the fixture's `ampGainEmitterDb` unscored, with the definitional note; and per band, Qn07's operating point, the card's beside `amplifierOperatingPoint`'s, unscored (decision 8(a));
  - (R2) per law, band and level: the drive's common-mode diagnostic; tp67 and tp66 rises beside the card's, with the line-equivalent difference, gain effect, descriptive rule (ii) columns, agreement and reading; the anode-bias estimate and its gain effect beside each row; the Cn08/Cn09 and Rn33/Rn34 omission stated;
  - (R3) per band and level: the three omissions with the card's transfer, line-equivalent mV and gain effect, unscored; and per integrator law, the replayed line's ripple, its 2 kHz component, its stability and its Qn09 cut-off count, beside the card's control ripple and its 1 kHz and 2 kHz components, with the seam flag where it applies (decision 3);
  - (C) per variant, band and level: the Thevenin mix level and the running gain, the four rises, the rectifier efficiency and the transfer ratios, each with its line-equivalent difference and gain effect; no "first stage";
  - every raw difference, with "near the boundary" marks; per table, the excluded and non-discriminating cells with their reasons, and the counts per band and in total;
  - the readings of decision 4 that the outcomes meet, as "supports", "weakens" or "departs below", never as a cause found.
- [ ] **Step 2: Run it** (`bun scripts/detector-stages-comparison.ts`). Check that its (C) control-line means equal `data/control-voltage-comparison.txt`'s model means to the printed digits.
- [ ] **Step 3: Commit and push** the script and the report. Message: "Research: the model's detector stages beside the card's".

### Task 7: Regenerate the reports at the final fingerprint

No new code.

- [ ] **Step 1: Run `bun scripts/plausibility.ts`, then `bun scripts/detector-sensitivity.ts`, detached with nohup** (each as the script's header says), with bounded waits. Then re-run `bun scripts/control-voltage-comparison.ts` and `bun scripts/detector-stages-comparison.ts`.
- [ ] **Step 2: Check.**
  - `git diff` on the three older reports shows only their fingerprint and run-time lines changed.
  - All four reports print the fingerprint `modelFingerprint()` returns (Review Focus 1).
  - Any other change stops the task and is reported to the operator.
- [ ] **Step 3: Commit and push.** Message: "Research: reports regenerated at the detector-stages fingerprint".

### Task 8: Record the outcomes

**Files:**
- Modify: `docs/a-type-encoder/research/open-questions.md` (A1, A2 (including Qn07's operating point, decision 8(a)), A3), `plausibility.md`, `README.md`.

- [ ] **Step 1: Write decision 5's additions.** Every figure is quoted from `data/detector-stages-comparison.txt`. Every reading is one of decision 4's, applied as written. Nothing is adopted or concluded beyond it.
- [ ] **Step 2: Check every figure in the additions against the report** (a script, not by eye). Expected: all match.
- [ ] **Step 3: Commit and push.** Message: "Research: detector-stages comparison outcomes in the open questions".
- [ ] **Step 4: Hand-off.** The controller reports the outcomes per decision 4 to the operator. What to do about A1 and A2 next is the operator's call.

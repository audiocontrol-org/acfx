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

**Not yet approved.** Scope (both closed loop and replay) and the A2 gain definition (the Thevenin gain from the traces) were chosen by the operator on 2026-12-13. Each decision below is a recommendation from the controller, for the operator to approve or change.

1. **Vendoring.** As the control-voltage precedent:
   - Copy `detector-stages.json`, `detector-stages-traces.json` and `docs/cat22/detector-stages.md` byte for byte from audio-circuits at d751e113 to `tests/fixtures/a-type-encoder/detector-stages/`.
   - Write a `VENDORED.md` there giving:
     - the source commit and sha256 of each file;
     - the class "diagnostic (not fitting data, not an acceptance curve)";
     - the approval (2026-12-13, at 81ac05a8), and the Rn30 departure, approved; the fixture's own notes still call it pending, because they were written before the approval;
     - the null cells, the columns and the traces' layout.
   - Nothing is fitted to it, and no variant is adopted from it.
2. **The amplifier gain (A2) is the gain against the Thevenin mix** (operator's choice).
   - The model's gain, `amplifierGain(band)` (12.97, 22.26 dB) times the variant's `detectorGainScale`, is defined from the Thevenin mix `w_in·x + w_out·y` (`detectorWeights`) to the splitter's output.
   - The fixture's `mixRms` is read at Cn07's + plate. That node sits near Qn07's virtual ground, so `ampGainEmitterDb` (about 45.5 dB) is a different quantity. It is reported, unscored, with the definitional difference stated.
   - The card's Thevenin gain is computed from the traces: the AC RMS of the splitter output over the AC RMS of `w_in·compressorInput + w_out·compressorOutput`, sample by sample over the 20 traced cycles, for the emitter and for the collector.
   - A scratch calculation by the controller (not a result of this plan) gave about 21.12 dB for the emitter in every band and level, about −1.14 dB from the ideal. Task 3's test pins the value the code computes, not this one.
3. **What is compared.** For each band and driven level (−45, −40 and −30 dBV at 1 kHz). A *rise* is a stage's mean minus its zero-signal mean in the same frame.
   - **(R) Replay, open loop.** Each model stage is driven by the card's own input to that stage, taken from the traces. Each trace is 20 settled cycles at 64 points per cycle. It is repeated periodically for 2 s at 64 kHz (h = 1/64000). The model stage runs from its rest, and its output is read over the last 100 cycles, the fixture's window.
     - **(R1) Amplifier.** The card's Thevenin mix through the model's gain, ideal and corrected, beside the card's splitter output: the Thevenin gain in dB (decision 2). No time stepping is needed.
     - **(R2) Rectifier and pre-integrator.** They are one stage in the model: the pre-integrator's current loads tp67 (KCL at tp67). The drive is the card's splitter output, AC only: a(t) = (emitter(t) − collector(t))/2, each about its window mean, so s = |a| as the model takes it.
       - The common-mode part (emitter + collector)/2 is reported as its AC RMS against a's, as a diagnostic of the symmetric-drive assumption.
       - Outputs: the model's tp67 and tp66 rises beside the card's `rectifierRiseVolts` and `preIntegratorRiseVolts`.
       - Run under each rectifier law and pre-integrator network the variants use: PWL; exponential rectifier; exponential rectifier and exponential pre-integrator pair.
       - The model omits the coupling capacitors Cn08 and Cn09 and the anode bias resistors Rn33 and Rn34 (detector.md; detector-exp.ts). The card's splitter outputs are read before them. A departure in R2 may therefore come from that omission, and the report says so.
     - **(R3) Follower and integrator.** The drive is the card's tp66: the model's tp66 rest plus (the card's pre-integrator trace minus the card's zero-signal `preIntegratorMeanVolts`). Outputs: the model's tp65 and control-line rises beside the card's `followerRiseVolts` and `controlRiseVolts`.
       - Run under each integrator diode law: PWL and exponential.
       - The model folds Qn09's Vbe into the rest point, so its tp65 equals its tp66 while Qn09 conducts. The card's follower rise is below its pre-integrator rise, so R3's tp65 reading tests that simplification directly.
   - **(C) Closed loop.** The running model at 48 kHz for 2 s from rest (the `controlVoltsAt` probe), under each of the six detector variants. Over the last 100 ms:
     - the Thevenin mix AC RMS, beside the card's (decision 2), and the drive's AC RMS, beside the card's splitter emitter AC RMS;
     - the tp67, tp66, tp65 and control-line rises, beside the card's rectifier, pre-integrator, follower and control rises;
     - each stage's transfer of rise: tp66/tp67, tp65/tp66 and line/tp65, beside the card's same ratios, and tp67's rise over the drive's AC RMS, beside the card's rectifier rise over its splitter emitter AC RMS.
     - The loop is closed, so every stage sees the compressor output that the whole loop sets (the request's Expectations). The transfer ratios are what (C) can localise; the absolute rises carry the loop.
   - **Eligibility.** A cell is scored only when every one of these holds; otherwise it is listed with its reason and never scored, and counts are out of the eligible cells:
     - the card stage's own change at its stop and at the zero-signal stop, |`<stage>ChangeVolts`| and |`<stage>ZeroSignalChangeVolts`|, is under 1 mV (the fixture leaves the stage rises unscreened; the control line keeps its `riseValid`);
     - the model output's last two 100-cycle (R) or 100 ms (C) window means agree within 1 mV;
     - for (R), the trace's periodic seam: for each traced node used, |v[first] − v[last]| is no larger than the largest one-sample step inside the trace. A larger seam is listed as "trace seam".
4. **Comparison rules.** These are **screening thresholds**: they sort outcomes for reading, and none is a measured uncertainty of these nodes. They reuse the control-voltage comparison's approved scales where those apply.
   - **Raw figures.** Every raw difference is reported. Any cell within ±50% of its threshold is marked "near the boundary".
   - **A rise agrees** under the control-voltage comparison's rule (ii): within ±10% of the card's rise where the card's |rise| is at least 10 mV, and within 1 mV absolute where it is under 10 mV. The ratio is null under the absolute rule. This applies to every stage rise in (R2), (R3) and (C).
   - **A transfer ratio agrees** (C) within ±10% of the card's ratio, and only where both rises in it are at least 10 mV; otherwise it is reported and not scored.
   - **A gain agrees** (R1, and the drive in (C)) within ±0.25 dB.
     - Why: no approved scale exists for a gain inside the detector. The two candidate gains, ideal and corrected, differ by 0.97 dB. A threshold must be under half that (0.485 dB) for a reading to tell them apart; 0.25 dB is about half of that bound.
   - **A Thevenin mix level agrees** (C) within 0.5 dB, the control-voltage comparison's level rule (iv).
   - **Gain effect.** Each control-line rise difference is also given as a gain effect in dB, by `riseGainEffectDb`, as in the control-voltage comparison, beside A1's offset of about 2-3 dB.
   - **Readings.** They support or weaken a hypothesis; they do not find a cause.
     - (R), a stage whose input is the card's own: its output rise agrees: "weakens <stage>, under this law, as a source of the excess"; it does not agree with the model above the card: "supports <stage>, under this law, as a source of the excess"; with the model below the card: "<stage>, under this law, departs below the card".
     - (R1): the gain agrees with the ideal, with the corrected, with both or with neither; each is stated as such.
     - (C): the first stage, in signal order (mix, drive, tp67, tp66, tp65, line), whose rise or level does not agree is reported as "where the excess first appears in the closed loop, under this variant". A transfer ratio that does not agree supports that stage, under that variant, as a source of the excess.
   - No variant is adopted, and no parameter is tuned, from any outcome. What follows is the operator's call.
5. **Documents.**
   - `open-questions.md` A1, A2 and A3 each gain a "Since compared (detector stages)" bullet stating the outcomes under decision 4.
   - `plausibility.md` gains a "Detector stages against the card" section.
   - `README.md`'s P8 row points to the comparison.
   - They state outcomes against the approved rules, not conclusions beyond them.
6. **Fingerprint.** Tasks 2, 4 and 5 change `src/*.ts`, which moves the model fingerprint. So `data/plausibility-report.txt`, `data/detector-sensitivity-report.txt` and `data/control-voltage-comparison.txt` are regenerated at the final fingerprint. Only their fingerprint and run-time lines may change; any other change is reported to the operator, not explained away.
7. **Execution.** Subagent-driven, with a separate implementer and reviewer per task, as the previous plan.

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
4. **Trace alignment and periodicity.** Each trace entry is keyed by band and run; its nodes are named in `volts` and `nodeMap`. Tests: entries are selected by `band` and `inputDbv`, never by position, and a reordered traces file gives the same result; the timebase is uniform at 64 points per cycle, and a non-uniform one is refused; the seam check flags a trace whose first and last samples jump more than its largest in-trace step (Tasks 1 and 3).
5. **Null cells and eligibility.** The zero-signal row holds null for the rises, the AC RMS values and the running gains. Tests: the card module refuses a null where it needs a number, naming the column; a stage with |change| ≥ 1 mV, a drifting model output and a trace seam are each excluded with their reason; counts use the eligible denominator (Tasks 3 and 5).
6. **Wrong file.** A different file under a vendored name must not load silently. Test: the loader refuses a `detector-stages` curve whose class is not diagnostic or whose tolerances are not empty, and a traces file of another format; the vendoring test checks each file's sha256 against VENDORED.md (Task 1).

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
  - `interface StageTrace { band: Band; run: "zero-signal" | "driven"; inputDbv: number | null; stopSeconds: number; settled: boolean; timebaseSeconds: Float64Array; volts: Record<TraceNode, Float64Array> }`;
  - `loadDetectorStagesTraces(path: string): readonly StageTrace[]`: refuses any format but `cat22-detector-stages-traces`, a missing node, unequal lengths or a non-uniform timebase (step not within 1e-9 relative of 1/64000 s), naming what is wrong;
  - `traceFor(traces, band: Band, inputDbv: number | null): StageTrace`: selects by band and level, and throws on none or more than one.

- [ ] **Step 1: Copy the files.** Use `git -C /home/orion/work/audio-circuits-work/cat22 show d751e113:<path> > <target>` for all three. Write `VENDORED.md` in the control-voltage file's layout (decision 1).
- [ ] **Step 2: Write the failing tests:**
  - `detector-stages fixture loads with the diagnostic class and four band series`;
  - `detector-stages with another class is refused`; `detector-stages with tolerances is refused`;
  - `traces load: 16 entries, 9 nodes, 1280 samples each, uniform at 64 points per cycle`;
  - `a traces file of another format is refused`; `a non-uniform timebase is refused`;
  - `traceFor selects by band and level, and a reordered file gives the same trace` (Review Focus 4);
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
- Create: `src/detector-stages-card.ts`.
- Test: `test/detector-stages-card.test.ts`.

**Interfaces:**
- Consumes: Task 1; `detectorWeights` (detector.ts).
- Produces:
  - `type Stage = "rectifier" | "preIntegrator" | "follower" | "control"`;
  - `interface CardStageCell { band: Band; inputDbv: DrivenLevel; rises: Record<Stage, number>; changes: Record<Stage, { at: number; zeroSignal: number }>; splitterEmitterRms: number; splitterCollectorRms: number; fixtureAmpGainEmitterDb: number }` (control's change is `controlChangeVolts` at the stop; zero-signal from the zero-signal row);
  - `cardStageCells(fixture): { driven: readonly CardStageCell[]; zeroMeans: ReadonlyMap<Band, Record<Stage, number>> }`, selected by the `band` coordinate and the `run`/`inputDbv` columns; throws on a null where a number is needed, naming the column;
  - `theveninMix(trace: StageTrace): Float64Array` (`w_in·compressorInput + w_out·compressorOutput`, sample by sample);
  - `acRms(x: Float64Array): number` (about the mean, two passes; shared with detector-variants.ts, moved, not copied);
  - `cardTheveninGainDb(trace): { emitter: number; collector: number }`;
  - `replayDrive(trace): { a: Float64Array; commonModeRms: number; differentialRms: number }` (decision 3, R2);
  - `replayTp66(trace, zeroMean: number, modelRest: number): Float64Array` (decision 3, R3);
  - `seamJump(trace, node: TraceNode): { seam: number; largestStep: number; flagged: boolean }`.
- [ ] **Step 1: Write the failing tests:**
  - `cardStageCells reads the pinned band 2 -40 dBV rises` and `the zero-signal rectifier means` (Global Constraints);
  - `cardStageCells refuses a null where a number is needed, naming the column` (Review Focus 5);
  - `the Thevenin mix uses compressorInput and compressorOutput with detectorWeights, never mixRms` (Review Focus 3): checked against a hand-built trace;
  - `cardTheveninGainDb of the vendored band 2 -40 dBV trace` equals the value the function computes from the vendored file by an independent two-line loop in the test (no pinned scratch value);
  - `replayDrive of a trace with collector = −emitter has zero common mode and a = emitter AC`;
  - `replayTp66 of the zero-signal trace is the model rest to 1 µV` (Review Focus 2);
  - `seamJump flags a trace whose ends jump more than its largest step` (Review Focus 4).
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
  - `replayIntegrator(band: Band, law: IntegratorLaw, tp66: Float64Array): { tp65: ReplayWindow; line: ReplayWindow }`: the same for the integrator step;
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
- Modify: `src/detector-variants.ts` (`detectorStagesAt`; `acRms` from Task 3).
- Create: `src/detector-stages-comparison.ts`.
- Test: `test/detector-variants.test.ts`, `test/detector-stages-comparison.test.ts`.

**Interfaces:**
- Consumes: Tasks 2-4; `riseAgreement`, `nearBoundary`, `riseGainEffectDb`, `levelAgrees` (control-voltage-comparison.ts); `DETECTOR_VARIANTS`.
- Produces (probe):
  - `interface BandStages { band: Band; mixRms: number; driveRms: number; rises: Record<"tp67" | "tp66" | "tp65" | "line", number>; lastWindowChanges: Record<"tp67" | "tp66" | "tp65" | "line", number> }`;
  - `detectorStagesAt(options, frequencyHz, levelDbv, sampleRateHz): BandStages[]`: the `controlVoltsAt` run with the detector observer, over the same last 100 ms; rises are means less `restVolts()`. Its `line` rise plus the baseline equals `controlVoltsAt`'s mean to 1e-12 V.
- Produces (comparison):
  - `gainAgrees(differenceDb: number): boolean` (|d| ≤ 0.25); `ratioAgrees(model: number, card: number): boolean` (within ±10%);
  - `type StageExclusion = "card stage not stable" | "model not stable" | "trace seam"`;
  - `type StageReading` = the readings of decision 4, as string literals;
  - `interface ReplayRow` and `interface ClosedLoopRow`, each with the raw figures, the rule, `agrees: boolean | null` (null when excluded), the exclusion, `nearBoundary` per scored quantity, and the reading;
  - `compareReplay(...)`, `compareClosedLoop(variant, stages: readonly BandStages[], level, card)`, `eligibleCounts(rows)`.
- [ ] **Step 1: Write the failing tests:**
  - `detectorStagesAt's line agrees with controlVoltsAt to 1e-12 V` under each variant;
  - `a stage with |change| ≥ 1 mV is excluded`; `a drifting model output is excluded`; `a trace seam is excluded`; `eligibleCounts uses the eligible denominator` (Review Focus 5);
  - `gainAgrees at 0.25 dB and not above`; `a transfer ratio with a rise under 10 mV is not scored`;
  - `the first stage in signal order that does not agree is the one reported` (C);
  - `a replay output above the card's that does not agree reads "supports"`, `below reads "departs below"`, `agreeing reads "weakens"`.
- [ ] **Step 2: Run.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the tests and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: closed-loop detector-stage probe and comparison module".

### Task 6: The comparison report

**Files:**
- Create: `scripts/detector-stages-comparison.ts`; `docs/a-type-encoder/research/data/detector-stages-comparison.txt` (generated).

- [ ] **Step 1: Write the script.** Its report states:
  - its header: the fingerprint; the vendored files' source commit and sha256; decision 4's rules verbatim, with the line that they are screening thresholds;
  - (R1) per band and level: the card's Thevenin gain (emitter and collector), the model's ideal and corrected gains, the differences, and the fixture's `ampGainEmitterDb` unscored, with the definitional note;
  - (R2) per law, band and level: the drive's common-mode diagnostic; tp67 and tp66 rises beside the card's, with the rule, ratio, agreement and reading; the Cn08/Cn09 omission stated;
  - (R3) per law, band and level: tp65 and line rises beside the card's follower and control rises, with the same columns, and the control-line gain effect;
  - (C) per variant, band and level: the mix and drive levels, the four rises, the transfer ratios, the first stage that does not agree, and the gain effect;
  - every raw difference, with "near the boundary" marks; per table, the excluded cells with their reasons and the counts out of the eligible cells;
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
- Modify: `docs/a-type-encoder/research/open-questions.md` (A1, A2, A3), `plausibility.md`, `README.md`.

- [ ] **Step 1: Write decision 5's additions.** Every figure is quoted from `data/detector-stages-comparison.txt`. Every reading is one of decision 4's, applied as written. Nothing is adopted or concluded beyond it.
- [ ] **Step 2: Check every figure in the additions against the report** (a script, not by eye). Expected: all match.
- [ ] **Step 3: Commit and push.** Message: "Research: detector-stages comparison outcomes in the open questions".
- [ ] **Step 4: Hand-off.** The controller reports the outcomes per decision 4 to the operator. What to do about A1 and A2 next is the operator's call.

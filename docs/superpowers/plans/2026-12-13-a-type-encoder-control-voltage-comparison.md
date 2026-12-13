# A-Type Encoder Control-Voltage Comparison Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Vendor the operator-approved CAT22 control-voltage fixture from audio-circuits, and set the block model's control voltage, compressor input level and gain law beside the running card's, per band, level and detector variant, under comparison rules the operator approves here.

**Architecture:**
- The fixture is copied byte for byte, with a VENDORED.md, as the gain-stage sweep was (c878524). The research loader learns its curve id.
- A pure module turns the fixture's rows and the model into comparison rows.
- A script writes `data/control-voltage-comparison.txt`.
- The two committed reports are regenerated, because any `src/*.ts` change moves the model fingerprint.
- The research documents record the outcomes against the approved rules, and nothing else.

**Tech Stack:** TypeScript (strict) on Bun, `bun test`, in `tools/a-type-encoder-research`.

**Spec:**
- The request: `docs/a-type-encoder/research/control-voltage-request.md`, "How acfx uses it" and "Expectations".
- The fixture and its acceptance report in audio-circuits (oletizi/audio-circuits, branch feature/cat22, commit dc68c49d):
  - `circuits/cat22/reference/fixtures/control-voltage.json`;
  - `docs/cat22/control-voltage.md`, approved by the operator 2026-12-13 at 089ef633.
- Open questions A1, A2 and A3 in `docs/a-type-encoder/research/open-questions.md`.

## Operator decisions for this plan

**Approved by the operator, 2026-12-13** ("yes": decisions 1-5 as revised in ecf7df1 after the review, and subagent-driven execution with a separate agent and reviewer per task). Each was a recommendation from the controller.

1. **Vendoring.** As the gain-stage precedent:
   - Copy `control-voltage.json` and `docs/cat22/control-voltage.md` byte for byte from audio-circuits at dc68c49d to `tests/fixtures/a-type-encoder/control-voltage/`.
   - Write a `VENDORED.md` there giving:
     - the source commit and sha256 of each file;
     - the class "diagnostic (not fitting data, not an acceptance curve)";
     - the approval (2026-12-13, at 089ef633);
     - the null and boolean cells.
   - Nothing is fitted to it, and no variant is adopted from it.
2. **What is compared.** For each band and driven level (−45, −40 and −30 dBV at 1 kHz), and for each of the six detector variants (`DETECTOR_VARIANTS`):
   - **(i) Baseline.** The model's zero-signal control voltage beside the circuit's zero-signal mean.
     - The model maps its rest onto the gain law's `baselineControlV` by construction (gain-law.md, "Composition").
     - So (i) tests A3's assumption that the sweep's held operating point is the running card's zero-signal state.
   - **(ii) Rise.** The model's rise beside the circuit's `controlRiseVolts`.
     - The model's rise is the variant's `controlVoltsAt` mean after 2 s (the probe of `data/detector-sensitivity-report.txt`) minus `baselineControlV`.
     - The table gives the difference in mV and the ratio model/circuit.
     - **Eligibility.** A cell is scored only when both hold:
       - the circuit's `riseValid` is true;
       - the model is stable on comparable windows: its last two 100 ms means agree within 1 mV (|`lastWindowChangeVolts`| < 0.001), the circuit's own control rule.
     - An ineligible cell is listed separately with its reason and is never scored. Counts are out of the eligible cells.
     - The ratio is null when the circuit's |rise| is under 10 mV.
     - **Gain effect.** Each rise difference is also given as a gain effect in dB. That is the law's `gainDb` at the circuit's mean control voltage minus at that voltage plus the difference, at the circuit's input level. This shows what the difference means against A1's offset of about 2-3 dB.
   - **(iii) Gain law at the circuit's own operating point.** The law's `gainDb(law, controlMeanVolts, 20·log10(compressorInputRms), 1000)` minus the circuit's `compressorGainDb`.
     - It is computed from the circuit's columns only, so it is the same for every variant.
     - **It is an operating-point proxy, not an isolation of the gain law.** The open-loop law at the mean control voltage need not reproduce a closed-loop RMS ratio: the control voltage ripples and is correlated with the audio.
     - So the law's gain spread across the circuit's ripple is reported beside the residual: `gainDb` at `controlMinVolts` minus at `controlMaxVolts`.
   - **(iv) Compressor input level, in the running model.** The AC RMS at band n's compressor input, measured during the same `controlVoltsAt` probe over its last 100 ms, as 20·log10(RMS). It is set beside 20·log10(the circuit's `compressorInputRms`).
     - The probe measures what the realised digital filters at 48 kHz actually feed the compressor, not the analog design.
     - The analog design's level, 20·log10(|inputLowPass · bandFilter(n)| at 1 kHz) + the pin-10 level, is reported beside it as a separate diagnostic, and scores nothing.
3. **Comparison rules.** These are **screening thresholds**: they sort outcomes for reading, and none is a measured uncertainty of these nodes.
   - **Why each limit.**
     - The 1 mV figure is the circuit's own settling scale, not an error bound.
     - The 0.5 dB figure is C3's tolerance on total encoder gain, not on the compressor's internal gain.
     - The 10% figure is C6's tolerance on timing, not on the detector's rise.
     - They are offered because they are already approved scales in this work. What lets them tell the hypotheses apart is the gain effect: (ii)'s gain effect and (iii)'s residual are both in dB, beside A1's offset of about 2-3 dB.
   - **Raw figures.** Every raw difference is reported. Any cell within ±50% of its threshold is marked "near the boundary", so the operator sees what a different limit would change.
   - **(i) agrees** when the difference is under 1 mV.
   - **(iii) and (iv) agree** within 0.5 dB.
   - **(ii) agrees**, for an eligible cell (decision 2), in one of two ways:
     - within ±10% of the circuit's rise, where its |rise| is at least 10 mV;
     - within 1 mV absolute, where its |rise| is under 10 mV (bands 1 and 4 at these levels).
   - **Readings.** Following the request's Expectations, the loop is closed, so these support or weaken a hypothesis; they do not prove a cause.
     - (iii) and (iv) agree but (ii) does not, for a variant: supports the detector, under that variant, as a cause of A1.
     - (iii) does not agree:
       - It supports the gain law in the running loop as a cause only when the law's gain spread across the circuit's ripple is under 0.25 dB (half the threshold).
       - Otherwise the attribution is reported as **unresolved**: the fixture cannot separate the law from the ripple and correlation effects.
     - (iv) does not agree: supports the level path ahead of the compressor.
     - (i) does not agree: weakens A3's mapping assumption.
   - No variant is adopted, and no parameter is tuned, from any outcome. What follows is the operator's call.
4. **Documents.**
   - `open-questions.md` A1, A2 and A3 each gain a "Since compared" bullet stating the outcomes under decision 3.
   - `plausibility.md` gains a "Control voltage against the card" section.
   - `README.md`'s P8 row points to the comparison.
   - They state outcomes against the approved rules, not conclusions beyond them.
5. **Fingerprint.** Tasks 1 and 2 change `src/*.ts`, which moves the model fingerprint. So `data/plausibility-report.txt` and `data/detector-sensitivity-report.txt` are regenerated at the final fingerprint. Only their fingerprint and run-time lines may change; any other change is reported to the operator, not explained away.

## Global Constraints

- Work in `/Users/orion/work/acfx-work/dolby-a-encoder` (branch feature/dolby-a-encoder); the research tool is `tools/a-type-encoder-research`. Checks: `bunx tsc --noEmit -p tools/a-type-encoder-research` and `bun test` in that directory.
- **Fixture values** used in tests are read from the vendored file, except where a test pins a published value. Published values at −40 dBV (`docs/cat22/control-voltage.md`):
  - circuit control means 2.981152, 3.423657, 2.992977 and 2.954739 V;
  - circuit rises 0.1697, 442.6788, 38.7652 and 0.4696 mV;
  - circuit zero-signal means 2.980983, 2.980979, 2.954212 and 2.954269 V.
- **Model values** at −40 dBV, block-model variant (`data/detector-sensitivity-report.txt`): 2.985860, 3.477723, 3.054281 and 2.962354 V.
- **Code.**
  - Strict TS, `@/` imports, no `any`, no `as Type`, no `@ts-ignore`.
  - Files at 500 lines or fewer.
  - No fallbacks or defaults outside tests: a missing column, band or run throws, naming it.
  - Null cells stay null.
- **Long runs.** The report regeneration in Task 4 runs detached with nohup, uses the run caches (resumable), and is watched with bounded waits.
- **Process.**
  - Commit and push each coherent unit.
  - No AI attribution; no git hooks; never --no-verify; never bare git stash.
  - An agent never authors acceptance criteria for its own artifact: decision 3 is the operator's.
  - Never read anything in audio-circuits' private `cat22-sources`. The vendored files come from the public audio-circuits repository only, by `git show dc68c49d:<path>` in `/Users/orion/work/audio-circuits-work/cat22`.
  - No temporal project-management terms, no "production-ready", no baseless statistics.

## Review Focus

1. **Null cells.** The zero-signal rows hold null for the rise, `riseValid`, the compressor fields and the pin-4 fields. A reader that turns null into 0 would make a zero-signal "rise". Test: the comparison module refuses a null where it needs a number, naming the column, and never reads the compressor fields of a zero-signal row (Task 2).
2. **Band and row order.** Each series is one band, and its rows are runs, zero signal first. A comparison keyed by position would pair the wrong band or level. Test: rows are selected by the `band` coordinate and the `run`/`inputDbv` columns, and a fixture with its series reordered gives the same comparison (Task 2).
3. **Wrong file.** A different file under the vendored name must not load silently. Test: the loader refuses a `control-voltage` curve whose class is not diagnostic or whose tolerances are not empty, and the vendoring test checks each file's sha256 against VENDORED.md (Task 1).
4. **Ineligible and small rises.** A rise from an unsettled baseline or a drifting model must not be scored. A ratio of rises near zero is unstable. Tests (Task 2):
   - a cell with `riseValid` false is excluded, with its reason;
   - a model band with |`lastWindowChangeVolts`| ≥ 1 mV is excluded, with its reason;
   - a zero circuit rise gives a null ratio and the absolute rule;
   - the rule is chosen by |rise|, and exactly 10 mV takes ±10%;
   - counts use the eligible denominator.
5. **The probe changes what it measures.** Adding the compressor-input measurement to the block model must not change any model output, or every committed figure would move. Test: `createBlockModel` with and without the observer gives bit-identical taps and control voltages over the same input (Task 2). Task 4's report diffs check the same at full scale.

---

### Task 1: Vendor the fixture and teach the loader its curve

**Files:**
- Create: `tests/fixtures/a-type-encoder/control-voltage/control-voltage.json`, `control-voltage.md`, `VENDORED.md`.
- Modify: `tools/a-type-encoder-research/src/fixtures.ts`.
- Test: `tools/a-type-encoder-research/test/fixtures.test.ts`.

**Interfaces:**
- Produces:
  - `CurveId` gains `"control-voltage"`;
  - `CONTROL_VOLTAGE_VALIDATION_CLASS = "diagnostic (not fitting data, not an acceptance curve)"`;
  - `CONTROL_VOLTAGE_DIR` (the vendored directory);
  - `loadFixture` requires that class and empty tolerances for `control-voltage`, as it does for `gain-stage`.

- [ ] **Step 1: Copy the files.** Use `git -C /Users/orion/work/audio-circuits-work/cat22 show dc68c49d:<path> > <target>` for both. Write `VENDORED.md` in the gain-stage file's layout (decision 1).
- [ ] **Step 2: Write the failing tests:**
  - `control-voltage fixture loads with the diagnostic class and four band series`;
  - `control-voltage with another class is refused`;
  - `control-voltage with tolerances is refused`;
  - `vendored control-voltage files match the sha256 in VENDORED.md` (Review Focus 3).
- [ ] **Step 3: Run `bun test test/fixtures.test.ts`.** Expected: FAIL.
- [ ] **Step 4: Implement.**
- [ ] **Step 5: Run the test and typecheck.** Expected: PASS.
- [ ] **Step 6: Commit and push.** Message: "Vendor the CAT22 control-voltage fixture (diagnostic)".

### Task 2: The probe's input measurement and the comparison module

**Files:**
- Modify: `tools/a-type-encoder-research/src/block-sim.ts` (an optional observer), `src/detector-variants.ts` (`controlVoltsAt` measures compressor-input RMS).
- Create: `tools/a-type-encoder-research/src/control-voltage-comparison.ts`.
- Test: `test/control-voltage-comparison.test.ts`, `test/detector-variants.test.ts`, `test/block-sim.test.ts`.

**Interfaces:**
- Consumes:
  - Task 1's loader and `column`;
  - `gainDb` and `GainLaw` (gain-law.ts); `loadGainLaws` and `lawFor` (gain-law-file.ts);
  - `inputLowPass`, `bandFilter` (block-sim.ts), and the analog `response` (analog.ts), for the analog diagnostic only;
  - `discretise` and `digitalResponse` (digital.ts), for the test.
- Produces (probe):
  - `interface BlockObserver { compressorInput(band: Band, x: number): void }`;
  - `createBlockModel(config, sampleRateHz, options?, observer?: BlockObserver)`, which calls the observer with each compressor's input and changes nothing else;
  - `BandControl` gains `compressorInputRms: number`. It is the AC RMS of the compressor input over the same last 100 ms window as `meanVolts`: RMS about the window mean.
  - `detector-sensitivity.ts`'s printed lines do not change.
- Produces (comparison):
  - `type DrivenLevel = -45 | -40 | -30`.
  - `interface CircuitCell { band: Band; inputDbv: DrivenLevel; controlMeanVolts; controlMinVolts; controlMaxVolts; controlRiseVolts: number; riseValid: boolean; compressorInputRms; compressorGainDb: number }`.
  - `interface CircuitZero { band: Band; controlMeanVolts: number }`.
  - `circuitCells(fixture: Fixture): { driven: readonly CircuitCell[]; zero: readonly CircuitZero[] }`. It selects rows by the `band` coordinate and the `run`/`inputDbv` columns, and throws on a missing band, run or column, or on a null where a number is needed.
  - `analogCompressorInputDbv(band: Band, pin10Dbv: number, frequencyHz: number): number` (diagnostic only).
  - `gainLawResidualDb(law: GainLaw, cell: CircuitCell): number`, and `rippleGainSpreadDb(law: GainLaw, cell: CircuitCell): number` (`gainDb` at the minimum minus at the maximum control voltage, at the cell's input level).
  - `riseGainEffectDb(law: GainLaw, cell: CircuitCell, riseDifferenceVolts: number): number`.
  - `type Rule = "absolute-1mV" | "relative-10pct"`.
  - `riseAgreement(modelRiseVolts: number, circuitRiseVolts: number): { rule: Rule; differenceVolts: number; ratio: number | null; agrees: boolean }`. The rule is absolute when |circuit rise| < 0.010 V and relative otherwise; the ratio is null when the rule is absolute.
  - `type Exclusion = "circuit rise not valid" | "model not stable"`.
  - `baselineAgrees(differenceVolts: number): boolean` (|d| < 0.001), and `levelAgrees(differenceDb: number): boolean` (|d| ≤ 0.5).
  - `nearBoundary(value: number, threshold: number): boolean` (|value| within ±50% of the threshold).
  - `type GainLawReading = "agrees" | "supports gain law" | "unresolved"`. It is "unresolved" when the residual exceeds 0.5 dB and the ripple spread is at least 0.25 dB.
  - `interface ComparisonRow`:
    - `variant`, `band`, `inputDbv`;
    - `baselineDifferenceVolts`;
    - `excluded: Exclusion | null`;
    - `modelRiseVolts`, `circuitRiseVolts`, `riseDifferenceVolts`, `riseRatio: number | null`, `riseRule`, `riseAgrees: boolean | null` (null when excluded), `riseGainEffectDb`;
    - `gainLawResidualDb`, `rippleGainSpreadDb`, `gainLawReading`;
    - `modelInputDbv`, `circuitInputDbv`, `inputLevelDifferenceDb`, `analogInputDbv`;
    - the agreement flags;
    - a `nearBoundary` flag per scored quantity.
  - `compareVariant(variant: string, model: readonly BandControl[], level: DrivenLevel, circuit: ReturnType<typeof circuitCells>, laws): ComparisonRow[]`.
  - `eligibleCounts(rows: readonly ComparisonRow[]): { eligible: number; agrees: number; excluded: readonly { row: ComparisonRow; reason: Exclusion }[] }`.

- [ ] **Step 1: Write the failing tests:**
  - `observer does not change the model`: bit-identical taps and `controlVolts()` with and without it, over 0.2 s of a −40 dBV 1 kHz sine at 48 kHz (Review Focus 5);
  - `controlVoltsAt compressorInputRms matches the realised filters`: within 0.01 dB of |digitalResponse(discretise(inputLowPass)) · digitalResponse(discretise(bandFilter(n)))| at 1 kHz times the pin-10 RMS, at −40 dBV (the filters ahead of the compressor are linear and see no feedback);
  - `circuitCells reads the published -40 dBV control means and rises` (Global Constraints values; rise 0.4426788 V for band 2, to 1e-7);
  - `circuitCells reads the zero-signal means`;
  - `circuitCells refuses a null where a number is needed, naming the column` (Review Focus 1);
  - `circuitCells gives the same cells when the series are reordered` (Review Focus 2);
  - the Review Focus 4 cases: `a cell with riseValid false is excluded`, `a drifting model band is excluded`, `a zero circuit rise gives a null ratio and the absolute rule`, `exactly 10 mV takes the relative rule`, `eligibleCounts uses the eligible denominator`;
  - `gainLawResidualDb is the law's gain at the circuit's mean control voltage and input level minus the circuit's gain`. Check against `gainDb` called directly;
  - `gain-law reading is unresolved when the ripple spread is at least 0.25 dB`;
  - `compareVariant on the block model's -40 dBV report values gives band 2 model rise 0.496744 V`. This is 3.477723 − band 2's `baselineControlV` from gain-law-fit.json; assert against that file's value.
- [ ] **Step 2: Run the test.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the test and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: compressor-input probe and control-voltage comparison module".

### Task 3: The comparison report

**Files:**
- Create: `tools/a-type-encoder-research/scripts/control-voltage-comparison.ts`; `docs/a-type-encoder/research/data/control-voltage-comparison.txt` (generated).

**Interfaces:**
- Consumes: Task 2; `DETECTOR_VARIANTS` and `controlVoltsAt` (at 48000 Hz, 1000 Hz, each driven level); `modelFingerprint()`.

- [ ] **Step 1: Write the script.** Its report states:
  - its header:
    - the fingerprint;
    - the vendored fixture's source commit and sha256;
    - decision 3's rules verbatim, with the line that they are screening thresholds;
  - (i) per band;
  - (iii) per band and level, with the ripple spread and its reading ("agrees", "supports gain law" or "unresolved"), labelled an operating-point proxy;
  - (iv) per variant, band and level, the running model's level beside the circuit's, with the analog design's level as a separate diagnostic column;
  - (ii) per variant, band and level, with the rule used, the ratio (or null), the gain effect in dB, and agree / does not agree;
  - every raw difference, with "near the boundary" marks;
  - per variant, the excluded cells with their reasons, and the count of cells where (ii) agrees out of the eligible cells;
  - the readings of decision 3 that each variant's outcomes meet, stated as "supports", "weakens" or "unresolved", never as a cause found.
- [ ] **Step 2: Run it** (`bun scripts/control-voltage-comparison.ts`). Check that its block-model means equal `data/detector-sensitivity-report.txt`'s to the printed digits.
- [ ] **Step 3: Commit and push** the script and the report. Message: "Research: the model's control voltage beside the card's".

### Task 4: Regenerate the reports at the final fingerprint

No new code.

- [ ] **Step 1: Run `bun scripts/plausibility.ts`, then `bun scripts/detector-sensitivity.ts`, detached with nohup** (each as the script's header says), with bounded waits. Then re-run `bun scripts/control-voltage-comparison.ts`.
- [ ] **Step 2: Check.**
  - `git diff` on the two older reports shows only their fingerprint and run-time lines changed.
  - All three reports print the fingerprint `modelFingerprint()` returns (Review Focus 5).
  - Any other change stops the task and is reported to the operator.
- [ ] **Step 3: Commit and push.** Message: "Research: reports regenerated at the comparison fingerprint".

### Task 5: Record the outcomes

**Files:**
- Modify: `docs/a-type-encoder/research/open-questions.md` (A1, A2, A3), `plausibility.md`, `README.md`.

- [ ] **Step 1: Write decision 4's additions.** Every figure is quoted from `data/control-voltage-comparison.txt`. Every reading is one of decision 3's, applied as written. Nothing is adopted or concluded beyond it.
- [ ] **Step 2: Check every figure in the additions against the report** (a script, not by eye). Expected: all match.
- [ ] **Step 3: Commit and push.** Message: "Research: control-voltage comparison outcomes in the open questions".
- [ ] **Step 4: Hand-off.** The controller reports the outcomes per decision 3 to the operator. What to do about A1 next is the operator's call.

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

**Proposed; not yet approved.** Each is a recommendation from the controller. No task starts until the operator approves them; the approval is recorded here in its own commit.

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
   - **(iii) Gain law at the circuit's own operating point.** The law's `gainDb(law, controlMeanVolts, 20·log10(compressorInputRms), 1000)` minus the circuit's `compressorGainDb`.
     - It is computed from the circuit's columns only, so it is the same for every variant.
     - The circuit's control ripple (`controlMaxVolts − controlMinVolts`) is shown beside it, because the law is evaluated at the mean.
   - **(iv) Compressor input level.** The model's level at band n's compressor input, 20·log10(|inputLowPass · bandFilter(n)| at 1 kHz) + the pin-10 level, beside 20·log10(the circuit's `compressorInputRms`).
     - This is the linear path of `createBlockModel`, ahead of the compressor.
3. **Comparison rules** (proposed; they state when a quantity "agrees", and what an outcome supports):
   - **(i) agrees** when the difference is under 1 mV, the request's control-agreement figure.
   - **(iii) and (iv) agree** within 0.5 dB, C3's approved tolerance for static gain.
   - **(ii) agrees** within ±10% of the circuit's rise, C6's approved model-agreement tolerance, where that rise is at least 10 mV. Below 10 mV (bands 1 and 4 at these levels), it agrees within 1 mV absolute.
   - **Readings.** Following the request's Expectations, the loop is closed, so these support or weaken a hypothesis; they do not prove a cause.
     - (iii) and (iv) agree but (ii) does not, for a variant: supports the detector, under that variant, as a cause of A1.
     - (iii) does not agree: supports the gain law in the running loop as a cause.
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
4. **Small rises.** A ratio of rises below 10 mV is unstable. Test: the rule picks the absolute 1 mV test for a circuit rise under 10 mV and the ±10% test at or above it, with a case at exactly 10 mV taking ±10% (Task 2).
5. **Stale reports.** A report generated before the src change would carry an old fingerprint. Test: Task 4's check that all three reports print the same fingerprint as `modelFingerprint()` (Task 4).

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

### Task 2: The comparison module

**Files:**
- Create: `tools/a-type-encoder-research/src/control-voltage-comparison.ts`.
- Test: `tools/a-type-encoder-research/test/control-voltage-comparison.test.ts`.

**Interfaces:**
- Consumes: Task 1's loader and `column`; `gainDb` and `GainLaw` (gain-law.ts); `loadGainLaws` and `lawFor` (gain-law-file.ts); `inputLowPass`; `bandFilter` (block-sim.ts); the analog `response` that `smallSignal` uses; `BandControl` (detector-variants.ts).
- Produces:
  - `type DrivenLevel = -45 | -40 | -30`.
  - `interface CircuitCell { band: Band; inputDbv: DrivenLevel; controlMeanVolts; controlMinVolts; controlMaxVolts; controlRiseVolts: number; riseValid: boolean; compressorInputRms; compressorGainDb: number }`.
  - `interface CircuitZero { band: Band; controlMeanVolts: number }`.
  - `circuitCells(fixture: Fixture): { driven: readonly CircuitCell[]; zero: readonly CircuitZero[] }`. It selects rows by the `band` coordinate and the `run`/`inputDbv` columns, and throws on a missing band, run or column, or on a null where a number is needed.
  - `modelCompressorInputDbv(band: Band, pin10Dbv: number, frequencyHz: number): number`.
  - `gainLawResidualDb(law: GainLaw, cell: CircuitCell): number`.
  - `type Rule = "absolute-1mV" | "relative-10pct"`.
  - `riseAgreement(modelRiseVolts: number, circuitRiseVolts: number): { rule: Rule; differenceVolts: number; ratio: number; agrees: boolean }`. The rule is absolute below 0.010 V and relative at or above it.
  - `baselineAgrees(differenceVolts: number): boolean` (|d| < 0.001), and `levelAgrees(differenceDb: number): boolean` (|d| ≤ 0.5).
  - `interface ComparisonRow { variant: string; band: Band; inputDbv: DrivenLevel; baselineDifferenceVolts; modelRiseVolts; circuitRiseVolts; riseDifferenceVolts; riseRatio: number; riseRule: Rule; riseAgrees: boolean; gainLawResidualDb; rippleVolts; inputLevelDifferenceDb: number; gainLawAgrees; inputLevelAgrees; baselineAgrees: boolean }`.
  - `compareVariant(variant: string, model: readonly BandControl[], level: DrivenLevel, circuit: ReturnType<typeof circuitCells>, laws): ComparisonRow[]`.

- [ ] **Step 1: Write the failing tests:**
  - `circuitCells reads the published -40 dBV control means and rises` (Global Constraints values; rise 0.4426788 V for band 2, to 1e-7);
  - `circuitCells reads the zero-signal means`;
  - `circuitCells refuses a null where a number is needed, naming the column` (Review Focus 1);
  - `circuitCells gives the same cells when the series are reordered` (Review Focus 2);
  - `riseAgreement uses absolute 1 mV below 10 mV and ±10% at and above, exactly 10 mV relative` (Review Focus 4);
  - `gainLawResidualDb is the law's gain at the circuit's mean control voltage and input level minus the circuit's gain`. Check against `gainDb` called directly;
  - `modelCompressorInputDbv equals 20·log10 of |inputLowPass · bandFilter| at 1 kHz plus the pin-10 level`;
  - `compareVariant on the block model's -40 dBV report values gives band 2 model rise 0.496744 V`. This is 3.477723 − band 2's `baselineControlV` from gain-law-fit.json; assert against that file's value.
- [ ] **Step 2: Run the test.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run the test and typecheck.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: "Research: control-voltage comparison module".

### Task 3: The comparison report

**Files:**
- Create: `tools/a-type-encoder-research/scripts/control-voltage-comparison.ts`; `docs/a-type-encoder/research/data/control-voltage-comparison.txt` (generated).

**Interfaces:**
- Consumes: Task 2; `DETECTOR_VARIANTS` and `controlVoltsAt` (at 48000 Hz, 1000 Hz, each driven level); `modelFingerprint()`.

- [ ] **Step 1: Write the script.** Its report states:
  - its header: the fingerprint, the vendored fixture's source commit and sha256, and decision 3's rules verbatim;
  - (i) per band;
  - (iii) and (iv) per band and level, with the ripple;
  - (ii) per variant, band and level, with the rule used and agree / does not agree;
  - a count per variant of cells where (ii) agrees, out of 12;
  - the readings of decision 3 that each variant's outcomes meet, stated as "supports" or "weakens", never as a cause found.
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

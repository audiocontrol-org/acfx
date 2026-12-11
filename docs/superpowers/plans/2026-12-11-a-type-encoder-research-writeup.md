# A-type encoder research write-up Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Write the acfx research write-up (`docs/a-type-encoder/research/`) that turns the CAT22 circuit into a block-model DSP design. It closes Milestone 1 on the acfx side.

**Architecture:**
- The write-up is markdown files under `docs/a-type-encoder/research/`. Every number it quotes comes from a committed TypeScript analysis script in `tools/a-type-encoder-research/`, which is a self-contained Bun package. Each result names the script that produced it and the commit it ran at.
- The gain law is fitted to an open-loop gain-stage sweep that audio-circuits produces under its own plan. That sweep is requested in Task 5 and vendored in Task 8. Tasks 1-7 do not wait for it; Tasks 8-10 do.

**Tech Stack:**
- TypeScript in strict mode on Bun 1.3.x (`bun test`), with no runtime dependencies beyond Bun.
- Markdown with Mermaid diagrams.
- The vendored JSON fixtures in `tests/fixtures/a-type-encoder/reference/`.

**Spec:** `docs/superpowers/specs/2026-12-11-a-type-encoder-research-writeup-design.md` (approved). Its parent is `docs/superpowers/specs/2026-12-08-a-type-encoder-acfx-design.md`.

## Global Constraints

- **No product code.** Nothing goes into `core/`, `adapters/` or `tests/core/`. Analysis scripts live only in `tools/a-type-encoder-research/`.
- **TypeScript discipline.** The scripts use TypeScript `strict: true`, with no `any`, no `as` casts and no `@ts-ignore`. Imports use the `@/` alias, mapped to `tools/a-type-encoder-research/src/`. Files stay within 300-500 lines.
- **Anti-goal.** No DSP parameter may be fitted to C1-C6. A check against data that was used for fitting is labelled a **fit residual**. It supports no agreement claim and satisfies no §9.7 target by itself.
- **Fitting data.** The gain law is fitted to the vendored gain-stage sweep, and to nothing else.
- **Evidence classes.** Every parameter carries one of Documented, Derived, Measured, Simulated or Estimated. Estimated values are never promoted silently.
- **Copyright.** Never read, copy or quote anything from `oletizi/cat22-sources` or `/Users/orion/work/audio-circuits-work/cat22-sources`. Cite audio-circuits public docs by path and commit; cite manuals only as audio-circuits already cites them (source id and page).
- **C6 method, copied exactly.** C6 is measured with:
  - a per-cycle AC RMS envelope, one value per whole cycle, with cycles starting at k·period and the step on a cycle boundary;
  - each value placed at its cycle midpoint;
  - crossings interpolated linearly, with times counted from the step;
  - the afterDrive reference at the first whole cycle after the step, and the final value as the mean of the last 20 cycles;
  - "64 points per cycle" is the reference solver's step density, not an acfx sample rate. acfx measures at its own sample rate with window boundaries at exact multiples of the period, which may fall between samples (Task 7). An analysis render may instead use a rate of exactly 64 samples per cycle, which matches the reference;
  - the partner rule: when a time's partner crossing is not `resolved`, that time is invalid if `seconds * frequencyHz < 3`;
  - the missing-result rule (spec §4 item 4);
  - errors reported in percent and in cycles.
- **Test level scale.** This is a fixed, declared full-scale value in volts RMS at pin 10. It is not the plugin calibration, and it does not wait on U37.
- **Commits.** Commit and push after every task. Never use git hooks or `--no-verify`. No AI attribution in commits.
- **Writing tools.** Write files with the Write or Edit tool. Never use `sed -i`, and never put `#` inside multi-line Bash quoted args or heredocs: write the message to a file and use `git commit -F`.
- **Scope.** The scope is the operator's. If a task cannot be done as written, stop and report. Do not narrow it.
- **Wording.** Never call anything "production-ready". No temporal PM terms; use milestone and task.

## Review Focus

1. **A fixture row with null cells** (C3 invalid boost, C6 null times). The reader must keep the null, not coerce it to 0 or NaN. *Test in Task 1.*
2. **An acfx-side C6 run with no comparable crossing**, through overshoot, no change or an unresolved partner. It must count as a mismatch, never be dropped. *Test in Task 7.*
3. **A sub-cycle afterDrive time** (about 0.74 cycles is in C6). The error in cycles must be reported beside the percent. *Test in Task 7.*
4. **Card values drifting from audio-circuits.** A value in `card-values.json` that differs from the audio-circuits sheet at the cited commit must fail the verifier, not pass silently. *Test in Task 2.*
5. **A bilinear-transform phase error near Nyquist at 44.1 kHz.** The realisation check must cover 20 Hz-20 kHz at 44.1, 48 and 96 kHz, not just 1 kHz. *Test in Task 3.*
6. **C6 at 5 kHz and 48 kHz**, where a cycle is 9.6 samples. The fractional-window envelope must agree with the exact-cycle method. *Test in Task 7.*
7. **An audit against the wrong audio-circuits revision.** A checkout whose HEAD is not `auditCommit`, or that has local changes under `circuits/cat22`, must fail the verifier. *Test in Task 2.*

Third-party review of this plan at b2f81e7 (`2026-12-11-a-type-encoder-research-writeup-review.md`): all five findings are accepted and amended in place (Tasks 2, 5, 6, 7 and 9, plus Global Constraints).

---

### Task 1: Research tooling package and fixture reader

**Files:**
- Create:
  - `tools/a-type-encoder-research/package.json` (name `a-type-encoder-research`, private, scripts `test: bun test`, `typecheck: tsc --noEmit`; devDependencies `typescript` and `@types/bun`, both pinned exactly, with the lockfile committed);
  - `tools/a-type-encoder-research/tsconfig.json` (`strict`, `noUncheckedIndexedAccess`, `paths: { "@/*": ["src/*"] }`);
  - `tools/a-type-encoder-research/README.md` (purpose, `bun install`, `bun test`, how to run each script);
  - `tools/a-type-encoder-research/src/fixtures.ts`.
- Test: `tools/a-type-encoder-research/test/fixtures.test.ts`.

**Interfaces:**
- Produces:
  - `type Cell = number | string | boolean | null`;
  - `interface FixtureSeries { variant: string; label: string; coordinates: Readonly<Record<string, number>>; columns: readonly string[]; rows: readonly (readonly Cell[])[]; internalCorrectnessOnly: boolean }`;
  - `interface Tolerance { quantity: string; plusMinus: number | null; unit: "dB" | "deg" | "percent"; appliesTo: string; status: "approved" | "provisional"; note: string }`;
  - `interface Fixture { curve: "C1"|"C2"|"C3"|"C4"|"C5"|"C6"; quantity: string; provenance: Readonly<Record<string, unknown>>; tolerances: readonly Tolerance[]; series: readonly FixtureSeries[]; notes: readonly string[] }`;
  - `loadFixture(path: string): Fixture`, which validates the parsed JSON with type guards and throws a descriptive `Error` naming the file and the field on any mismatch;
  - `column(series: FixtureSeries, name: string): readonly Cell[]`, which throws if the column is absent;
  - `FIXTURE_DIR`, the absolute path of `tests/fixtures/a-type-encoder/reference`, resolved from the package location.

- [ ] **Step 1: Write the failing tests**
  - `loads all six vendored fixtures`: for each of C1-C6, `loadFixture` returns `curve` equal to the file name, and at least one series.
  - `keeps null cells`: in C6, for the first series, `column(s, <the raw t10 seconds column>)[0]` is `null`. Read the column name from the file's `columns`.
  - `rejects a malformed fixture`: a temp file with `tolerances` missing throws an error whose message contains `tolerances`.
  - `rejects an unknown column`: `column(s, "nope")` throws, with a message containing `nope`.
- [ ] **Step 2: Run `cd tools/a-type-encoder-research && bun install && bun test`**. Expected: FAIL (module not found).
- [ ] **Step 3: Implement `src/fixtures.ts`** using type guards only (no casts).
- [ ] **Step 4: Run `bun test && bun run typecheck`.** Expected: all pass, with 0 type errors.
- [ ] **Step 5: Commit and push.** Message: "Research tooling: package and reference fixture reader".

### Task 2: Card values for the analysis, with a verifier against audio-circuits

**Files:**
- Create: `docs/a-type-encoder/research/data/card-values.json`. It holds:
  - every part of the input stages, filter driver, the four band filters, the four compressors, the summation and the output stage that the write-up uses;
  - the refit's fitted values: `CAT22_FITTED_VALUES` and `CAT22_FITTED_FET` from audio-circuits `circuits/cat22/fitted-values.ts`;
  - the SPF321 model used there;
  - the output stage parts that carry both branches to pin 4: the addition stage (Q530, Q531, R535), pin 8 to pin 7, and the Output 2 amplifier (R540-R549, C540, C541, R541 the direct input).

  Each entry is `{ designator, value, unit, tolerance | null, evidenceClass, method, source }`, where `source` is an audio-circuits path. The top level records `auditCommit`, the audio-circuits commit it was read at (the current `feature/cat22` head).
- Create: `tools/a-type-encoder-research/src/card-values.ts` and `tools/a-type-encoder-research/scripts/verify-card-values.ts`.
- Test: `tools/a-type-encoder-research/test/card-values.test.ts`.

**Interfaces:**
- Produces:
  - `interface CardValue { designator: string; value: number; unit: "ohm" | "F" | "V" | "A/V^2" | "none"; tolerance: number | null; evidenceClass: "Documented" | "Derived" | "Simulated" | "Estimated"; method: "printed" | "derived" | "fitted" | "supplied"; source: string }`;
  - `loadCardValues(): ReadonlyMap<string, CardValue>`;
  - `cardValue(designator: string): number`, which throws if the designator is absent.

  Values are in SI units: "4.75K" becomes 4750, "2200pF" becomes 2.2e-9. The evidence class is always the upstream class. The refit's AOT and FET values stay **Estimated** (as `fitted-values.ts` records them), with `method: "fitted"`. There is no "Fitted" class.
- `scripts/verify-card-values.ts <audio-circuits-checkout>`:
  - refuses (exit 2, with the reason) unless `git -C <checkout> rev-parse HEAD` equals `auditCommit` and `git -C <checkout> status --porcelain -- circuits/cat22` is empty;
  - imports the audio-circuits sheet and fitted-value modules from that checkout;
  - compares every entry's value, unit, tolerance and evidence class;
  - prints one line per mismatch;
  - exits 1 on any mismatch or any designator it cannot find.

  Its run output is committed as `docs/a-type-encoder/research/data/card-values-verify.txt`, with the audio-circuits commit on the first line.

- [ ] **Step 1: Write the failing tests:**
  - `R482 is 4750 ohm and Estimated`;
  - `C180 is 1e-8 F with tolerance 0.02`;
  - `every band has Rn09 and Cn06` (with the values from the transcription's "What differs between bands" table: R109 11.0K, R209 11.3K, R309 8.87K, R409 9.53K; C106 and C206 2.2µF, C306 and C406 1.0µF);
  - `unknown designator throws`.
- [ ] **Step 2: Run `bun test`.** Expected: FAIL.
- [ ] **Step 3: Write `card-values.json`, `card-values.ts` and the verifier.** Add the verifier comparison as a pure function `compareValues(ours, theirs): string[]`, which returns mismatch lines, and a pure `checkRevision(head: string, dirty: string, auditCommit: string): string | null`, which returns the refusal reason. Tests:
  - `a changed value produces one mismatch line` (Review Focus 4);
  - `a changed tolerance or evidence class produces one mismatch line`;
  - `a fitted AOT value is Estimated with method fitted`;
  - `a HEAD other than auditCommit is refused`, and `local changes under circuits/cat22 are refused` (Review Focus 7).
- [ ] **Step 4: Run `bun test`, then `bun scripts/verify-card-values.ts /Users/orion/work/audio-circuits-work/cat22 > ../../docs/a-type-encoder/research/data/card-values-verify.txt`.** Expected: the tests pass, the verifier exits 0, and the file lists the number of entries checked with 0 mismatches.
- [ ] **Step 5: Commit and push.** Message: "Research: CAT22 card values for the analysis, verified against audio-circuits".

### Task 3: Filter maths and realisation (write-up: `filters.md`)

**Files:**
- Create:
  - `tools/a-type-encoder-research/src/analog.ts`, for complex transfer-function evaluation;
  - `tools/a-type-encoder-research/src/band-filters.ts`, which derives the transfer functions from card values;
  - `tools/a-type-encoder-research/src/realisation.ts`, the discrete realisation and its error against the analog response;
  - `tools/a-type-encoder-research/scripts/filters-report.ts`.
- Create: `docs/a-type-encoder/research/filters.md`.
- Test: `test/band-filters.test.ts` and `test/realisation.test.ts`.

**Interfaces:**
- Produces:
  - `type TransferFunction = { num: readonly number[]; den: readonly number[] }`, with coefficients in ascending powers of s;
  - `type Complex = { re: number; im: number }` and `response(tf, frequencyHz): Complex` in `src/analog.ts`;
  - `evaluate(tf, frequencyHz): { magnitudeDb: number; phaseDeg: number }`;
  - `inputLowPass(): TransferFunction` (R506-R512, C503-C506; the followers taken as ideal unity buffers, with that assumption stated);
  - `band1(): TransferFunction`, `band3(): TransferFunction`, `band4(): TransferFunction` (each a unity-gain Sallen-Key from its R and C values);
  - `band2(): TransferFunction` (the subtraction: input minus band 1 minus band 3, through the R280/R282/R287/R288 weights, with the derivation in `filters.md`);
  - `discretise(tf, sampleRateHz): { b: number[]; a: number[] }`, using the realisation `filters.md` chooses;
  - `realisationError(tf, sampleRateHz, frequenciesHz): { maxMagDb: number; maxPhaseDeg: number }`.

The realisation technique is the builder's call (spec §6). It must keep `maxPhaseDeg` under 1 deg and `maxMagDb` under 0.1 dB over 20 Hz-20 kHz at 44.1, 48 and 96 kHz. That is a third of C2's ±3 deg and a fifth of C1's ±0.5 dB, which leaves the rest of the budget to the other blocks. This budget split is a proposal, stated in `filters.md`. If it cannot be met without oversampling, report that and stop: latency is the operator's call (design record §6).

- [ ] **Step 1: Write the failing tests:**
  - `Sallen-Key low-pass with R1=R2=10k, C1=20n, C2=10n has f0 = 1/(2π·10k·√(2e-16)) and Q = 0.7071` (within 1e-9 relative);
  - `band1 magnitude at 20 Hz is within 0.01 dB of 0`;
  - `realisation error for band4 at 44.1 kHz stays under 1 deg and 0.1 dB from 20 Hz to 20 kHz` (Review Focus 5; checked on a log grid of 200 points);
  - the same at 48 and 96 kHz.
- [ ] **Step 2: Run `bun test`.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run `bun test`, then `bun scripts/filters-report.ts > ../../docs/a-type-encoder/research/data/filters-report.txt`.** The report gives each band's analog response and the realisation error tables. (The whole-path check against C1/C2 needs the compressors' low-level gain, so it runs in Task 9.) Expected: the tests pass and the report is written.
- [ ] **Step 5: Write `filters.md`:**
  - each block's circuit, with designators;
  - the derivation of its transfer function, and the assumptions (ideal followers, R502 at 22K Estimated);
  - the realisation and why it was chosen;
  - the error table from the report.
- [ ] **Step 6: Commit and push.** Message: "Research: band filter maths and realisation".

### Task 4: Detector, rectifier and integrator maths (write-up: `detector.md`)

**Files:**
- Create: `tools/a-type-encoder-research/src/detector.ts` and `tools/a-type-encoder-research/scripts/detector-report.ts`.
- Create: `docs/a-type-encoder/research/detector.md`.
- Test: `test/detector.test.ts`.

**Interfaces:**
- Produces:
  - `interface DetectorBand { band: 1|2|3|4; inputWeight: number; outputWeight: number; amplifierGain: number; attackSeconds: number; releaseSeconds: number; evidence: string }`;
  - `detectorBand(band): DetectorBand`.
  - The weights come from Rn26 (input) and Rn25 (output) into Cn07. The gain is the Qn07 shunt-feedback stage (Rn27, Rn28) into the Qn08 phase splitter (Rn31, Rn32), forming a full-wave rectifier through Dn02 and Dn03. The time constants come from the pre-integrator (Rn36, Rn37, Cn10, with Dn04 and Dn05) and the non-linear integrator (Rn40 with Dn06-Dn08, Cn06).
  - Diodes are modelled piecewise-linearly, with stated thresholds (Estimated).

`detector.md` states how the loop (the detector reads the compressor output through Rn25) is resolved at zero latency. The technique is the builder's call (spec §6); candidates are an instantaneous solve of the static loop equation per sample, or a one-sample feedback delay with its error bounded. Whichever is chosen, the doc gives its error bound against the continuous loop, as a figure from the script.

- [ ] **Step 1: Write the failing tests:**
  - `band 1 and band 3 integrator time constants differ by the Cn06 ratio` (C106/C306 = 2.2);
  - `input and output weights sum to 1 for each band` (they are a resistive mix, normalised);
  - `the loop-resolution error bound is finite and reported in dB` (the function returns a number, and throws on a non-convergent case).
- [ ] **Step 2: Run `bun test`.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run `bun test`, then `bun scripts/detector-report.ts > ../../docs/a-type-encoder/research/data/detector-report.txt`.** Expected: pass; the report lists the four `DetectorBand` records.
- [ ] **Step 5: Write `detector.md`.** Cover:
  - the circuit, with designators;
  - the maths;
  - the attack and release per band, with their evidence class (Derived from values plus the Estimated diode model);
  - the loop resolution and its bound;
  - that C6 later tests this block's composition. It is not fitted here.
- [ ] **Step 6: Commit and push.** Message: "Research: detector, rectifier and integrator maths".

### Task 5: The gain-stage sweep request to audio-circuits

**Files:**
- Create: `docs/a-type-encoder/research/gain-stage-sweep-request.md`.

There is no code and no test; the reviewer checks the request against spec §5b. The request states:
- **What.** For each band n = 1-4, the "gain element" vocabulary block (as in `docs/cat22/transcription.md`, "Vocabulary blocks"), with the refit's fitted AOT values and SPF321 model.
- **Bias and load contract.** The sweep runs inside the whole refit card (stock), so every bias network and load is the card's own:
  - the compressor input keeps its DC bias from the Qn00 reference network (the sine is AC-coupled through Cn00/Cn01 as drawn);
  - the output keeps its in-card load (the limiter, and Rn09 into the summing common line);
  - pin 4 is read at 1e12 ohm, as for C1-C6.

  Only band n's control line (tp75/48/29/11) is forced, by an ideal DC source, which opens that band's loop. The other bands run normally with no signal.
- **Baseline run.** First, an unforced run with no signal gives each band's zero-signal control-line operating point; the forced sweep starts there. This baseline is recorded in the fixture.
- **Stimulus.** A sine from an ideal source drives band n's compressor input node (the band filter output: tp78/51/32/14), with the band filter's output stage left connected.
- **Measured.** The AC RMS at the compressor output (test point 57/56/54/55), reported as gain in dB relative to the input; the attenuation reached; and the settling flag (C3's settling rule).
- **Grid (proposed; the operator approves it in audio-circuits):**
  - control voltage from the zero-signal operating point toward the voltage giving 30 dB attenuation, in 0.05 V steps. If 30 dB is unreachable before the FET gates leave their valid range (gate-channel forward bias, or a rail), the sweep stops there and the fixture records the maximum attenuation reached and the reason. The fit then covers only that range, and `gain-law.md` says so;
  - input level -60 to -10 dBV in 5 dB steps;
  - frequency per band: band 1 100 Hz, band 2 1 kHz, band 3 5 kHz, band 4 15 kHz, plus 1 kHz for every band.
- **Format.** The same provenance fields as C1-C6 (`provenance.{measurementCommit, writerCommit, schematic, method, modelInputs, validationClass, cardState, levelReference, runtime}`). `validationClass` is "fitting data (not an acceptance curve)". The fixture states the settling rule, the baseline operating points, the forced node, the stimulus node and its coupling, the measured node and the termination, so the fitted gain law stays tied to its conditions.
- **Who decides.** audio-circuits plans and runs it under its own rules; the operator approves its acceptance criteria there. acfx vendors it to `tests/fixtures/a-type-encoder/gain-stage/`.
- **Why.** The anti-goal; spec §5b.

- [ ] **Step 1: Write the request.**
- [ ] **Step 2: Commit and push.** Message: "Research: request the open-loop gain-stage sweep from audio-circuits".
- [ ] **Step 3: Hand-off.** The controller (not the implementer) reports to the operator that the audio-circuits sweep needs its own audio-circuits plan, and that Tasks 8-10 wait on it. Tasks 6 and 7 go on meanwhile.

### Task 6: Block diagram, summation, limiter, band-off rule (write-up: `block-model.md`, `README.md`)

**Files:**
- Create: `docs/a-type-encoder/research/README.md` and `docs/a-type-encoder/research/block-model.md`.

There are no scripts; the numbers it cites come from Tasks 2-4, plus the audio-circuits figures cited by path (for example, the lift at the summing node in `transcription-simulated.md`, "Card model").

- `block-model.md` covers:
  - **The diagram.** A Mermaid diagram with two branches that recombine only at the Output 2 amplifier (audio-circuits `circuits/cat22/sheet/summation-and-outputs.ts`):
    - **Correction branch:** pin 10 → input low-pass → filter driver (tp33) → band 1-4 filters → gain element → limiter → Rn09 → common line → the addition stage (Q530 follower, Q531, R535) → pin 8 → the record-mode link → pin 7 → the Output 2 amplifier's record input (C540, R542, R544).
    - **Direct branch:** tp33 → R541 → the Output 2 amplifier's sum node.
    - **Recombination:** the Output 2 amplifier → C541 → pin 4.
    - Each band's detector loop is drawn. Each block is labelled with its CAT22 vocabulary block and the acfx lab from design record §6. The loads each branch sees (the common line's load on the Rn09s; R541 and the record input's impedances at the sum) are stated, with their values.
    - The C2 taps are marked on the diagram: tp33 and pin 8 for `relDeg`, and pin 4 for `argNOverDDeg`, where D is pin 4 with every band off.
  - **The limiter** (Dn00, Dn01, Rn19, Cn04, Cn05). Its maths is a static clipper with a stated knee (Estimated diode model).
  - **The two sums.** The correction sum is at Q530's base: its weights come from Rn09 and the common-line load, and the summing-node rise when a band is off is kept. The output sum is in the Output 2 amplifier: its weights come from R541 against the record input path, derived from card values, with the derivation shown.
  - **The band-off rule.** Remove Rn09, and the band's compressor still runs. This is decision record operator decision 5, class Estimated.
  - **The studio trick.** The off rule applied to bands 1 and 2, labelled "Studio trick (estimated)" (operator decision 4).
- `README.md` indexes every file in `docs/a-type-encoder/research/` and states the audio-circuits commit everything cites (`auditCommit` from Task 2). It also states the §11 Milestone 1 exit criteria and where each is met. Fill in that section in Task 10.

- [ ] **Step 1: Write both files.**
- [ ] **Step 2: Check that every designator named appears in `card-values.json`.** Run `bun scripts/check-designators.ts ../../docs/a-type-encoder/research/block-model.md`, a small script added in this task. It exits 1 and lists any designator missing from the card values. It has a test, `test/check-designators.test.ts`: `a text naming R999 reports R999`.
- [ ] **Step 3: Commit and push.** Message: "Research: block diagram, summation, limiter and band-off rule".

### Task 7: Validation method and the C6 measurement (write-up: `validation-method.md`, `calibration.md`)

**Files:**
- Create: `tools/a-type-encoder-research/src/c6-measure.ts`.
- Create: `docs/a-type-encoder/research/validation-method.md` and `docs/a-type-encoder/research/calibration.md`.
- Test: `test/c6-measure.test.ts`.

**Interfaces:**
- Produces:
  - `perCycleEnvelope(samples: Float64Array, sampleRateHz: number, frequencyHz: number, stepSeconds: number): { times: Float64Array; rms: Float64Array }`. Times are cycle midpoints relative to the step.
    - Window boundaries are at exact times k·T (T = 1/frequencyHz), in continuous time. They need not fall on samples.
    - Each window is resampled to 64 points at phases (j + 0.5)·T/64, using 4-point cubic (Catmull-Rom) interpolation of the samples, and its RMS is taken over those 64 values. This keeps the reference's 64-points-per-cycle density while the acfx sample rate is free.
    - It throws if `stepSeconds` is not a multiple of T within 1e-9 s, or if any window needs samples outside the array.
  - `type CrossingStatus = "resolved" | "instantaneous" | "multiple" | "none"`.
  - `afterDriveTimes(env, frequencyHz): { t10: { seconds: number | null; status: CrossingStatus }; t90: { seconds: number | null; status: CrossingStatus } }`.
  - `validTime(times, which: "t10" | "t90", frequencyHz): { valid: true; seconds: number } | { valid: false; reason: string }`. This applies the partner rule, with `RESOLUTION_CYCLES = 3`.
  - `compareC6(fixtureCells, acfxTimes): { eligible: { away: number; back: number }; mismatches: string[]; excluded: { cell: string; reason: string }[]; errors: { cell: string; percent: number; cycles: number }[] }`.

  The definitions are copied from audio-circuits `tools/cat22-reference/{timing,c6-curve}.ts` at `auditCommit`. Read those files; do not reinvent them.

- [ ] **Step 1: Write the failing tests:**
  - `exponential envelope`: tau 10 ms at 1 kHz gives afterDrive t10 = tau·ln(1/0.9) and t90 = tau·ln(10), each within one cycle and `resolved`;
  - `overshoot gives multiple`;
  - `partner rule`: t10 at 2 cycles with t90 `none` is invalid, with a reason ending in "partner crossing not resolved and time under 3 cycles after the step";
  - `missing acfx result is a mismatch` (Review Focus 2): a non-null fixture cell with an acfx `none` appears in `mismatches` and is not in `errors`;
  - `null fixture cell is excluded, not a mismatch`;
  - `sub-cycle time reports cycles` (Review Focus 3): a fixture of 0.74 ms at 1 kHz against an acfx result of 0.80 ms gives `percent` ≈ 8.11 and `cycles` ≈ 0.06;
  - `step off a cycle boundary throws`;
  - `fractional cycles at 5 kHz and 48 kHz` (Review Focus 6). A 5 kHz sine whose amplitude follows an exponential (tau 5 ms) after a step at 2 s is rendered at 48 kHz (9.6 samples per cycle) and at 320 kHz (exactly 64 per cycle). The afterDrive t10 and t90 from the two renders agree within 1% and within 0.05 cycles, and the 320 kHz result is within one cycle of the analytic times.
- [ ] **Step 2: Run `bun test`.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run `bun test`.** Expected: PASS.
- [ ] **Step 5: Write `validation-method.md`.** For each of C1-C6 it gives:
  - the stimulus, taken from the fixture's `provenance.method`;
  - the configurations;
  - the measured quantity;
  - the approved tolerance (read from the fixture);
  - how acfx measures it at the **test level scale**.

  The test level scale is a proposal: full scale equals 1.0 V RMS at pin 10 (0 dBV), declared once and used by every test. The operator may override it. The file also covers:
  - the C6 rules above;
  - the missing-result rule;
  - the coverage reporting;
  - the §9.7 targets the curves do not cover (direct-path unity to floating-point precision; block-size independence, with block sizes 1, 32, 512 and 4096 compared bit-exact or within 1e-6 relative);
  - the fit-residual label;
  - the direct/correction-path relative phase: whether C2 covers what design record §4 asks for, with the reasoning, and a proposed tolerance if it does not.
- [ ] **Step 6: Write `calibration.md`.** It gives:
  - the U37 working relation from audio-circuits `docs/cat22/unresolved-card-model.md`: Dolby Level ≈ 300 mV RMS at pin 10 at 850 Hz, -10.46 dBV, with its classes;
  - the proposed plugin default that follows from it;
  - the proposal for the operator: approve the relation, or keep U37 open with the −18 dBFS RMS default labelled Estimated.
- [ ] **Step 7: Commit and push.** Message: "Research: validation method, C6 measurement and calibration proposal".

> **Gate.** Tasks 8-10 start only when the gain-stage sweep fixture exists in audio-circuits with operator-approved acceptance. If it does not, the controller stops after Task 7 and reports.

### Task 8: Vendor the gain-stage sweep

**Files:**
- Create: `tests/fixtures/a-type-encoder/gain-stage/` holding the sweep fixture(s) and README, copied byte for byte, plus `VENDORED.md`. Follow the pattern of `tests/fixtures/a-type-encoder/reference/VENDORED.md`: source commit, sha256 of each file, and the class "fitting data, not an acceptance curve".
- Modify: `tools/a-type-encoder-research/src/fixtures.ts`. Accept the sweep's curve id, or add `loadGainStageSweep(path)` if its format differs, with a test: `loads the vendored sweep`.

- [ ] **Step 1: Copy, then compute and record the sha256 values.**
- [ ] **Step 2: Write the loader test, then run `bun test`.** Expected: PASS.
- [ ] **Step 3: Commit and push.** Message: "Vendor the CAT22 gain-stage sweep (fitting data)".

### Task 9: Gain law and block-model plausibility (write-up: `gain-law.md`, `plausibility.md`)

**Files:**
- Create:
  - `tools/a-type-encoder-research/src/gain-law.ts`;
  - `tools/a-type-encoder-research/src/block-sim.ts`, a sample-by-sample block model built from Tasks 3, 4, 6 and this gain law (analysis only);
  - `tools/a-type-encoder-research/scripts/fit-gain-law.ts`;
  - `tools/a-type-encoder-research/scripts/plausibility.ts`.
- Create: `docs/a-type-encoder/research/gain-law.md`, `docs/a-type-encoder/research/plausibility.md` and `docs/a-type-encoder/research/data/gain-law-fit.json`.
- Test: `test/gain-law.test.ts` and `test/block-sim.test.ts`.

**Interfaces:**
- Produces:
  - `interface GainLaw { band: 1|2|3|4; r0Ohm: number; pinchOffV: number; residualDb: { max: number; rms: number } }`;
  - `gainDb(law, controlV, inputDbv, frequencyHz): number`;
  - `fitGainLaw(sweep, band): GainLaw`.
- **Default form.** The two shunt FETs act as voltage-controlled resistors, Rds = r0 / (1 − Vgs/Vp), clamped at pinch-off. They sit in the Rn06/Rn07/Rn08 divider, with the Rn11/Rn12 gate scaling and the make-up gain from Rn16/Rn17/Rn18 taken from the card values. Least squares runs on dB.
- If the max residual exceeds 0.5 dB, the implementer may use another form. It must be justified in `gain-law.md`, and the default form's residual must be reported too.
- `block-sim.ts` keeps the two branches of Task 6 separate until the Output 2 sum, and exposes the taps C2 needs:
  - `type Taps = { tp33: Float64Array; pin8: Float64Array; pin4: Float64Array }`;
  - `simulate(config: { bandsOn: readonly boolean[] }, input: Float64Array, sampleRateHz: number): Taps`, in the time domain, for C3, C4 and C6;
  - `smallSignal(config: { bandsOn: readonly boolean[] }, frequenciesHz: readonly number[]): { tp33: Complex[]; pin8: Complex[]; pin4: Complex[] }`, in the analog domain. It is linearised at the zero-signal bias (each band's control line at its baseline operating point from the sweep fixture) and is used for C1, C2 and C5, which are small-signal AC in the fixtures. `type Complex = { re: number; im: number }`, in `src/analog.ts`.
- **Per-curve methods** (each copied from the fixture's `quantity` and `provenance.method`):
  - **C1:** `smallSignal` pin4 over the fixture's 31 frequencies, for every C1 variant.
  - **C2:** `relDeg = arg(tp33 / pin8)` and `argNOverDDeg = arg(N / D)`, where N = T − D, T is pin4 for the variant and D is pin4 with every band off; then `nOverTDb`, unwrapped along the sweep as the fixture does.
  - **C5:** boost = |pin4 of the variant| − |pin4 of the direct path (all bands off)| in dB.
  - **C3 and C4:** settled `simulate` runs at the fixture's levels and frequencies, using C3's settling rule. Boost always uses a matched all-off run, computed even though only stock and studio trick are scored.
  - **C6:** `simulate` runs of the fixture's step sequences, measured with `perCycleEnvelope` at the render rate. The render rate is 48 kHz, and C6 is also run at exactly 64 samples per cycle; the report gives both.

- [ ] **Step 1: Write the failing tests:**
  - `fit recovers known parameters`: synthetic sweep data generated from `gainDb` with r0 = 2000 and Vp = -3 is fitted back within 1%;
  - `block-sim at low level is linear`: at -80 dBV and 1 kHz, `simulate`'s pin4 RMS matches `|smallSignal(...).pin4|` at 1 kHz within 0.05 dB;
  - `bands off leaves only the direct branch`: with every band off, pin8 is zero within 1e-12, and pin4 equals the direct branch through R541 and the Output 2 amplifier within 1e-9;
  - `C2 taps are separate`: with every band on, `smallSignal`'s tp33/pin8 phase at 1 kHz differs from the tp33/pin4 phase (the branches are not merged before the Output 2 sum);
  - `all-off baseline is generated`: the plausibility C3 routine for stock returns a boost computed from a matched all-off run, and throws if that run is missing.
- [ ] **Step 2: Run `bun test`.** Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run `bun test`, then `bun scripts/fit-gain-law.ts`, then `bun scripts/plausibility.ts`.**
  - The fit writes `gain-law-fit.json`.
  - Plausibility runs `block-sim` against the stimuli of C1-C6 (stock and studio trick) at 48 kHz. It writes `docs/a-type-encoder/research/data/plausibility-report.txt`, with the per-curve pass/fail against the approved tolerances and the worst error, measuring C6 with `c6-measure.ts`.
  - These are agreement checks, not fit residuals, because the fit used only the sweep. The report says so.
- [ ] **Step 5: Write `gain-law.md` and `plausibility.md`.** If any curve fails its tolerance, `plausibility.md` says by how much. It names the block responsible where the data shows it, and puts the hybrid fallback (spec §3) to the operator. It does not tune parameters against C1-C6 to make it pass.
- [ ] **Step 6: Commit and push.** Message: "Research: gain law from the gain-stage sweep and block-model plausibility".

### Task 10: Provenance table, open questions, operator proposals, Milestone 1 exit

**Files:**
- Create: `docs/a-type-encoder/research/provenance.md` and `docs/a-type-encoder/research/open-questions.md`.
- Modify: `docs/a-type-encoder/research/README.md` (the Milestone 1 exit section).

- `provenance.md` is one table row per DSP parameter: name, value, unit, designators, evidence class, how obtained (formula, card value, fit and the data it was fitted to), and the script that computes it. Generate it with `bun scripts/provenance-table.ts`, which reads card values, the Task 3 and 4 outputs and `gain-law-fit.json`, and writes the markdown table. Test: `every row has a non-empty evidence class and source`.
- `open-questions.md` lists DSP-side questions with ids A1, A2, …. Each gives what it blocks and what would close it, in the form of `docs/cat22/unresolved-card-model.md`. Circuit questions are cited by their audio-circuits ids (for example U37, U6).
- The README's Milestone 1 exit section takes each §11 criterion and its evidence. It also lists the operator proposals pending (spec §5):
  - the gain-law derivation;
  - calibration/U37;
  - any validation-class downgrade;
  - the relative-phase tolerance;
  - the test level scale;
  - the filter error budget split.

- [ ] **Step 1: Write the generator test, then run it.** Expected: FAIL.
- [ ] **Step 2: Implement the generator, run it, and write `open-questions.md` and the README section.**
- [ ] **Step 3: Run `bun test && bun run typecheck` and the designator check on every research markdown file.** Expected: all pass.
- [ ] **Step 4: Commit and push.** Message: "Research: provenance table, open questions and Milestone 1 exit".

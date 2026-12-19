# A-Type Encoder C++ Scoring Implementation Plan (plan B)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: **approved by the operator, 2026-12-16, with every recommendation** (the equivalence inputs as the recommended sample: 6 of C3's 71 levels and 1 of its 8 frequencies per band, about 12 MB; the tolerance method as recommended, the figure itself set by the operator after the floor is measured; every other open decision as recommended; P9 and P10 confirmed as written).

This is plan B of two. Plan A, `docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md`, builds the C++ lab and shows it equivalent to the TypeScript reference. **Task 1 here (the scoring rules) can run in parallel with plan A** once plan A's Task 4 (the JSON reader in `tests/CMakeLists.txt`) is in; it needs nothing of the lab. Tasks 2-6 need plan A complete, its equivalence test passing.

**Goal:** Score the adopted model's C++ lab against C1-C6 under the approved rules (validation-method.md, P9, P10, P11) in one parallel run within the design's 15-minute budget, measured before it runs; write the scores up; hand off.

**Architecture:** The rules are header-only C++ in `tools/a-type-encoder-scoring/`, unit-tested in `acfx_a_type_encoder_tests` (plan A's lab test executable, `-ffp-contract=off`; operator, 2026-12-16) on hand-built inputs with analytic answers. A host-only executable, `acfx_a_type_encoder_scoring`, built under the `test` preset and not registered with ctest (a 15-minute run would break the everyday test loop), holds the run list, a fixed `std::thread` pool scheduling the longest runs first, and the report writer. Each worker owns its encoder, prepared per run from rest against limiter tables built once per process (plan A, decision 4). Results are stored by index so the report does not depend on scheduling.

**Tech Stack:** C++20, CMake 4.5.1 and Ninja from Homebrew, nlohmann/json (host-only, from plan A's Task 4), doctest.

**Spec:** Design §3.3, §3.4 (the write-up and hand-off), §4, §6, with its Correction (b02c2eb). `docs/a-type-encoder/research/validation-method.md` and the decision table in `docs/a-type-encoder/research/README.md` (P9, P10, P11). The TypeScript scorer (`scripts/plausibility.ts`, `src/plausibility-*.ts`, `src/settled-run.ts`, `src/c3-measure.ts`, `src/c6-*.ts`) is read as a reference for the rules, not as their authority where it departs from an approved rule.


**Operator, 2026-12-16 (plan A, after Task 9).** The scoring run's gate is raised from 900 s to 1500 s (about 25 minutes) for this run; the detector is tuned only by bit-identical speed-ups, and the real-time reformulation follows plan B.

## Where the TypeScript scorer departs from the approved rules

- It scores C1, C2 and C5 on the analog `smallSignal`; P10 approved a rendered run at −80 dBV checked against −90 dBV within 0.01 dB. README.md's P10 row says the rule "has not yet been exercised on a rendered run".
- Its summary counts cells above the band limit as judged; P9 says such cells are reported, not judged, for C1-C5 (it prints the within-limit counts beside them).
- Its C3/C4 level is the 64-phase Catmull-Rom window, which under-reads a sine at 48 kHz (−0.18 dB at 9 kHz, −1.13 dB at 15 kHz); by the operator's ruling of 2026-12-16 the C++ scores use a band-limited measurement and print the Catmull-Rom figure beside each cell.

## Operator decisions for this plan

Settled and not reopened: the design and its Correction; the runner is a host-only executable in `tools/a-type-encoder-scoring/` (design §3.3 left "a test target or a small tool" to the plan; the first draft's recommendation stands unless the operator says otherwise); limiter tables built once per process (plan A, decision 4).

To confirm, each the approved rule applied as written:

1. **P10 for C1, C2 and C5.** A rendered run of the C++ encoder at 48 kHz at −80 dBV for each C1 grid frequency and configuration; after the C3/C4 settling rule holds, magnitude and phase by a single-bin DFT of output against input over the 20 whole cycles ending at the stop; accepted as small-signal only if the −90 dBV run's magnitude agrees within 0.01 dB, otherwise the pair moves down 10 dB (to −90 against −100), and a frequency that never agrees by −140 dBV is a mismatch with that reason. C2 reads tp33 and pin 8 from the same runs and D from the all-off run; C5 is derived from C1's runs. The report says the TypeScript baseline used `smallSignal`. **Recommended: confirm.**
2. **P9 in the report.** Each summary verdict and count applies P9 (cells above the band limit reported, not judged, for C1-C5), with validation-method.md's cut-offs from plan A's generated band limits (C1, C3, C4, C5: the input low-pass, 12.20 kHz at 48 kHz; C2 stock: the lowest of bands 1-4, 13.00 kHz; C2 studio trick: the lowest of bands 3 and 4, 13.67 kHz). Beside each, the count with every cell judged, labelled as the TypeScript baseline's convention, so the two reports compare. **Recommended: confirm.**

Open, each a recommendation for the operator to approve or change:

3. **Job count.** The machine is a Ryzen 3 3100, 4 cores and 8 threads, shared with another project. The speed-up is measured (plan A Task 9 measured it on the detector; Task 3 here measures it on whole runs) at 1, 2, 4, 6 and 8 jobs. **Recommended: the job count with the best measured throughput among 4, 6 and 8**, stated with the measurement; expect well under 1 speed-up per thread past 4 (simultaneous multithreading shares each core's floating-point units).
4. **C6's rates.** The TypeScript report scores C6 at 48 kHz and at 64 samples per cycle (64 kHz for 1 kHz, 320 kHz for 5 kHz). (a) Both, as the baseline; plan A generates tables for all three rates (its decision 6); (b) 48 kHz only. **Recommended: (a)**, subject to the benchmark gate.
5. **The benchmark's sampling and scheduling method.** (a) **Per class:** for each run class (P10 rendered pairs, C3 stock, C3 studio trick, C3 all off, C4 likewise, C6 at 48, 64 and 320 kHz), time a stratified sample (every 10th run of the class, across its frequencies and levels, at least 5 per class) on one thread; the class's cost is its sample's mean run time × its run count; the serial total is the sum; the projected wall time is the longest-first schedule of every run's estimated cost (the per-class mean, scaled by the run's own length) simulated over the job count, then divided by the measured per-thread efficiency at that count (Task 3, Step 1). (b) One systematic sample of the whole ordered list run in parallel, scaled by the run ratio (simple, but it mixes classes of very different cost and assumes a speed-up it has not measured). **Recommended: (a).** The run itself schedules longest first, by the same estimates.
6. **The report.** `docs/a-type-encoder/research/data/adopted-model-scores.txt`, with plausibility-report.txt's sections and line formats for C1-C6 (each check's summary, worst judged cell, failing cells, C3 by level, the C6 runs), its header naming the C++ commit, the generated headers' fingerprint and coefficient hash, the rates, the job count and the run time, its summaries per decision 2, and the loop-solve diagnostic (trials per sample, as the TypeScript report's section, to compare the two loop solves). **Recommended: this.**

Operator, 2026-12-16 (rulings on Task 1's findings, after its first commit ab0cfe8):

- **C3/C4 level, band-limited.** For scoring, the 64-phase Catmull-Rom cycle RMS is replaced by an exact band-limited measurement of the AC RMS from the 48 kHz samples. The Catmull-Rom window under-reads a sine at 48 kHz (measured on pure sines over 20 cycles: −0.0026 dB at 3 kHz, −0.019 dB at 5 kHz, −0.12 dB at 7.96 kHz, −0.18 dB at 9 kHz, −0.28 dB at 10.0 kHz, −0.63 dB at 12.6 kHz, −1.13 dB at 15 kHz, −2.56 dB at 20 kHz). Technique (`band-limited-rms.h`): a least-squares fit of a constant and every harmonic of the known frequency strictly below Nyquist over the samples in the 20 whole cycles ending at the stop, the AC RMS being √(Σ (a_k² + b_k²)/2); exact for a band-limited periodic signal whatever the window's alignment to the sample grid (pure sines 20 Hz-20 kHz read within 1e-11 dB). It measures both windows of the settling test and the level (both confirmed by the operator, 2026-12-16, after the Task 1 review); content not at a harmonic of the test frequency, such as a leftover transient, is left out of the settling comparison as it is of the level. Each C3/C4 cell also carries the Catmull-Rom figure for the same 20 cycles, printed beside it in the report, so the change against the TypeScript baseline is visible. C6 keeps its own rule (the per-cycle Catmull-Rom envelope and settling windows): at 5 kHz and 48 kHz each cycle under-reads by 0.210% to 0.229% (a 5-cycle pattern), which the afterDrive progress ratio scales out apart from that 0.019% ripple, so long as the harmonic content is fixed (the under-read depends on it: where compression changes the distortion between the step and the stop the factor is not common, an effect of order 1e-3 of the level or less, e.g. about 1.2e-3 for a 10% third harmonic at 5 kHz appearing or vanishing); at 1 kHz, 48 kHz and at 64 samples per cycle, under 4e-6. Reported, not changed.
- **C1 small-signal measurement.** Amplitude and phase by a least-squares sine fit with a constant at the known frequency over the 20 whole cycles ending at the stop (`small-signal.h`); exact on pure sines (1e-9 relative, 1e-7 deg), and equal to the single-bin DFT when 20 cycles are a whole number of samples.
- **An unsettled small-signal run** is a mismatch with its reason stated, as C6 treats an unsettled run; the level rule goes no lower.
- **The plan's `cycleRms` test** asked for A/√2 within 1e-4 at 5 kHz and 48 kHz, which the Catmull-Rom window cannot meet (it reads −0.22% there). Corrected below: within 1e-4 at 1 kHz, 48 kHz and at 5 kHz, 320 kHz, and at 5 kHz, 48 kHz equal to the Catmull-Rom interpolant's own RMS.

Operator, 2026-12-16 (after the review of 92a103b and Task 3):

- **C1 and C3 headline, agreement-only verdict.** The C1 magnitude and C3 gain summaries keep the current count over every series (comparable with the TypeScript baseline) and add beside it an agreement-only count over the stock and studio-trick cells, leaving out the internal-correctness-only (direct-path) series per validation-method.md. The agreement-only count, under P9, is the verdict.
- **Provenance.** The runner takes git HEAD and the dirty state (core/, CMakeLists.txt, tools/a-type-encoder-scoring/, the fixtures) and opens its output before the pool starts; the build stamps the same, and the runner refuses to run if they differ. The report's header states WARM (warmStartLaterTrials = true) and the solver tolerances.

## Global Constraints

As plan A's Global Constraints (place, toolchain PATH `export PATH=/home/linuxbrew/.linuxbrew/bin:$HOME/.bun/bin:$PATH`, the memory rule with its background `free` loop, the commands, the C++ rules, the process rules), and:

- Rule headers are ≤ 500 lines each and include nothing from the lab; the runner includes the lab.
- `-ffp-contract=off` on `acfx_a_type_encoder_scoring` (plan A, decision 3).
- The runner's flags are required where they apply; a missing flag is an error naming it. Any `EncoderStatus` failure stops the run with an error naming the run and the failure.
- No long run (the benchmark, the scored run) starts while a build, the full test suite or another long run is going.

## Review Focus

1. **Every rule as approved**: each criterion's tolerance, coverage, missing-result rule, settling rule (20-cycle windows, 0.2%, stops 0.5/1/2/4 s with at least 40 cycles), C6's timing (perCycleEnvelope with 64 Catmull-Rom phases, afterDrive, the partner rule, the 3-cycle span), P9, P10, unit-tested on hand-built inputs with analytic answers.
2. **The report is independent of scheduling**: identical at 1 job and at the chosen count on a sample.
3. **The gate**: the per-class projection and measured speed-up, before the scored run.
4. **Figures** in the write-up checked by script against committed reports.
5. **Nothing tuned.**

---

### Task 1: The scoring rules

Can start once plan A's Task 4 is in.

**Files:**
- Create, under `tools/a-type-encoder-scoring/` (each ≤ 500 lines): `cell-checks.h` (`CellCheck`, `CurveCheck`, `CheckSummary`, `summarise`, `wrapDegrees`, `passes`; plausibility-check.ts), `settling.h` (`cycleRms`, `windowRms`, `settledWindows`, `cycleBoundaryAtOrBefore`, the stops; settled-run.ts), `small-signal.h` (the sine fit over the 20 whole cycles ending at the stop, decision 1's level rule; operator, 2026-12-16), `band-limited-rms.h` (the band-limited C3/C4 level; operator, 2026-12-16), `c6-timing.h` (`perCycleEnvelope`, `classifyCrossing`, `afterDriveTimes`, `validTime`, `compareC6`, the missing-result and exclusion rules; c6-measure.ts, c6-fixture.ts), `fixtures.h` (C1-C6 through the JSON reader, refusing an unknown format or a missing column, as fixtures.ts), `band-limit-rule.h` (P9 per decision 2).
- Create: `tests/core/a-type-encoder-scoring-rules-test.cpp`, `tests/core/a-type-encoder-scoring-c6-test.cpp`, `tests/core/a-type-encoder-scoring-measurement-test.cpp`.
- Modify: `tests/a-type-encoder-tests.cmake` (the two sources, in `acfx_a_type_encoder_tests`; operator, 2026-12-16; `tools/` on the include path if plan A did not add it; `ACFX_A_TYPE_ENCODER_REFERENCE_DIR` (defined by plan A Task 4) for the vendored C1-C6 fixtures).

- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder scoring")`), each against an analytic answer:
  - `wrapDegrees`: −180 → 180; 540 → 180; −190 → 170;
  - `summarise`: a hand-built check's judged, passed, failed, worst (a missing value counts as worst) and the within-limit counts;
  - `cycleRms` (the Catmull-Rom window, kept for the baseline comparison and C6) of a sine of amplitude A equals A/√2 within 1e-4 relative at 1 kHz, 48 kHz and at 5 kHz, 320 kHz; at 5 kHz, 48 kHz (9.6 samples per cycle) it equals the Catmull-Rom interpolant's own RMS, about 0.22% under A/√2 (operator, 2026-12-16); of a constant, 0;
  - the band-limited level: pure sines at every C1 grid frequency, 20 Hz-20 kHz at 48 kHz, within 1e-4 dB; sines with every harmonic below Nyquist against √(Σ A_k²/2) (operator, 2026-12-16);
  - stop selection: at 40 Hz the first stop tried is 1 s (0.5 s holds 20 cycles, under 40); a signal whose envelope settles at 1.5 s is reported settled at 2 s;
  - the sine fit: magnitude and phase of a known sinusoid within 1e-9 relative and 1e-7 deg, and equal to the single-bin DFT when 20 cycles are a whole number of samples (operator, 2026-12-16); the level rule: a signal whose gain differs by 0.02 dB between −80 and −90 dBV moves to −90 against −100; one never within 0.01 dB by −140 dBV is a mismatch with that reason; an unsettled run is a mismatch with its reason (operator, 2026-12-16);
  - P9: a 15.9 kHz C2 stock cell is above 13.00 kHz and reported, not judged; a C1 cell at 12.6 kHz likewise against 12.20 kHz (the cut-offs from plan A's generated limits, asserted equal to validation-method.md's table to 0.01 kHz);
  - C6 (validation-method.md's own cases): an exponential envelope (τ 5 ms) after a step gives t10 and t90 within one cycle of τ·ln(1/0.9) and τ·ln 10; `instantaneous`, `multiple` and `none` on hand-built envelopes; the partner rule's reason text; a sub-cycle cell (acfx 0.80 ms against the fixture's 0.74 ms: +8.11% and +0.06 cycles, computed in the test as (0.80 − 0.74)/0.74 and (0.80 − 0.74) ms × 1 kHz); an unsettled run with resolved crossings is a mismatch; a null fixture cell is excluded with its reason; a missing run throws;
  - the vendored C6 reads 18 eligible cells (10 away, 8 back) of 64, with ±10%.
- [ ] **Step 2:** Implement; build (memory rule); run `./build/test/tests/acfx_a_type_encoder_tests -ts="a-type-encoder scoring"`; portability.
- [ ] **Step 3: Commit and push.** "Tools: the C1-C6 scoring rules in C++".

### Task 2: The run list and the runner

Needs plan A complete.

**Files:**
- Create: `tools/a-type-encoder-scoring/run-list.h` (every run the six criteria need: P10's rendered pairs, C3, C4, C6 at each rate in decision 4; each with its class, configuration, frequency, level or step, rate and estimated length in samples), `tools/a-type-encoder-scoring/run-pool.h` (a fixed pool of `std::thread`; the runs sorted by estimated cost, longest first, ties by list index; an atomic next index into that order; results stored by list index), `tools/a-type-encoder-scoring/report-writer.h`, `tools/a-type-encoder-scoring/scoring-runner.cpp`, `tests/core/a-type-encoder-scoring-runner-test.cpp`.
- Modify: `CMakeLists.txt` (target `acfx_a_type_encoder_scoring` inside `if(ACFX_BUILD_TESTS)`, beside the lab harnesses, linking acfx_core and nlohmann_json, `tools/` on its include path, `-ffp-contract=off`; not added to ctest; the binary at `build/test/acfx_a_type_encoder_scoring`); `tests/a-type-encoder-tests.cmake` (the runner test, in `acfx_a_type_encoder_tests`; operator, 2026-12-16).

**Interfaces:** `acfx_a_type_encoder_scoring --jobs N --output <path>`; `--benchmark` (decision 5; prints the per-class table and the projection); `--sample K` (every K-th run only, for the determinism check). Each worker builds nothing shared: it reads the process's one `LimiterTables` (built before the pool starts, its build time printed) and owns its `Encoder`, prepared per run from rest (the `prepare()` time is counted in each run's time), keeping only the taps its criterion reads.
- [ ] **Step 1: Failing test** (`TEST_SUITE("a-type-encoder scoring runner")`): the run list holds exactly the runs the fixtures need (counts per criterion computed in the test from the fixture files: C3 stock, studio trick and all off, each 8 frequencies × 71 levels; every C3 boost has its matched all-off run; C4's and C6's from their fixtures; P10's pairs from C1's grid); the longest-first order is a permutation of the list, non-increasing in estimated cost.
- [ ] **Step 2:** Implement; build (`free -h` first).
- [ ] **Step 3: Determinism.** `--sample 50 --jobs 1` and `--sample 50 --jobs 6` to two scratch files; `cmp` them apart from the run-time line. Expected: identical.
- [ ] **Step 4: Commit and push.** "Tools: the C1-C6 run list and parallel runner, longest runs first".

### Task 3: The benchmark gate

- [ ] **Step 1: Speed-up.** With nothing else running (`free -h`; `uptime` shows the other project's load, recorded): one fixed set of 16 C3 stock runs at 1, 2, 4, 6 and 8 jobs; per-thread efficiency at each count = (1-job time × jobs)/(16 × wall time per run) as measured.
- [ ] **Step 2:** `acfx_a_type_encoder_scoring --benchmark --jobs <decision 3>` (detached). It prints per class: run count, sample size, mean and maximum run time, the class's serial total; the limiter-table build time; the simulated longest-first wall time over the job count, corrected by Step 1's efficiency.
- [ ] **Step 3: The gate.** If the projection is over 900 s, stop: report the table and the cause to the operator; nothing long runs until the operator decides. Otherwise report it and continue.
- [ ] **Step 4:** Nothing to commit unless the benchmark code changed (then commit and push it, the output in the body). The output is kept for the hand-off report.

### Task 4: The scored run and its report

No code.

- [ ] **Step 1:** Confirm the gate passed and no `core/`, `tools/a-type-encoder-scoring/` or generated-header change is pending. `free -h`.
- [ ] **Step 2:** `nohup ./build/test/acfx_a_type_encoder_scoring --jobs <decision 3> --output docs/a-type-encoder/research/data/adopted-model-scores.txt > <scratchpad>/scoring.log 2>&1 &`; watch with bounded waits. Expected: within the projection. Past 1.5 × the projection, report the elapsed time and progress to the operator rather than letting it run on unattended.
- [ ] **Step 3: Check** by script: the header names the C++ commit, the fingerprint and coefficient hash; every C1-C6 fixture cell appears exactly once (counts per criterion against the fixtures); every summary follows decision 2.
- [ ] **Step 4: Commit and push** the report. "Research: the adopted model's C1-C6 scores from the C++ lab".

### Task 5: The write-up

**Files:** Modify `docs/a-type-encoder/research/detector.md` and `block-model.md` (each names the adopted detector, `gain-corrected-exponential-all-with-elements`, as the working model, with design §2's known limits, pointing to the design and the C++ lab); `README.md` (the data table gains `adopted-model-scores.txt`; the Milestone 1 exceptions' figures, recorded by plan A's Task 1, updated to the C++ scores); `plausibility.md` (a section pointing to the C++ scores: what was scored, the summary per criterion as the report gives it, and that the TypeScript block model's scores stay as the historical baseline, with the two departures listed above).

- [ ] **Step 1:** Write the additions. Every figure quoted from a committed report; no conclusion beyond the approved rules.
- [ ] **Step 2:** Check every figure in the changed text (new and existing) against the committed reports with a scratch script (each figure located by pattern; output pasted in the commit body). Expected: all match.
- [ ] **Step 3: Commit and push.** "Research: the write-up names the adopted model and points to its C++ scores".

### Task 6: Hand-off

- [ ] **Step 1:** The controller reports to the operator: plan A's equivalence evidence and allocation result (by reference); the scores per criterion beside the TypeScript block model's and beside design §4's expectations; the run time against the benchmark's projection and the measured speed-up; the commits; anything a task stopped on. What Milestone 2's fidelity work targets is the operator's call.

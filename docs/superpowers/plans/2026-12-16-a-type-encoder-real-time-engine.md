# A-Type Encoder Real-Time Engine Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: **approved by the operator, 2026-12-16.**

**Goal:** Build a real-time encoder engine (R6x) in `core/labs/a-type-encoder/`, beside the exact lab, which stays
unchanged as its reference. The engine must:
- reproduce the lab within design decision 2's bound on every run of a comparison set at 44.1, 48, 96 and 192 kHz;
- leave every C1–C6 verdict unchanged;
- meet decision 1's cost targets and decision 6's block budget;
- allocate nothing.

**Architecture:**
- **Strings as tables.** Each diode string is a one-port law, tabulated once per process with cubic Hermite
  interpolation. The range comes from the supply rails; beyond it the lab's exact `seriesCurrent` is evaluated and
  counted.
- **One reduced Newton solve per band-sample.** The unknowns are the six node voltages, with the loop's line joined in
  as an unknown. Junction voltages are kept as state and limited per junction (pnjlim). Each iteration is a 6×6 solve
  in a fixed pivot order. A trust region on the line halves its step on each reversal. The tolerance is 1e-7 V and the
  cap is 100 iterations; reaching the cap is a decision-7 failure.
- **Everything else is shared with the lab:** the filters, the summing networks, the gain stage and the limiter
  tables.
- **New rates** come from plan A's generator: 44.1, 96 and 192 kHz tables, used by both the lab and the engine.

**Tech Stack:** as plan A. C++20 test and tool targets; the lab headers compile as C++17; CMake, doctest and the
allocation sentinel; the TypeScript generator on Bun.

**Spec:** `docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md`, approved 2026-12-16. This
plan implements all of it. Prototype input: the feasibility investigation's scratch files,
`/tmp/claude-1000/s/999805154660/scratchpad/realtime/` (`r6x.h`, `enc.cpp`, `bench.h`, `ranges.cpp`). They are a
starting point, not a specification. Task 0 copies them somewhere durable, because the scratch area may be cleared.

## Global Constraints

- The CLAUDE.md commandments apply.
  - **No AI attribution in commits.** Commit and push per task. Pull and rebase before committing. Add files by
    explicit path. No hooks.
  - Never touch the untracked `.design-cache.before-producer-key.json` or `warm.out`.
- **The exact lab is unchanged.**
  - The lab's existing headers do not change. The one exception is Task 1, which adds rates through its generated
    headers and `prepare()`'s rate lookup.
  - The lab's bit-identity, equivalence, floor and allocation tests stay green throughout.
- **Real time.** No allocation, locks or throws on the per-sample path. Tables are built outside it.
- **No fallbacks or silent extrapolation.**
  - The out-of-range exact evaluation is a documented, tested, counted part of the method (decision 5).
  - There is no second solver method. Reaching the cap is a failure under decision 7: recorded by value, quiet NaN on
    every output, nothing more solved.
- **Independent expectations** in every unit test. No acceptance criterion is authored by the implementer of the thing
  it tests; the figures in this plan come from the design.
- **Runs.** Target about 15 minutes or less. Benchmark first. Check `free -h`, the load and `pgrep -a cc1plus` before
  heavy work. Stop and report if a run would take long.
- Files ≤ 500 lines, each with a header comment (models, omits, reference), descriptive names.
- **Toolchain:** cmake and ninja from `/home/linuxbrew/.linuxbrew/bin`, Bun from `~/.bun/bin`; build with `-j4`.
- **Known baseline failures:** the templated float golden, AR2+AR3 and FR-046a/b. Only these three may fail.

## Review Focus

1. **Same equations as the lab.**
   - The engine's rows are the lab's rows, reduced by substitution, not re-derived.
   - Its Jacobian matches finite differences.
   - Its fixed pivot order is conditioned over the stress set.
2. **Tables.**
   - The range derivation from the rails.
   - Interpolation error ≤ 1% of the fidelity bound, measured.
   - The out-of-range path is exact and counted.
3. **Fidelity and scores.**
   - Decision 2's bound applied to every sample of every run.
   - Verdict equality with the lab's scored report, cell by cell.
4. **Robustness.** Every stress run is ok, and the iteration histogram is reported.
5. **Real time.** Measured, not projected, at all four rates; the worst 32-sample block; the guaranteed worst sample.
6. **Decision 7 and allocation.**

---

### Task 0: Baseline and durable prototypes

- [ ] Build both lab test executables and run `ctest --preset test -j 4`. Record the counts; only the three known
  failures may fail.
- [ ] Copy the scratch prototypes listed in the Spec line into `tools/a-type-encoder-research/prototypes/real-time/`.
  - Add a README saying they are an investigation's prototypes (2026-12-16), not built and not maintained, and the
    input to this plan.
  - Commit: "Research: the real-time feasibility prototypes, kept as input to the engine plan". If they no longer
    exist, say so and continue from the design.

### Task 1: Tables at 44.1, 96 and 192 kHz

**Files:**
- `tools/a-type-encoder-research/scripts/cpp-reference-*.ts`
- `core/labs/a-type-encoder/a-type-encoder-{filter,summing}-tables.h`, regenerated
- `prepare()`'s rate lookup in the lab, and a test

- [ ] **Benchmark first.** The filter coefficients come from the tool's optimiser and its git-ignored cache (plan A Architecture), so a new rate may need optimiser runs. Time one new rate's generation (or estimate it from the optimiser's per-rate cost) before generating all three; if the three would take more than about 15 minutes, stop and report the estimate and the options to the operator.
- [ ] Extend the generator's rate list to 44100, 48000, 64000, 96000, 192000 and 320000 Hz, with the same stamps.
  - `--check` passes.
  - `modelFingerprint()` is unchanged (077f13213db8e0f0).
  - The coefficients at 48, 64 and 320 kHz are bit-identical to before. A test compares the old hash per rate, or the
    commit shows the diff confined to the new rates.
- [ ] **Test:**
  - The lab prepares at every rate, with every band set the lab supports.
  - The 44.1 kHz refusal tests change to accepting it; the refusal test moves to an unsupported rate such as 32 kHz.
  - At each new rate the lab runs a −30 dBV 1 kHz sine for 0.5 s through the stock encoder, with every output finite
    and status ok.
  - Each new rate's input low-pass and band filters have a DC gain equal to the 48 kHz one within 1e-9 relative
    (bilinear and matched realisations keep DC).
- [ ] Commit: "Lab: generated tables at 44.1, 96 and 192 kHz".

**Amendment (operator, 2026-12-16).** The DC-gain expectation above was the controller's error. The band filters
are optimiser-fitted realisations that do not keep DC: band 2's DC gain is 1.0059 at 48 kHz and 1.0174 at 192 kHz.
Generating the six rates in one header also broke the generator's 500-line check. The operator decided:
1. **Filter check, replacing the DC test.**
   - At each new rate, compare each filter (the input low-pass and bands 1–4) with its analog response from 10 Hz to
     that rate's fit upper limit, as the optimiser and filters.md define it. Report magnitude in dB and phase in
     degrees.
   - The bound is the worst error the existing 48, 64 and 320 kHz tables achieve over their own fit bands, computed
     and printed per filter.
   - Each new rate must be within that bound. Print every figure. If a new rate exceeds it, stop and report.
   - DC is ignored, as at 48 kHz.
2. **Split.** One generated filter header and one summing header per rate, named by rate (for example
   `a-type-encoder-filter-tables-48000.h`), plus a small index header that keeps `kFilterTables`, `kSummingTables` and
   the lab's lookup. The generator's 500-line check stays.
3. **Re-stamp.**
   - Regenerate the fixture's stamps and its README, and confirm the diff is stamps only (stated in the commit body).
   - `adopted-model-scores.txt` keeps citing its old hash, as history.
   - Show the 48, 64 and 320 kHz coefficients unchanged, by per-rate hash or diff.

**Amendment (operator, 2026-12-16, after the filter check ran).** Band 1 at 44.1 kHz exceeds the magnitude bound:
0.1484 dB and 0.872° over its fit band (fit top 17 kHz), against 0.0541 dB and 1.153°. The operator accepted it as a
known limit of the 44.1 kHz realisation, the tool's best design at that rate.
- It is recorded in the lab README's known limits.
- The generator's check pins the exception's exact figures and refuses if they change beyond rounding (±1e-4 dB,
  ±1e-3°).
- Every other filter at every new rate keeps the bound.
- The types headers (one per kind, holding the structs and the sizes over every rate) are approved alongside the
  per-rate and index headers.

### Task 2: The string tables

**Files:**
- `core/labs/a-type-encoder/string-tables.h`
- `tests/core/a-type-encoder-string-tables-test.cpp`

- [ ] **Range.** Derive each string's terminal-voltage range from the supply rails in `card-values.json`, via the
  generated card parameters. Write the derivation in the header comment: the extreme voltages each string's terminals
  can reach, with a margin.
  - The test asserts the range covers the investigation's measured extremes, including the attack string's 23.3 V, and
    the rails' bound.
- [ ] **Tables.** For each of the pre-, attack and release strings, build current and derivative at a uniform spacing,
  using the lab's exact `seriesCurrent`, with cubic Hermite interpolation.
  - Choose the spacing so that the measured interpolation error is ≤ 1% of the decision-2 bound's effect. Use relative
    current error ≤ 1e-6 everywhere in range unless a tighter figure is needed; report the measured error.
  - Report the size.
  - Build once per process (`StringTables`, like `LimiterTables`) and share it read-only.
- [ ] **Out of range.** Beyond the range, evaluate the exact `seriesCurrent` and increment a counter that the caller
  can read.
- [ ] **Tests:**
  - Table against `seriesCurrent` at every node and at midpoints, on a dense random sample, with the maximum relative
    error reported and asserted ≤ the chosen bound.
  - The derivative against a finite difference of `seriesCurrent`.
  - Out-of-range inputs on both sides give `seriesCurrent` exactly and increment the counter.
  - NaN input is recorded as a failure: NaN out and counted, with no throw.
- [ ] Commit: "Lab: the detector strings as tables, exact beyond the rails".

**Amendment (operator, 2026-12-16).** The generated card parameters do not carry the card's supply rail (`rail_18v`,
18 V), and the Global Constraints keep the lab's existing headers unchanged. So the rail comes from `card-values.json`
directly:
- `string-tables.h` declares the supply span, citing `rail_18v`.
- A test reads `card-values.json` and asserts that the span equals `rail_18v` and that it is the highest rail.
- The range is ±(2·V_S + 4 V) = ±40 V for all three strings. The derivation and the measured extremes are in the
  header comment.
- Beyond the range the exact law is evaluated, counted in each caller's own stats (never in the shared tables).
- The current bound is 1e-6 relative, with an absolute floor below the 1N914's saturation current: 1e-6 × 4.352e-9 A.

**Amendment (operator, 2026-12-16, after Task 7's re-gate): two resolutions.**
- The fine table stays at 5 mV over ±40 V.
- A coarse table on each side runs from ±40 V out to ±700 V (`kStringOuterRangeVolts`). It covers the stress set's
  out-of-range string voltages, which reached 653 V (measured).
- The coarse spacing is chosen so that the measured interpolation error stays within this task's target (1e-6
  relative, with the stated absolute floor). Beyond ±700 V the exact law still runs and is counted.
- Tests: the accuracy tests extended to the coarse regions (every node, every midpoint and a dense sample on each
  side), and to the seam at ±40 V (points from 1e-9 V to 1 V on both sides of it). Also the slope in the coarse
  regions, and the counting moved out to ±700 V, with nothing counted inside the coarse regions.
- **Result.** The outer spacing is 0.5 V (`kStringOuterStepVolts`), measured against spacings from 20 mV to 20 V. The
  current error first reaches the 1e-6 target at 20 V spacing.

| Region | Nodes | Current error (worst of nodes, midpoints, sample) | Slope error |
|---|---|---|---|
| Fine, ±40 V at 5 mV | 16001 per string | pre 3.4e-8, attack 5.3e-7, release 5.3e-7 | ≤ 8.6e-6 |
| Coarse, 40–700 V per side at 0.5 V | 1321 per side per string | pre 1.2e-12, attack 1.1e-12, release 5.3e-13 | ≤ 4.8e-7 |
| Seam at ±40 V | — | ≤ 4.9e-13 | — |

  All three strings together take 894,864 bytes, up from 768,048.

### Task 3: The reduced system (R6x)

**Files:**
- `core/labs/a-type-encoder/realtime-detector-system.h`
- `realtime-detector-newton.h`
- tests

- [ ] **Rows.** The lab's detector rows, reduced by substituting each string's tabulated law for its junction rows,
  with the line as a joint unknown carrying the loop's consistency equation. A comment cites each lab row it comes
  from. The junction voltages (d1, d2, vbe and the string internals, as R6x keeps them) are state, limited one by one
  by the lab's `limitJunctionStep`.
- [ ] **The 6×6 solve** in a fixed pivot order, with no allocation.
- [ ] **The trust region on the line:** the allowed step halves whenever the step reverses. Precisely (review,
  2026-12-16): on a reversal larger than 1 mV the allowed line step becomes ½·|proposed step|; otherwise the allowance
  doubles; a step over the allowance is scaled whole to it. Convergence: no step limited, and every |Δ| < 1e-7 V. The
  cap is 100 iterations.
  - (Review, 2026-12-16) The tolerance is pinned by a test: the reduced rows at every converged sample of a loud burst
    per band are within the lab's own KCL limits (`checkSolution`'s kclLimitA); a 1e-5 V tolerance fails it. Rows,
    Jacobian and junction residuals are checked finite before each solve: a non-finite entry is nonFiniteIterate.
- [ ] **Tests:**
  - The Jacobian against central finite differences, at rest, at a forward-biased point (≈0.45–0.5 V junctions) and at
    a loud-transient state, relative ≤ 1e-6.
  - The fixed pivot order's growth factor and condition estimate over every state of the stress set (Task 6),
    reported. Here, over the states of a +9.5 dBV 15 kHz burst per band, with the condition bounded and no pivot below
    1e-12 of its row scale.
  - The trust region halves on a constructed reversal.
  - The cap: a constructed non-converging case (cap set to 2) records the failure by value.
  - The rest: the reduced system started at the lab's rest reproduces it within 1e-9 V.
- [ ] Commit: "Lab: the reduced real-time detector system".

### Task 4: The real-time band compressor

**Files:**
- `core/labs/a-type-encoder/realtime-band-compressor.h`
- tests

- [ ] **`step(x)`:** one joint solve per sample (the loop's line inside the Newton system), using the lab's
  `GainStage` and `LimiterTables`. Decision 7 at the compressor level, as the lab's compressor does it. Stats: the
  iteration count per sample (histogram), the number of limited iterations, and the number of out-of-table
  evaluations.
- [ ] **Tests:**
  - Silence holds the control line at its baseline.
  - The closed-form linear-detector fixed point through a test seam, as the lab's compressor test does.
  - Re-prepare and decision 7, as the lab's tests do.
  - Per band, against the lab's compressor on the 24 fixture bursts: max|Δy| ≤ 8.7e-4 × peak(y_lab), with ε reported.
    The investigation measured about 1e-10.
- [ ] Commit: "Lab: the real-time band compressor (one joint solve per sample)".

### Task 5: The real-time encoder

**Files:**
- `core/labs/a-type-encoder/realtime-encoder.h`
- tests

- [ ] The lab's encoder structure, with the real-time compressors in place of the lab's. The filters and summing
  networks are the lab's own code, reused, not copied.
  - `processSample` and block `process` of any length; mismatched spans are refused as the lab refuses them.
  - `prepare()` at 44.1, 48, 64, 96, 192 and 320 kHz.
- [ ] **Tests:**
  - Block `process` equals `processSample`, bit for bit.
  - Every band set and rate prepares.
  - Decision 7 at the encoder level.
  - Against the lab on the fixture step: decision 2's bound.
- [ ] Commit: "Lab: the real-time encoder".

### Task 6: The comparison and stress sets; fidelity

**Files:**
- `tests/support/a-type-encoder-comparison-set.h`
- `tests/core/a-type-encoder-realtime-fidelity-test.cpp`

Some cases may be skipped by default if long; the default run stays under about 2 minutes.

- [ ] **The comparison set (design §6.1), at 44.1, 48, 96 and 192 kHz:**
  - the fixture bursts and step, at 48 kHz;
  - whole-encoder tone bursts at 100 Hz, 1, 5 and 15 kHz and 20 Hz–20 kHz octave points, at −50, −30, −10, 0 and
    +9.5 dBV, for stock, studio trick, each band alone and all off;
  - **the input range's edge (operator, 2026-12-16; design §5a):** per band alone and for the whole encoder, at each
    rate, a sine at the frequency of the band's largest gain, from silence, just inside the derived edge (edge −
    0.5 dB), expected ok. Then one case just beyond the whole encoder's edge, expecting `limiterDriveBeyondTable`
    recorded by value: band 4 at its edge frequency, edge + 0.5 dB. These are engine cases: the lab is compared
    where it runs (see the reference finding below);
  - **the stress set:**
    - +9.5 dBV and above-rail drives (+15 and +20 dBV) at 20 Hz–20 kHz, per band and whole-encoder;
    - level steps both ways (−50 ↔ +9.5 dBV);
    - silence ↔ maximum toggles at several intervals.
- [ ] **Fidelity test.** For every run, compare the engine with the lab at the same rate:
  - max|Δ| ≤ 8.7e-4 × peak(lab) on pin 4, pin 8, tp33 and each band's y;
  - control voltages: max|Δ| ≤ the voltage whose gain effect through the attenuator's slope at the run's operating
    point is 0.01 dB (the computation as plan A Task 13's control cap, but 0.01 dB);
  - per run, print ε, the worst control-voltage ratio, the iteration histogram and the out-of-table count.
- [ ] **Robustness.** Every run of either side is ok. If any engine run fails, or any lab run fails, stop. A lab
  failure on above-rail drives is a finding about the reference: report it, and do not change the lab.
  - **Reference finding (2026-12-16, before Task 6; awaiting the operator).** The lab fails inside the stress set,
    and at 20 kHz inside the card's characterised range. Stock encoder, 48 kHz, sines from silence for 0.2 s, 0.5 dB
    steps, first failure:
    - band 4 at 20 kHz from +4.5 dBV: notConverged, its detector Newton at the 200-iteration cap;
    - band 4 at 15 kHz at +12.5 dBV: residualOverLimit;
    - bands 1–3 at 20 Hz–1 kHz and 10–20 kHz from +10 to +16 dBV: notConverged.
    - The non-convergence up to +9.5 dBV is a rounding stall of the lab's 1e-14 V step tolerance at large node
      voltages. With 1e-13 V the 4.5 and 9.5 dBV 20 kHz cases converge, and WARM off does not help. The +12.5 dBV
      residualOverLimit remains at 1e-13 and 1e-12 V.
    - The engine runs all of these, failing only at the table's edge (design §5a).
    - Open question A22 (`docs/a-type-encoder/research/open-questions.md`).
  - **The reference for Task 6 (operator, 2026-12-16):**
    1. Compare the engine with the lab at its reference settings wherever the lab runs. Record every lab failure by
       value as a reference finding: the case, rate, sample and failure kind.
    2. Where the lab fails, compare with the lab at `newtonStepToleranceV` = 1e-13 V. This is a settings choice, with
       no code change. First show that the 1e-13 lab matches the reference-setting lab within decision 2's bound, on
       every case where both run, and report ε.
    3. Where the 1e-13 lab fails as well (for example the +12.5 dBV residualOverLimit cases), test the engine alone
       for robustness and the edge cases.
    - Every case runs with the trust region on and off, reporting failures, the iteration histograms and the worst
      block's cost for each.
  - **Amendment after the first full run (operator, 2026-12-16).** The first run (branch
    `realtime-fidelity-in-progress`) found two things:
    - the engine (trust region on) does not converge on −30 dBV tones at 20.48 kHz, bands 3 and 4, at 44.1 and 48 kHz.
      The guard as implemented (allowed = ½·|proposed step| on a reversal) damps a period-4 cycle without contracting;
    - the limiter table's end is reached only at intermediate iterates.
    The decisions:
    1. **The range edge:** the limiter extension for intermediate iterates, with failure judged on the converged drive
       (design §5a, amended). The input range is restated from measured converged drives.
    2. **Robustness, investigated first** (scratch only, nothing committed to `core/`). Each candidate below includes
       the extension. They are measured on the failing cases and on the full Task 6 set at all four rates (subsampled
       where that suffices, and said so):
       - (a) the guard corrected to the plan's wording (allowed = ½·allowed on a reversal);
       - (b) a backtracking line search on a residual merit function;
       - (c) a proper trust region (Levenberg–Marquardt or dogleg on the 6×6);
       - (d) step-splitting on failure: re-solving a failing sample in k sub-steps, counted;
       - (e) a better start, such as a predictor of the line.
       For each the report gives failures, mean and max iterations, worst-32-block iterations, fidelity against the
       lab (ε, control ratio) and cost per iteration. Then a table and a recommendation, and a stop for the
       operator's choice. Task 6 resumes after it.
  - **Decision after the investigation (operator, 2026-12-16).** Adopted:
    - corner snapping on the attenuator's pinch-off corners (design §4), with the current guard
      (allowed = ½·|proposed| on a reversal, as implemented) and the limiter extension (design §5a);
    - step-splitting is rejected (decision 2: ε 0.22–0.42).
    - Design §5a's input range is restated as "at least +60 dBV, converged drive", with the largest converged
      |drive| measured as the margin.
    - Implemented test-first (`tests/core/a-type-encoder-realtime-corner-snapping-test.cpp`): the −30 dBV
      20.48 kHz case at every rate, stock, studio, band 3 and band 4; the corner lines against a hand computation;
      the extension's continuity and monotonicity; a constructed converged drive beyond the table (1e6 V) recorded
      under decision 7; snapping on a constructed crossing.
    - The set's edge cases change: the edge-beyond case now runs (the extension steers its iterates, and its
      converged drive stays inside the table). The edge's failure case is the constructed converged drive beyond the
      table.
    - Task 7's guaranteed worst sample includes corner snapping (its cost per iteration is in the measured
      per-iteration cost; a snapped iteration is an ordinary iteration under the cap).
  - **Result (2026-12-16, the engine as adopted):** 508 groups, 1984 band runs and 2836 band-set runs, 6.5 min
    on 4 threads.
    - Every engine run inside the range is ok, the edge cases (±0.5 dB about the first definition's sine edges)
      among them.
    - The constructed case beyond the range records `limiterDriveBeyondTable` in its band set at every rate. One of
      its band runs (44.1 kHz, band 4 alone, +80 dBV) records `notConverged` instead. That is reported as a
      beyond-range finding, not asserted; the operator's call.
    - Fidelity: worst ε 2.31e-8 on y, 1.47e-8 on pin 8 and 1.38e-8 on pin 4; worst control ratio 1.85e-4.
    - The 1e-13 V lab against the lab: ε ≤ 1.44e-12.
    - Lab failures: 141 (89 notConverged, 40 residualOverLimit, 12 limiterDriveBeyondTable in the constructed
      case). The 1e-13 V lab fails 77 runs; the engine runs alone on 77.
    - Iterations (guard on): mean 3.36, max 75, 5684 snapped. The worst block is 557 iterations for one band and
      1576 for a band set.
- [x] Commit: "Test: the real-time engine against the exact lab at four rates", with the summary in the body.

### Task: The AVX2 four-band path (operator, 2026-12-16; before Task 7's re-gate)

**Files:**
- `core/labs/a-type-encoder/realtime-vector-lanes.h`: the lanes abstraction, the vector exp and the CPU query.
- `core/labs/a-type-encoder/realtime-vector-newton.h`: the four-lane Newton solve.
- Changes to `realtime-band-compressor.h` (the step split into begin, solve and finish, so the vector solve shares
  the compressor's prepare, decision 7 and stats) and to `realtime-encoder.h` (the engine path, chosen at
  prepare).
- Tests:
  - `tests/core/a-type-encoder-realtime-vector-lanes-test.cpp`;
  - `tests/core/a-type-encoder-realtime-vector-path-test.cpp`;
  - the harness's engine-path switch, which drives Task 6's sets.

- [ ] **Lanes.** The lanes are the four bands, in lockstep per sample.
  - Each lane has its own convergence mask: a converged or failed lane stops changing.
  - Each lane has its own corner snapping, guard, junction limiting and decision-7 record by value.
  - The scalar path stays the default and the reference for other machines.
- [ ] **Vector exp.** Write the engine's own vector exp, with an accuracy test over the full argument range used,
  against std::exp. Justify its bound against decision 2.
  - The log is only in the junction limiter's rare large-step branch, evaluated per lane by std::log, so no vector
    log is needed.
- [ ] **Dispatch.** Choose the path at prepare on AVX2 and FMA, never per sample.
  - The code compiles on GCC and Clang under a target pragma region.
  - On MSVC and on ARM the region is absent and the scalar path runs (design §4a).
- [ ] **Tests:**
  - vector ≡ scalar within decision 2's bound on Task 6's default set, and against the lab as Task 6 does;
  - decision 7 per lane;
  - no allocation (Task 8's sentinel);
  - on machines without AVX2 the vector tests skip, saying so.
- [ ] Rerun the whole Task 6 set once for the vector path.
- **Result (2026-12-16).**
  - Vector exp: worst relative error 2.2e-16 against std::exp over −745 to 709, and ≤ 4.9e-324 absolute where the
    result is subnormal.
  - Vector against scalar on Task 6's 48 kHz default set: ε y 7.2e-14 and taps 1.1e-13 over 80 runs, with equal
    statuses.
  - Decision 7 per lane: each failing lane's status equals the scalar compressor's, by value.
  - The audio path allocates nothing.
  - The whole Task 6 set on the vector path gives the scalar path's summary: ε 2.31e-8, control ratio 1.85e-4, and
    the same failures.
  - Found while measuring: GCC does not insert vzeroupper before the region's calls to scalar code (the drive law,
    a string's own eval, std::log). Legacy-SSE code run with the upper halves dirty was 2.5× slower on this machine
    (Zen 2), depending on the compiler's inlining. The region now clears them before each such call.

### Task 7: The real-time benchmark and gate

**Files:** `tests/core/a-type-encoder-realtime-benchmark-test.cpp`, skipped by default.

- [ ] At 44.1, 48, 96 and 192 kHz, for the whole four-band stock encoder, report:
  - the mean cost per sample over the comparison set's tone bursts;
  - the loudest case (the +9.5 dBV 15 kHz and above-rail bursts);
  - the worst 32-sample block, measured as the maximum over all blocks of the median of 5 repeats, to suppress OS
    jitter, with the raw maximum reported beside it;
  - the guaranteed worst single sample: 4 bands × cap × the measured worst per-iteration cost, plus the rest of the
    encoder. The worst per-iteration cost includes the out-of-range string path (review, 2026-12-16): up to three
    strings per iteration evaluated by the exact law, each a `seriesCurrent` solve of up to 500 iterations plus, for
    the attack string, the junction-voltage recovery of up to 100; measured at its worst and stated beside the
    in-table cost.
  - Each as a share of one core: cost ÷ sample period.
- [ ] **Gate (decisions 1, 4 and 6):**
  - At 44.1 and 48 kHz, the mean and loudest case each ≤ 50%, and the worst 32-sample block ≤ 50% of its budget.
  - At 96 and 192 kHz, < 100%, and the worst block ≤ 100% of its budget.
  - If 192 kHz misses, stop and report with the AVX2 estimate (decision 4). If anything else misses, stop and report.
  - Ask the operator whether an Apple Silicon measurement can be run, and supply a one-command recipe in the report.
- **Gate outcome (2026-12-16, Ryzen 3 3100, one thread, load average about 2 from other tenants): MISSED at every
  rate.** Stopped for the operator.

| Rate | Mean (tone bursts) | Loudest case | Worst block (median of 5 / raw) | Guaranteed worst sample (tables / with the exact strings) |
|---|---|---|---|---|
| 44.1 kHz | 33.7% | 67.0% (20.48 kHz +15 dBV) | 179% / 202% | 1.24 ms (54×) / 8.07 ms (356×) |
| 48 kHz | 36.0% | 72.0% (20.48 kHz +15 dBV) | 209% / 355% | 1.39 ms (66×) / 8.22 ms (395×) |
| 96 kHz | 63.1% | 137.5% (20.48 kHz +20 dBV) | 237% / 281% | 0.48 ms (46×) / 7.32 ms (703×) |
| 192 kHz | 111.5% | 218.6% (20.48 kHz +20 dBV) | 368% / 1900% | 0.30 ms (57×) / 7.13 ms (1370×) |

  - The exact string law beyond the tables costs at worst 6.9 µs (pre), 7.6 µs (attack) and 2.7 µs (release).
  - Decision 4's AVX2 estimate (×1.7 net) at 192 kHz: mean about 66%, loudest about 129%, worst block about 216%.
    It still misses.
  - Where it goes: loud high-frequency material takes 6–7 iterations per band-sample (48 kHz, +9.5 dBV at 15 and
    20.48 kHz: 69% and 74% of a core, with 2 and 6528 out-of-table string evaluations). Quiet material takes about
    2.9 (−30 dBV 1 kHz: 29% at 48 kHz, 106% at 192 kHz). An iteration costs about 0.5 µs, with the step's own
    overhead.
- [x] Commit the benchmark: "Test: the real-time engine's cost at four rates", with the figures in the body.
- **Decision after the gate miss (operator, 2026-12-16): optimise, then re-gate.** The pass:
  1. profile the engine's step with manual timers (perf is blocked): where its ~0.5 µs per iteration goes,
     against the prototype's ~0.27 µs;
  2. remove hot-path overhead without weakening decision 7;
  3. build flags a shipping build can use: -O3, baseline x86-64 and x86-64-v3 (AVX2/FMA) measured separately,
     not -march=native. FMA contraction is allowed for the engine (its bound is decision 2), and the lab's tests
     keep -ffp-contract=off;
  4. cut iterations on loud high-frequency material without changing fidelity (ε reported);
  5. measure a real AVX2 four-band prototype on the actual engine, and report whether it is worth building
     with runtime dispatch.
  - Test-first where behaviour could change. Task 6's bound and every robustness expectation still hold, and the
    whole Task 6 set is rerun once at the end. Then re-gate on a quiet machine (load checked) and stop.
  - **Result of the pass (2026-12-16).** Every change kept the engine bit for bit under the lab's build flags
    (-ffp-contract=off), so fidelity and robustness are unchanged. (Review, 2026-12-16: the shipping -O3 x86-64-v3
    build contracts to FMA, which changes iteration counts in places; its fidelity is unaffected.) The whole Task 6 set, rerun, gives the same summary: ε 2.31e-8, control ratio 1.85e-4, and the same
    failures.
    - The changes: the structured 6×6 elimination, the finiteness probes and the warm limiter search. Together they
      take an iteration from about 0.51 to 0.34 µs at -O3. Shipping builds: baseline -O3, and -O3 x86-64-v3 with
      FMA, the latter about 5–10% faster.
    - Not taken, as measured: reciprocal conductances (no measurable gain); a looser step tolerance (1e-6 V: −5%
      iterations, fidelity unchanged, but outside the KCL-limit test's pin); a warm start for the exact string law
      (no consistent gain).
    - Re-gate: MISSED again (load average 1.4–2.0 from other tenants during it).

| Rate | Build | Mean | Loudest | Worst block (median / raw) |
|---|---|---|---|---|
| 44.1 kHz | x86-64 | 22.4% | 49.0% | 157% / 185% |
| 44.1 kHz | x86-64-v3 | 20.8% | 47.2% | 146% / 190% |
| 48 kHz | x86-64 | 24.1% | 52.3% | 172% / 174% |
| 48 kHz | x86-64-v3 | 22.3% | 50.4% | 179% / 184% |
| 96 kHz | x86-64 | 41.9% | 92.0% | 181% / 323% |
| 96 kHz | x86-64-v3 | 38.7% | 85.4% | 172% / 175% |
| 192 kHz | x86-64 | 74.1% | 142.9% | 269% / 1043% |
| 192 kHz | x86-64-v3 | 68.4% | 131.0% | 274% / 500% |

    - The worst block is a +20 dBV 20.48 kHz onset from silence: 44 iterations per sample over four bands, and 276
      out-of-table string evaluations at 1–3 µs each, which are about half its cost. With the string tables
      widened to ±700 V (scratch), that block falls from 229% to 118% at 48 kHz (under load). The tables'
      range is the operator's sizing rule (Task 2), so this is a question, not a change.
    - A four-band AVX2 lockstep path: the measured lane occupancy is 0.71 overall and 0.67–0.71 in the worst
      blocks. Estimated from the measured phase costs, it would give about 1.4× net, or about 1.9× with a vector
      exp. This is an estimate; the working prototype was not built.

**Amendment (operator, 2026-12-16, after the re-gate): the budget by material class; tables; AVX2 later.**
- The string tables go to two resolutions out to ±700 V (Task 2's amendment).
- Decision 6's worst-block budget applies to material up to +15 dBV, which is the card's top characterised level plus
  5.5 dB: ≤ 50% at 44.1/48 kHz and ≤ 100% at 96/192 kHz.
- From above +15 dBV to the input range's edge, the engine must stay real time at every rate: every block ≤ 100% of
  its budget.
- The mean and loudest-case targets keep their shares. "Loudest case" now means the loudest material up to +15 dBV.
  Above-+15 dBV extremes are reported separately against the 100% rule.
- The benchmark classifies its inputs this way.
  - Up to +15 dBV: the tone bursts, the +9.5 dBV 15 kHz burst, and the loud bursts at +9.5 and +15 dBV.
  - Above +15 dBV: the loud bursts at +20 dBV, plus new sines at +30, +40, +50 and +60 dBV at the octave points
    (100 ms on, 50 ms off). These are inside the input range at every rate (design §5a).
- AVX2 is decided after this re-gate. It is not built now.
- Then the whole Task 6 set is rerun, and Task 7 is re-gated on a quiet machine with both shipping builds.

**Amendment (operator, 2026-12-16, after the second re-gate): the real-time ceiling and the AVX2 path.**
- A real-time ceiling replaces the above-+15 dBV rule (design decision 6). For each rate and build, the benchmark
  measures the highest input level, in 1 dB steps, at which every 32-sample block stays ≤ 100% of its budget
  (median of 5).
  - The inputs are sines at the octave points and the edge frequencies, each an onset from silence.
  - The ceiling is reported and pinned by a skip-by-default test: the measured ceiling must not be lower than the
    recorded figure minus 1 dB.
  - Above the ceiling the engine stays correct, but not real time.
- The ≤ +15 dBV targets stand.
- The AVX2 four-band path is built first (the task before this one).
- Then re-gate both classes: the ≤ +15 dBV targets per rate for the scalar baseline, scalar v3 and AVX2 dispatch
  builds, plus the measured ceiling per rate and build.
- **Re-gate (2026-12-16, load 1.3–1.8 from other tenants).** Shares are of one core, or of the block's budget.
  The worst block is the median of 5. The ceiling is the highest passing level in dBV; "≤ −40" is the search's
  floor.

| Rate | Build and path | Mean | Loudest | Worst block | Ceiling | ≤ +15 dBV gate |
|---|---|---|---|---|---|---|
| 44.1 kHz | x86-64 scalar | 22.7% | 45.3% | 87.1% | +36 | miss (block) |
| 44.1 kHz | x86-64-v3 scalar | 20.6% | 40.6% | 76.9% | +37 | miss (block) |
| 44.1 kHz | x86-64 AVX2 dispatch | 10.2% | 21.7% | 44.9% | +41 | pass |
| 48 kHz | x86-64 scalar | 24.3% | 48.2% | 84.8% | +32 | miss (block) |
| 48 kHz | x86-64-v3 scalar | 22.0% | 43.1% | 77.9% | +33 | miss (block) |
| 48 kHz | x86-64 AVX2 dispatch | 10.7% | 22.3% | 43.7% | +38 | pass |
| 96 kHz | x86-64 scalar | 42.5% | 95.0% | 144% | −38 | miss (block) |
| 96 kHz | x86-64-v3 scalar | 38.7% | 85.1% | 131% | −36 | miss (block) |
| 96 kHz | x86-64 AVX2 dispatch | 18.7% | 43.6% | 79.9% | +37 | pass |
| 192 kHz | x86-64 scalar | 75.3% | 143% | 234% | below −40, not pinned | miss (loudest, block) |
| 192 kHz | x86-64-v3 scalar | 68.3% | 129% | 204% | below −40, not pinned | miss (loudest, block) |
| 192 kHz | x86-64 AVX2 dispatch | 33.1% | 73.7% | 129% | −27 | miss (block) |

  - The AVX2 dispatch meets every ≤ +15 dBV target at 44.1, 48 and 96 kHz. At 192 kHz it misses only the worst
    block.
  - The scalar ceilings at 96 and 192 kHz are low because steady-state cost there is near the period even at quiet
    levels (about 4 iterations per band-sample at onsets).
  - The ceilings are recorded in the benchmark's pin test ("the real-time ceiling holds"). Rerun for the AVX2
    dispatch, it measured the same four figures. Re-measured after the review by a whole-range scan (load 1.1–1.6), the table shows the new figures: 96 kHz scalar −38 (was −37), AVX2 96 kHz +37 (was +38) and 192 kHz −27 (was −28); the 192 kHz scalar rows fail at the −40 dBV search floor and are not pinned.

**Task 7 outcome (operator, 2026-12-16).** The measured limits are accepted and recorded in design §4a.
- The engine's default path is automatic: AVX2 where available, scalar otherwise.
- 192 kHz is not real time on this CPU class, even with AVX2: worst block 129%, ceiling −27 dBV (re-measured after the review).
- The scalar path (non-AVX2 machines, including ARM and Apple Silicon, which are unmeasured) is real time at 44.1
  and 48 kHz only on this CPU.
- The ceilings per rate and build are those in the table above, pinned by the ceiling test.
- High-rate speed is a later step, informed by an Apple Silicon measurement when the operator can run one.
- Next comes Task 8. A review of 410029b..1234626 (corner snapping, the optimisation pass, the wider tables, the AVX2
  path) runs before Task 9's scoring.
- **Result (2026-12-16).** The whole Task 6 set, rerun, gives the same fidelity and the same failures: ε 2.31e-8 and
  control ratio 1.85e-4. With the guard on, out-of-table evaluations fell from 455,625 to 33,005.
- Re-gate: MISSED (load 1.1–1.4). Shares are mean / loudest / worst block (median, raw). This re-gate, and its
  above-+15 dBV class, are superseded: the real-time ceiling replaced that class, and the AVX2 re-gate below replaced
  this table. It is kept as the record of that step.

| Rate | Build | ≤ +15 dBV: mean | loudest | worst block | > +15 dBV: loudest | worst block (≤ 100% rule) |
|---|---|---|---|---|---|---|
| 44.1 kHz | x86-64 | 22.5% | 44.9% | 82.5% / 115% | 53.7% | 317% / 322% |
| 44.1 kHz | x86-64-v3 | 20.5% | 40.7% | 76.0% / 155% | 52.7% | 341% / 351% |
| 48 kHz | x86-64 | 24.0% | 47.7% | 83.0% / 108% | 60.4% | 385% / 407% |
| 48 kHz | x86-64-v3 | 22.0% | 43.0% | 80.5% / 239% | 59.1% | 394% / 395% |
| 96 kHz | x86-64 | 42.0% | 94.5% | 143% / 339% | 111% | 431% / 437% |
| 96 kHz | x86-64-v3 | 38.6% | 85.6% | 132% / 318% | 108% | 458% / 484% |
| 192 kHz | x86-64 | 74.4% | 143% | 228% / 1336% | 151% | 828% / 1769% |
| 192 kHz | x86-64-v3 | 68.2% | 129% | 205% / 1822% | 143% | 838% / 850% |

  - The mean and the loudest case pass at 44.1, 48 and 96 kHz. The loudest case misses at 192 kHz.
  - The worst block up to +15 dBV misses everywhere: 76–83% against 50% at the base rates.
  - Above +15 dBV the worst block is the +60 dBV 20.48 kHz sine at every rate, at 3–8× its budget. Every run ended
    ok.
  - What drives that block's cost has not been diagnosed: iterations, string voltages beyond ±700 V, or limiter
    extension.
  - AVX2 awaits the operator's decision.

### Task 8: Allocation and real-time safety

- [ ] Extend plan A's allocation test with the real-time encoder:
  - every rate;
  - the stress set's above-rail drives, so the out-of-range path runs;
  - a forced cap failure.
  - Zero allocations; outputs finite except after the forced failure, where every output is NaN.
- [ ] Commit: "Test: the real-time engine allocates nothing".
- **Result (2026-12-16).** The new test is `tests/core/a-type-encoder-realtime-no-allocation-test.cpp`, which
  covers both paths (the vector path on this machine) at every generated rate (44.1, 48, 64, 96, 192 and 320 kHz).
  - There are zero allocations.
  - The engine's encoders end ok, with every output finite.
  - The out-of-range string path (beyond ±700 V) ran 2326, 2468, 1457 and 3 times at 44.1, 48, 64 and 96 kHz. With
    this input it did not run at 192 or 320 kHz.
  - The encoder capped at one iteration fails notConverged at the +9.5 dBV onset. Every tap before that sample is
    finite, and every tap from it on is NaN.

### Task 9: Scoring the engine

**Files:** plan B's runner (`tools/a-type-encoder-scoring/`): an engine mode only; the rules are unchanged.

- [x] Add `--engine realtime|lab`, defaulting to the lab.
  - The report header names the engine.
  - A test checks that the lab mode's report is unchanged (determinism sample).
- [x] Benchmark first: with the engine, the run should be several times faster than 468 s. Then the scored run, at
  8 jobs on a clean committed tree.
- [x] **Compare with `adopted-model-scores.txt`, cell by cell:**
  - every C1–C6 cell's verdict and mismatch status must be equal;
  - report the largest numeric difference per criterion.
  - If any verdict differs, stop and report the cell, both values and the tolerance.
- [x] Commit the report as `docs/a-type-encoder/research/data/realtime-engine-scores.txt` with the comparison in the
  body: "Research: the real-time engine's C1-C6 scores, verdicts equal to the lab's".
- **Result (2026-12-16): STOPPED.** The engine mode is in (5cab1d0).
  - In lab mode a `--sample 50` report is unchanged from the pre-change runner except the header line, which now
    begins "Engine: lab.", and the provenance and run-time lines.
  - In realtime mode the `--sample 50` run took 14 s against the lab's 28 s at 4 jobs (about 2×, not "several times").
  - The scored run (8 jobs, clean tree) aborted after 825 of 2450 runs, at the first encoder failure, by the runner's
    no-fallback rule: **C3 stock 15000 Hz −17 dBV: notConverged, band 2, sample 8, Newton iterations 100, value
    0.0520 V.** The lab scores this cell; so no report exists, and the comparison with `adopted-model-scores.txt`
    has not been made.
  - Reproduced in a scratch program, the same failure, at the same sample, on both the scalar and the vector path.
    Over the first 0.2 s from rest it is the only failing run of the C3 grid (stock and studio trick, 8 frequencies ×
    71 levels: 1 of 1136 per path). The C4 grid and the small-signal levels (−80 and −90 dBV, six configurations, 31
    frequencies) do not fail (0 of 1364). Over 1 s from rest the C3 grid gives the same: that one run, on both paths.
  - Task 10 waits on the operator's decision.
- **Diagnosis (operator: option 1, diagnose and fix; 2026-12-16): STOPPED again, no fix within the approved method.**
  - Every scored run (2450), run directly with the engine on both paths, fails only this one input.
  - A finer neighbourhood (9-20 kHz in 500 Hz steps, -40 to +10 dBV in 0.5 dB steps, stock and studio trick, 44.1,
    48 and 96 kHz, 0.1 s from rest; 13,938 runs, scalar path) fails 85 runs: all notConverged, bands 2-4, all within
    the first 50 samples of the onset, levels -37 to -2 dBV, 9.5-20 kHz (most at 19-20 kHz, and most at 44.1 kHz).
  - The failing sample is where the full-wave rectifier hands conduction from one diode to the other between two
    samples (band 2 at 15 kHz: d1 from -7.17 V to +0.43 V, d2 from +0.52 V to -2.15 V). Newton's first step from the
    committed solution sends d1 the wrong way (proposed -50 V, held at the -15.3 V reverse floor) and the line +1.48 V
    against a true change of +0.064 V. The solve then falls into a five-iteration limit cycle: a step down over both
    corners snaps to the lower, a step up snaps to the upper, a step from there over the root (3.439 V), an
    overshoot into the flat drive law (about 6.3 V), and a halved reversal. It is a true cycle: it does not converge
    at caps of 200, 400, 1000 or 5000 iterations.
  - Guard and limiting variants tried in scratch, each against the failing input and then the neighbourhood:
    - a finite first line allowance: 0.25 V gives 76 failures, 0.1 V gives 63;
    - an allowance that grows only after an unlimited step: still fails the input (the allowance freezes and the
      solve crawls);
    - the whole step scaled to the most-limited junction's ratio: fixes the input, 2107 failures in the neighbourhood;
    - a trust region per junction: fails earlier (sample 4);
    - the nearer corner on a double crossing: still fails the input.
  - None fixes the family. A fix appears to need a change beyond R6x + snapping + guard + extension; the options go
    to the operator.
- **Amendment (operator, 2026-12-16): better start, then rescue** (design §4b).
  1. The start rule, measured in scratch first on the neighbourhood scan and on Task 6's set; kept only if it reduces
     failures without hurting fidelity, iterations or the ≤ +15 dBV targets.
  2. The rescue for any remaining failure: on the cap, re-solve the sample from the committed state with the full
     13-unknown joint system (the lab's equations, the line joined in as a column, exact laws, the same step), with its
     own cap; a failure of both is decision 7's. Counted in the stats; no allocation; its bounded worst case added to
     Task 7's guaranteed worst sample. The vector path drops a lane to the scalar rescue.
  3. Test-first: every neighbourhood failure is a regression input (a compact representative set in the default run,
     the full list skip-by-default); unit tests for the rescue (its Jacobian against finite differences, agreement
     with the lab on rescued samples, the counter, decision 7 when both fail).
  4. Re-verify: the neighbourhood scan (0 failures expected), the full Task 6 set, Task 8, a ≤ +15 dBV re-gate
     spot-check and the ceilings.
  5. Rerun Task 9 and compare cell by cell; stop on any verdict difference. Then Task 10.
- **Result (2026-12-16).**
  - The start rule: measured in scratch, not kept (design §4b, outcome): every trigger tried raised the mean
    iterations by 3–9% on ordinary material, while the rescue alone removes every failure.
  - The rescue: `realtime-joint-rescue.h`, in the compressor's `finishStep` (both paths). Tests in
    `tests/core/a-type-encoder-realtime-rescue-test.cpp`: the joint Jacobian against finite differences, the string
    recovery against the lab's string rows, the counter, decision 7 when both fail, seven representative onsets on
    each path against the lab (default), and the 85 neighbourhood failures (skip-by-default; 56 s, both paths, all
    within decision 2). The cap tests elsewhere now cap the rescue too, so both fail. Shown red first with the rescue
    disabled.
  - The neighbourhood scan (13,938 onsets): 0 failures on each path. Rescued samples: 85 scalar, 86 vector; rescue
    iterations 1212 and 1231, at most 38 on one sample. Mean iterations unchanged (7.6253).
  - Task 6's whole set, both paths: unchanged. ε 2.311e-8, control ratio 1.852e-4, 13 engine failures (all the
    limiter beyond the input range), mean 3.361 iterations, at most 75; no sample reached the cap, so none was rescued.
  - Task 8: the no-allocation test gains a third encoder per rate and path, the reduced solve capped at 1 so that the
    rescue runs on every harder sample: 0 allocations, status ok, every tap finite.
  - The ≤ +15 dBV re-gate spot-check (x86-64, AVX2 dispatch; load 1.2–1.4), mean / loudest / worst block:
    44.1 kHz 10.2% / 21.4% / 42.2%; 48 kHz 10.8% / 22.3% / 45.4%; 96 kHz 18.7% / 43.6% / 79.9%; 192 kHz 33.1% / 73.5% /
    133% (the known miss). Within noise of the re-gate's figures.
  - The ceilings: the pin test passes for the three builds and paths. x86-64 scalar +36 / +32 / −38, x86-64-v3 scalar
    +37 / +33 / −36 (192 kHz not pinned), AVX2 dispatch +42 / +39 / +38 / −28 (the cost run's own scan gave +41 /
    +38 / +37 / −29, within the pin's 1 dB).
  - The guaranteed worst sample grows by the rescue: a rescue iteration costs at most about 5.4 µs, so a rescue to
    its cap of 200 with its start is about 1.0–1.1 ms per band. The guaranteed worst sample is now about 4.4 ms
    in the tables and 10.6 ms with the out-of-range path at 44.1 and 48 kHz (it is a bound, reported, not gated).
  - **Task 9 rerun (2026-12-16): done.** The runner's header names the rescue and counts the rescued samples (e43bd17).
    The scored run (`--engine realtime --jobs 8`, clean tree, AVX2 path) took 63 s and rescued 1 sample. Against
    `adopted-model-scores.txt`: 562 cells, 15 count lines and 11 summary lines compared; every verdict and mismatch
    status equal; the largest difference in every criterion is 0 at the report's printed precision (4d98912).

### Task 10: README and hand-off

- [x] **The lab README** gains a "Real-time engine" section: the formulation, the tables and their range, measured
  fidelity, measured cost at the four rates, the scores' equality, and the known limits (C2/C6 as the lab; the
  heuristic robustness and the guard set).
- [x] **The design record** gains the outcome (§9).
- [x] **Hand-off to the operator:**
  - the cost table;
  - fidelity, as ε and the control-voltage ratio;
  - robustness;
  - the scores' equality;
  - any stops;
  - the next step, the core effect design.

  Commit: "Docs: the real-time engine's outcome".

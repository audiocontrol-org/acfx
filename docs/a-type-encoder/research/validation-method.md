# Validation method: how acfx measures C1-C6

This section states, for each reference curve C1-C6, the acfx measurement that matches the fixture's own definition: the stimulus, the configurations, the measured quantity, the approved tolerance and how acfx takes the measurement. It also covers the C6 timing rules, the §9.7 targets the curves do not cover, the fit-residual label and the direct/correction-path relative phase.

- The fixtures are vendored at `tests/fixtures/a-type-encoder/reference/` and read through `tools/a-type-encoder-research/src/fixtures.ts`. Every stimulus below is quoted from the fixture's `provenance.method`, and every tolerance from its `tolerances`. Nothing here restates a tolerance the fixture does not hold.
- All six fixtures are **Simulated**, validation class **Reconstruction agreement**: a pass shows acfx matches the reconstructed card model, not a real CAT22 (design record §4).
- The C6 code is `src/c6-measure.ts` and `src/c6-fixture.ts`, tested in `test/c6-measure.test.ts`.
- Everything marked *Proposal* is for the operator to approve or override. An agent does not write the acceptance criteria for its own artifact (design record §4).

## The test level scale (operator decision)

The tests drive the DSP at one fixed, declared scale, so C1-C6 can be checked whether or not U37 closes (write-up design §5a). It is **not** the plugin calibration; that is [`calibration.md`](calibration.md).

**Scale: digital full scale is 1.0 V RMS at pin 10 (0 dBV), AES17 reading.** It is declared once, in the test harness, and every test uses it. The operator approved this scale and the AES17 reading below on 2026-12-11 (see [`README.md`](README.md), "Operator decisions").

- "Full scale" is read as AES17 reads it: a full-scale sine (peak ±1.0 in sample units) is 0 dBFS RMS. So 0 dBFS RMS ↔ 0 dBV at pin 10, and a fixture level of L dBV is a sine of peak 10^(L/20) in sample units. dBV and dBFS RMS are then numerically equal.
- Instantaneous pin 10 volts are √2 × the sample value. The output is read on the same scale, as volts at pin 4.
- The fixtures reach +9.5 dBV (C3), a peak of 2.99 in sample units. The test harness runs in floating point, so values above 1.0 are carried, not clipped.
- The other reading, one sample unit = 1 V instantaneous, makes a 0 dBV sine peak at √2. It was equally workable; the operator chose the AES17 reading. Ratios (C1, C2, C5) do not depend on the choice; C3, C4 and C6 do, through the level.

## Configurations

Each configuration is built by the band-off rule ([`block-model.md`](block-model.md), "The band-off rule"): a band is switched off by removing its mixing resistor Rn09 from the common line, its compressor still running.

| Fixture variant | acfx configuration | Role |
|---|---|---|
| `stock` | all four bands on | reference |
| `studio-trick` | bands 1 and 2 off, bands 3 and 4 on ("Studio trick (estimated)") | reference |
| `direct-path` | all four bands off | internal correctness only (`internalCorrectnessOnly: true`) |
| `band-1` ... `band-4` (C1 only) | that band on, the other three off | internal correctness only |

A series with `internalCorrectnessOnly: true` is reported, but counts toward no agreement claim. Where a fixture's tolerance names the variant (C1, C3: "and the direct-path variant"), the tolerance applies to it as a check of internal correctness.

## C1: small-signal frequency response

- **Stimulus (fixture).** "AC small signal: 1 V at pin 10 (ideal source, 0 ohm, 0 V DC), pin 4 read at 1e12 ohm; 31 points, 20 x 10^(k/10) Hz, k = 0..30".
- **Configurations.** stock, studio trick, direct path; bands 1-4 alone.
- **Quantity.** pin 4 / pin 10: `magnitudeDb` and `phaseDeg`.
- **Tolerance (fixture).** Magnitude ±0.5 dB, approved, "all grid points, 20 Hz to the 20 kHz grid point inclusive; stock, studio trick, and the direct-path variant". Own phase: no tolerance (`plusMinus: null`): "the criterion is the relative phase (C2)".
- **acfx measurement.** The fixture is a linearisation at the zero-signal operating point. acfx has no AC analysis, so it drives a steady sine at each grid frequency at **−80 dBV** on the test scale, and reads magnitude and phase from a single-bin DFT of output and input over 20 whole cycles, after the settling rule of C3/C4 holds. *Proposal:* the run is accepted as small-signal only if the magnitude at −90 dBV agrees with it within 0.01 dB; otherwise the level is lowered until it does, and the level used is reported.
- **Operator, 2026-12-16 (the C++ scoring, plan `docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md`).** The proposal above is P10. Its measurement is taken by a **least-squares sine fit with a constant** at the known frequency, over the samples whose times lie in the 20 whole cycles ending at the stop, for output and input alike (one phase reference, the absolute sample index); magnitude and phase are those of the ratio of the two fitted phasors. The fit is exact for a sinusoid whatever the window's alignment to the sample grid, and equals the single-bin DFT when the 20 cycles are a whole number of samples. A run that does not settle by the last stop is a **mismatch**, its reason stated (as C6 treats an unsettled run), and the level is not lowered further.
- **Band-n series.** Reported with their errors. The fixture states no tolerance for them, so none is applied.

## C2: relative phase

- **Stimulus (fixture).** As C1: "AC small signal: 1 V at pin 10 ...; 31 points, 20 x 10^(k/10) Hz, k = 0..30".
- **Configurations.** stock, studio trick. `argNOverDDeg` also needs the direct path (D) as its own run.
- **Quantity.** `relDeg` = arg(V(tp33) / V(pin 8)); `argNOverDDeg` = arg(N / D) at pin 4, N = T − D, D = pin 4 with every band off. `nOverTDb` and `deltaDeg` are context and carry no tolerance.
- **Tolerance (fixture).** ±3 deg, approved, stock, all grid points 20 Hz-20 kHz. ±2 deg, approved, studio trick, "grid points from 251.785 Hz (labelled 252 Hz) to the 20 kHz grid point inclusive"; none at or below 200 Hz.
- **acfx measurement.** Same low-level sine and DFT as C1. `relDeg` reads two internal taps of the block model: tp33 (the direct branch's source) and pin 8 (the correction branch output), drawn in [`block-model.md`](block-model.md). `argNOverDDeg` takes T from the configuration's run and D from the all-bands-off run at the same frequency and level, and forms N = T − D as complex values. The fixture unwraps phase along the sweep (the studio trick runs through 180 deg), so the error is the difference wrapped into (−180, 180] deg.

## Above the band limit at 44.1 and 48 kHz (Proposal)

[`filters.md`](filters.md) reports that at 44.1 and 48 kHz no stable causal zero-latency filter meets the filter budget to 20 kHz. Each block meets its filter share (0.1 dB / 1 deg) only up to a band limit. Above it, the realisation is declared **not to track the card**. At 88.2 and 96 kHz there is no such limit.

**Proposed handling.** For each check at 44.1 or 48 kHz:

1. The cut-off is the lowest filter-share band limit among the filter blocks on the measured path, read from the [`filters.md`](filters.md) table "44.1 and 48 kHz: band limits".
2. Cells at or below the cut-off are checked against the fixture's tolerance as usual.
3. Cells above it are **reported, not judged**: listed as "above the band limit at this rate", with the cut-off, the acfx value and the error. They count neither as a pass nor as a failure, and they are never dropped from the report.
4. The same cells are checked in full at 88.2 and 96 kHz. If the operator adopts oversampling ([`filters.md`](filters.md), "Operator proposal: oversampling"), the cut-off goes away and every cell is judged.

**Paths and cut-offs** (filter-share limits from [`filters.md`](filters.md)):

| Check | Blocks on the path | 44.1 kHz | 48 kHz | Grid points reported, not judged |
|---|---|---|---|---|
| C1, every series | input low-pass and the bands on | 11.63 kHz (input low-pass) | 12.20 kHz (input low-pass) | 12.6, 15.9 and 20 kHz at both rates |
| C2 stock | bands 1-4 (the input low-pass is common to both taps and cancels) | 11.84 kHz (band 4) | 13.00 kHz (band 2) | 44.1: 12.6, 15.9, 20 kHz; 48: 15.9, 20 kHz |
| C2 studio trick | bands 3 and 4 | 11.84 kHz (band 4) | 13.67 kHz (band 4) | 44.1: 12.6, 15.9, 20 kHz; 48: 15.9, 20 kHz |

- The input low-pass has the lowest limit at both rates, and it lies on every pin 10 → pin 4 path. So for C1 (and C4, C5) the cut-off is the same for every configuration.
- In C2, both `relDeg` taps lie after the input low-pass, and N and D in `argNOverDDeg` both pass through it, so it cancels from both quantities.
- *Proposed extension, not required by the task.* The same rule is applied to C3 (its 15 kHz rows), C4 (as C1) and C5 (as C1). C6 runs at 1 and 5 kHz, below every limit.
- The alternative is to cut off at the block-allowance limit (0.5 dB / 2 deg, also in the [`filters.md`](filters.md) table), which judges a few more cells. The filter-share limit is proposed because it is the limit up to which the realisation is stated to track.

## C3: static gain and boost against level

- **Stimulus (fixture).** "Sine at pin 10 (ideal source, 0 ohm, 0 V offset), -60 to +9.5 dBV RMS (1 dB steps, plus 9.5), at 40, 80, 200, 1000, 3000, 5000, 9000 and 15000 Hz; pin 4 read at 1e12 ohm".
- **Settling (fixture).** "20-cycle windows; a point is settled when the AC RMS of the window ending at the stop and of the window 20 cycles earlier agree within 0.2%. The stop is 0.5 s, doubled to 1, 2 and 4 s until settled; only the stops that hold at least 40 cycles are tried ...".
- **Configurations.** stock, studio trick, direct path.
- **Quantity.** `gainDb` = 20 log10(pin 4 AC RMS / pin 10 RMS); `boostDb` = variant over the direct path at the same frequency and level.
- **Tolerance (fixture).** ±0.5 dB, approved, "every level and frequency of C3; stock, studio trick, and the direct-path variant".
- **acfx measurement.** A sine at each level on the test scale, run with the same settling rule and stops; gain from the AC RMS of the last 20 cycles at the acfx sample rate, with whole-cycle windows placed as in C6 (below). Boost is acfx variant gain minus acfx direct-path gain.
- **Operator, 2026-12-16 (the C++ scoring): the level is band-limited.** The Catmull-Rom window above under-reads a sine at 48 kHz, measured on pure sines over 20 cycles: −0.0026 dB at 3 kHz, −0.019 dB at 5 kHz, −0.18 dB at 9 kHz, −0.28 dB at 10.0 kHz, −0.63 dB at 12.6 kHz, −1.13 dB at 15 kHz, −2.56 dB at 20 kHz. For scoring, the AC RMS of a window is instead the least-squares fit of a constant and every harmonic of the test frequency strictly below Nyquist over the samples in its 20 whole cycles, √(Σ (a_k² + b_k²)/2); this is exact for a band-limited periodic signal at any alignment to the sample grid (`tools/a-type-encoder-scoring/band-limited-rms.h`). It measures both windows of the settling test and the gain (both confirmed by the operator, 2026-12-16); content not at a harmonic of the test frequency, such as a leftover transient, is left out of the settling comparison as it is of the gain. The Catmull-Rom figure for the same 20 cycles is printed beside each C3 and C4 cell, so the change against the TypeScript baseline (which used it) is visible. C6 keeps its own per-cycle Catmull-Rom envelope and settling windows (below).
- **Nulls and unsettled points.** A boost is compared only where the fixture's `boostValid` is true; null cells are reported as excluded with their reason. An acfx point that does not settle by 4 s is reported as a mismatch, not dropped. (In the vendored C3 and C4, every point is settled and every boost is valid.)
- **Fitting.** The gain law is fitted only to the gain-stage sweep (write-up design §5b), so C3 is an agreement check. If any parameter were ever fitted to C3, its cells would become fit residuals (below).

## C4: frequency response at level

- **Stimulus (fixture).** "Sine at pin 10 (ideal source, 0 ohm, 0 V offset) at -50, -40, -30, -20 and -10 dBV RMS, at the 31 points 20 x 10^(k/10) Hz, k = 0..30; pin 4 read at 1e12 ohm". Settling as C3.
- **Configurations.** stock, studio trick; direct path (internal correctness).
- **Quantity.** `gainDb` = 20 log10(pin 4 AC RMS / pin 10 AC RMS), settled.
- **Tolerance (fixture).** ±0.5 dB, approved, "all grid points, 20 Hz to the 20 kHz grid point inclusive; stock and studio trick".
- **acfx measurement.** As C3, on the C1 frequency grid, with the band-limit rule above at 44.1/48 kHz.

## C5: maximum enhancement

- **Stimulus (fixture).** Derived (`analysis: "derived"`) from the C1 runs: "AC small signal: 1 V at pin 10 ...; 31 points".
- **Configurations.** stock, studio trick, each against the direct path.
- **Quantity.** `boostDb` = C1 magnitude of the variant − C1 magnitude of the direct path.
- **Tolerance (fixture).** ±0.5 dB, approved, "all of C5; stock and studio trick".
- **acfx measurement.** Derived the same way from acfx's own C1 runs: no new stimulus.

## C6: detector timing

- **Stimulus (fixture).** "Sine at pin 10 (ideal source, 0 ohm, 0 V offset) at 1000 and 5000 Hz, its level stepped at 2 s; stop 6 s; pin 4 read at 1e12 ohm. Four sequences from -50 dBV: up 10 dB, up 20 dB, down 10 dB, down 20 dB, each with a step away and a step back to -50 dBV. Each step is its own run, from its starting level held from 0 s to 2 s ...".
- **Settling (fixture).** "The AC RMS of two whole 20-cycle windows agree within 0.2%. preSettled: the two windows ending at the step; settled: the two ending at the stop."
- **Configurations.** stock, studio trick.
- **Quantity.** afterDrive t10 and t90: "10% and 90% of the change from the first whole cycle after the step to the final value", seconds from the step. raw times the drive step and is a reference only; acfx does not measure it.
- **Tolerance (fixture).** ±10 percent, approved, "valid afterDrive t10/t90 times (non-null cells), stock and studio trick". Model agreement against the nominal model, not hardware.
- **acfx measurement.** The same stimulus on the test scale, each step its own run at the acfx sample rate, then:
  1. `perCycleEnvelope`: one AC RMS value per whole cycle [kT, (k+1)T] from the step to the stop (6 s), each placed at its cycle midpoint, counted from the step. Its last 20 cycles are the 20 ending at the stop, as in audio-circuits. The step and the stop must lie on cycle boundaries: the function throws if either is not a multiple of T within 1e-9 s. The stop is an optional fifth argument, `stopSeconds`, an extension of the brief's signature; without it, the stop is the last cycle boundary at or before the final sample. 4-point interpolation needs one sample before each point and two after, so the acfx render runs at least **two samples past the stop**. If any window needs a sample outside the array, the function throws; no window is dropped (test `a render ending at the stop throws; two samples past it give the 20 cycles ending at the stop`).
  2. `afterDriveTimes`: the first whole cycle after the step is the 0% reference; the final value is the mean of the last 20 cycles. Each threshold is crossed by linear interpolation between cycle values. The status is `resolved` (one crossing), `instantaneous` (already past in the first cycle), `multiple` (crossed more than once: overshoot or ringing) or `none`.
  3. `validTime`: a time is valid only if it is `resolved`, the resolved t90 − t10 spans at least 3 cycles, and the **partner rule** holds: when the partner crossing (t90 for t10, t10 for t90) is not `resolved`, the time is invalid if `seconds × frequencyHz < 3` (`RESOLUTION_CYCLES = 3`). Its reason ends in "partner crossing not resolved and time under 3 cycles after the step".
  4. `compareC6`: against the fixture cells from `c6FixtureCells`.
  5. Settling: the acfx run's preSettled and settled are taken by the fixture's rule. `compareC6` takes each run as `AcfxC6Run` (its afterDrive times plus `preSettled` and `settled`), an extension of the brief's input, which held the times alone. A run that fails either flag is a **mismatch** for every eligible cell it answers, even where its crossings are resolved (test `an unsettled acfx run with resolved crossings is a mismatch, not an error`). Computing the two flags from the acfx trace is the Milestone 2 harness's job; this task does not implement it.

### Where acfx differs from audio-circuits

The definitions are copied from audio-circuits `tools/cat22-reference/timing.ts` and `tools/cat22-reference/c6-curve.ts` at `a53fdee55c0750528b93aba15ee6fc7ce9d9c344`; the header of `src/c6-measure.ts` cites them. Five differences, each deliberate:

1. **The window.** audio-circuits renders at exactly 64 points per cycle (the solver's step density) and resamples each cycle onto 64 points, ends included, by linear interpolation, then integrates the AC RMS by the trapezoid rule. acfx runs at its own sample rate, so a cycle boundary may fall between samples (at 5 kHz and 48 kHz a cycle is 9.6 samples). Each cycle [kT, (k+1)T] is resampled at the 64 phases (j + 0.5)·T/64 by 4-point Catmull-Rom interpolation, and its AC RMS (mean removed) is taken over those 64 values. This keeps the 64-points-per-cycle density with a free sample rate. The task brief governs this choice. Both remove the window mean the same way: audio-circuits' `measureWindow` (`lib/sim/level-sweep.ts`) takes mean = ∫v dt / T and acRms = √(∫(v − mean)² dt / T) by the trapezoid rule over its 64 points; acfx takes the same two quantities by the midpoint rule over its 64 phases. Only the quadrature differs.
2. **Only afterDrive** is measured; raw is not. So the envelope holds the cycles from the step to the stop only. audio-circuits also keeps the 40 cycles before the step, which only raw's pre-step mean uses.
3. **No change after the drive.** audio-circuits throws when the first cycle after the step already equals the final value. acfx returns `none` for both thresholds, so the missing-result rule reports it as a mismatch.
4. **Settling is outside `validTime`.** audio-circuits' `validTime` also requires preSettled and settled. In acfx, `validTime` sees the times alone, and `compareC6` applies the run's two flags (step 5 above). The outcome is the same: an unsettled run gives no valid time.
5. **The stop is explicit.** audio-circuits' envelope covers every whole cycle in its saved trace, which runs to the stop. acfx asks for the stop (or derives it from the array) and throws if the samples do not cover every window up to it, so the final value is always the mean of the 20 cycles ending at the stop.

**Check of the window (test `fractional cycles at 5 kHz and 48 kHz`).** A 5 kHz sine whose amplitude moves exponentially (tau 5 ms) after a step at 2 s is rendered at 48 kHz (9.6 samples per cycle) and at 320 kHz (exactly 64 per cycle). The two afterDrive results agree to 4.1e-8 s for t10 (0.0002 cycles) and 1.0e-7 s for t90 (0.0005 cycles), inside the test's 1% and 0.05-cycle limits. Both lie within one cycle of the analytic tau·ln(1/0.9) and tau·ln 10; the offset, about half a cycle, is the afterDrive reference sitting at the first cycle's midpoint.

**The window's own under-read (operator, 2026-12-16).** C6 keeps this window when C3 and C4 move to the band-limited level. On a steady sine each cycle's value is low by 0.210% to 0.229% at 5 kHz and 48 kHz (a pattern repeating every 5 cycles), and by under 4e-6 at 1 kHz and 48 kHz and at 64 samples per cycle. The afterDrive progress is a ratio of changes, so a common factor cancels; what remains is the 0.019% ripple. The factor is common only while the harmonic content is fixed: the under-read depends on the waveform, so where compression changes the distortion between the step and the stop it moves the progress by of order 1e-3 of the level or less (about 1.2e-3 for a 10% third harmonic at 5 kHz appearing or vanishing, its 15 kHz component read 1.13 dB low). Reported, not changed.

### The missing-result rule

Every non-null afterDrive cell of the fixture is an **eligible target** and must get a valid acfx time.

- An acfx run that yields no comparable crossing (`instantaneous`, `multiple` from overshoot, `none` from no measurable change, an unresolved partner under 3 cycles, a span under 3 cycles, or an unsettled run) is a **mismatch**. It is listed with its reason and never dropped (`compareC6` → `mismatches`; tests `missing acfx result is a mismatch` and `an unsettled acfx run with resolved crossings is a mismatch, not an error`).
- A fixture cell that is null is **excluded**, listed with the reason the fixture records: its status, a settling flag or `afterDriveResolutionLimited` (`c6FixtureCells`; test `null fixture cell is excluded, not a mismatch`). An unexplained null throws.
- An acfx run absent from the results throws: every eligible cell needs a run.

### Coverage and errors in cycles

The C6 report gives:

- **Eligible cells by step direction.** In the vendored C6: 10 away and 8 back, 18 of 64 cells. The other 46 are excluded with their reasons (test `reads the vendored C6 cells with their tolerance`). Of the 18, studio trick holds only 3, all at 5 kHz and all on away steps. A pass is a pass on these 18 cells, and the report says so.
- **Each error twice:** in percent, (acfx − fixture) / fixture, and in cycles of the test frequency, (acfx − fixture) × f. Both are signed.
- **Sub-cycle cells.** One eligible cell lies under one cycle: stock, 1 kHz, up 20 away, t10 = 0.743 ms (0.74 cycles). There ±10% is ±0.074 cycles (74 µs, about 3.3 samples at 44.1 kHz), between envelope values one cycle apart. Its error in cycles is printed beside the percent so this is visible (test `sub-cycle time reports cycles`: 0.74 ms against 0.80 ms gives 8.11% and 0.06 cycles). The ±10% tolerance itself is unchanged.

## The §9.7 targets the curves do not cover

### Direct-path unity

Input spec §9.3: "With all correction paths disabled, unity input and output gain, and no other processing enabled, the DSP output must match the input within floating-point precision."

**Finding.** The card's own direct path is not unity. With every band off, C1's direct-path series reads +4.36 dB at 20 Hz and carries the input low-pass. So this target cannot be tested on the card's direct path; it is a property of an acfx configuration in which the direct path is the identity.

*Proposal:*

- **Test.** All bands off, input and output gain at unity, the card's direct-path stages (input low-pass, output-sum gain, C541) bypassed. Over silence, a −80 dBV sine, a 0 dBV sine, white noise and a +9.5 dBV sine, at every supported sample rate: output equals input **bit-exact**. The path performs no arithmetic, so no tolerance is needed; any difference fails.
- **Separately,** the card's direct path is checked against C1, C3 and C4 `direct-path` series (internal correctness, ±0.5 dB).
- **For the operator.** Whether acfx exposes a "card direct path off" state at all, and under what name, is a product decision for Milestone 2. Without it, the §9.7 row cannot be met as written.
- **Operator decision (2026-12-11).** Deferred to the Milestone 2 product design. The test above stands as the proposal that design takes up.

### Block-size independence

Input spec §9.4 and §9.7 ("no material difference").

*Proposal:*

- **Test.** The same input rendered with block sizes 1, 32, 512 and 4096 at every supported sample rate, with parameters held fixed. Inputs: one C3 level ramp at 1 kHz, the eight C6 steps at 1 and 5 kHz, and 10 s of white noise at −20 dBV.
- **Criterion.** Bit-exact against block size 1, or else within **1e-6 relative**: max |y_n − y_1| / max |y_1| ≤ 1e-6. A difference must be explained in the report even when it is under 1e-6. The C6 times from every block size must be identical.
- **Out of scope here.** Parameter changes latch at block boundaries (design record §6b), so a change mid-stream is block-size dependent by design. That transition has its own test in the Milestone 2 plan, not this one.

## The fit-residual label

All fixtures are already Reconstruction agreement. A check against data a DSP parameter was fitted to needs its own name (write-up design §5a): it is a **fit residual**.

- Every check in the validation report carries one label: **agreement** or **fit residual**. A fit residual names the parameter fitted and the data it was fitted to.
- A fit residual is reported, but it supports no agreement claim in the Milestone 4 report and does not satisfy a §9.7 target by itself.
- No DSP parameter is fitted to C1-C6 (anti-goal). The gain law is fitted to the vendored gain-stage sweep only (write-up design §5b). The check of the gain law against that sweep is therefore a fit residual, and C3-C6 stay agreement checks.
- Fits already in this write-up are labelled where they occur. For example, the common-line load G_L is fitted to audio-circuits' full-node run at 1 kHz, and its 1 kHz stock cells are fit residuals ([`block-model.md`](block-model.md), "The correction sum").

## Direct/correction-path relative phase

Design record §4 ("Phase is an acceptance criterion") asks for a tolerance on direct-path vs. correction-path relative phase "over the characterised range", because the dB and timing targets do not test it.

**Does C2 cover it?** Over frequency, at small signal, yes:

- `relDeg` is the phase of the correction branch at pin 8 against its source tp33. tp33 is also the direct branch's source: the direct branch runs from tp33 through R541 to the summing node ([`block-model.md`](block-model.md)). So `relDeg` is the relative phase of the two paths before they meet.
- `argNOverDDeg` is the same relationship measured where it matters, at the sum: the correction contribution N against the direct contribution D at pin 4.
- Both carry approved tolerances over 20 Hz-20 kHz (±3 deg stock; ±2 deg studio trick from 252 Hz). `deltaDeg` shows why: it is the phase error that would move |T| by 0.5 dB, so the tolerance is tied to the dB targets.

**What it does not cover: phase at level.** C2 is a small-signal analysis. The gain element sits inside each band path, so under compression the correction path's phase may move with level; nothing in the vendored data measures by how much. No fixture measures relative phase at level. C4 bounds it only indirectly: a phase error large enough to move |T| by more than 0.5 dB fails C4's magnitude.

*Proposal* (pick one):

- **(a) Accept C2 plus C4.** C2 is the relative-phase criterion. Phase at level is covered only through C4's magnitude, and the report says so.
- **(b) Add an at-level phase check.** `argNOverDDeg` is measured at C4's levels (−50 to −10 dBV) with **±3 deg** stock and **±2 deg** studio trick, the C2 tolerances carried over. This needs an at-level C2 fixture from audio-circuits, requested and approved under that repo's rules.

(a) needs no new reference data; (b) tests directly what §4 names.

**Operator decision (2026-12-11): (a).** C2 is the relative-phase criterion, and phase at level is covered through C4's magnitude; the validation report says so. If the Task 9 plausibility check or a later model check shows the correction path's phase moving with level, (b) is requested from audio-circuits then, with that evidence.

# Plausibility of the block model against C1-C6

This section checks the analysis-only block model against the reference curves C1-C6 at their approved tolerances, and says where it fails, by how much, and which block the data points at.

**These are agreement checks, not fit residuals.** No block-model parameter was fitted or tuned to C1-C6.

- The gain law is fitted to the gain-stage sweep only ([`gain-law.md`](gain-law.md)).
- G_L is fitted to the Simulated full-node run (Task 6, [`block-model.md`](block-model.md), "The correction sum").
- Everything else is card values and the derivations of the earlier sections.

The failures below were not tuned away, and must not be.

Sources:

- The model: `tools/a-type-encoder-research/src/block-sim.ts`, `src/compressor-sim.ts`, `src/detector-step.ts`, `src/summing-network.ts` and `src/mna.ts`, on [`data/gain-law-fit.json`](data/gain-law-fit.json). Tested by `test/block-sim.test.ts` and `test/detector-step.test.ts`.
- The checks: `scripts/plausibility.ts`, with `src/plausibility-ac.ts` (C1, C2, C5), `src/plausibility-settled.ts` (C3, C4) and `src/plausibility-c6.ts` (C6).
- Every figure here is from [`data/plausibility-report.txt`](data/plausibility-report.txt), which lists every failing cell, every C6 cell, and the per-level error tables. The exception is the detector sensitivities, which are from [`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt) (`scripts/detector-sensitivity.ts`, variants in `src/detector-variants.ts`), the control-voltage comparison, which is from [`data/control-voltage-comparison.txt`](data/control-voltage-comparison.txt) (`scripts/control-voltage-comparison.ts`), and the detector-stages comparison, which is from [`data/detector-stages-comparison.txt`](data/detector-stages-comparison.txt) (`scripts/detector-stages-comparison.ts`).
- Fixtures: `tests/fixtures/a-type-encoder/reference/C1.json`-`C6.json`. Quantities and tolerances are as [`validation-method.md`](validation-method.md) defines them.

## The adopted model's scores (C++ lab)

Since 2026-12-16 the working model is the adopted model: this document's block model with the circuit-model detector **gain-corrected-exponential-all-with-elements** ([`detector.md`](detector.md), "The working model"; design [`2026-12-16-a-type-encoder-adopt-working-model-design.md`](../../superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md)). The C++ lab (`core/labs/a-type-encoder/`) scores it against C1-C6 with `tools/a-type-encoder-scoring/`, under the plan [`2026-12-16-a-type-encoder-cpp-scoring.md`](../../superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md). Every figure in this section is from [`data/adopted-model-scores.txt`](data/adopted-model-scores.txt) (C++ commit e05898c, 8 jobs, run time 468 s), unless it names another report. The rest of this document, from "How each curve is computed" on, is the TypeScript block model's scoring. It stays as the historical baseline.

**What was scored.** Every C1-C6 fixture cell, from runs of the C++ encoder: C1, C2 and C5 by rendered runs at 48 kHz; C3 and C4 by settled runs at 48 kHz; C6 at 48 kHz and at 64 samples per cycle. No parameter was fitted or tuned to C1-C6.

**Where the scoring departs from the TypeScript baseline** (the plan's list; the third is the operator's ruling of 2026-12-16):

- C1, C2 and C5 come from rendered runs under P10: −80 dBV, accepted when the −90 dBV run agrees within 0.01 dB, with amplitude and phase from a sine fit over the 20 whole cycles ending at the stop. The baseline used `smallSignal`, in the analog domain, where no band limit arises.
- P9 applies: cells above the 48 kHz band limit are reported, not judged, for C1-C5. The cut-offs are 12.20 kHz for C1, C3, C4 and C5, 13.00 kHz for C2 stock and 13.67 kHz for C2 studio trick. The baseline judged them. The report gives both counts.
- The C3 and C4 level is a band-limited measurement. The baseline used the 64-phase Catmull-Rom window. The report prints the Catmull-Rom figure for the same 20 cycles beside each cell.

For C1's magnitude and C3's gain, the verdict is the agreement-only count, over the stock and studio-trick cells (the direct path is internal correctness only, per validation-method.md). The count over every series is given beside it (operator, 2026-12-16).

**Summary, as the report gives it.** A blank cell means no P9 count applies.

| Criterion | Verdict | Judged cells within tolerance (P9) | Above the band limit, reported | Every cell judged (the baseline's convention) |
|---|---|---|---|---|
| C1 magnitude | **Pass** | agreement only 56/56; all series 84/84 | 6; 9 | 87/93 |
| C2 relDeg | **Fail** | 39/47 | 4 | 39/51 |
| C2 argNOverDDeg | **Fail** | 39/47 | 4 | 39/51 |
| C5 | **Pass** | 56/56 | 6 | 58/62 |
| C3 gain | **Pass** | agreement only 994/994; all series 1491/1491 | 142; 213 | 1557/1704 |
| C3 boost | **Pass** | 994/994 | 142 | 1041/1136 |
| C4 | **Pass** | 280/280 | 30 | 292/310 |
| C6, 48 kHz | **Fail** | 6/18 | | |
| C6, 64 samples per cycle | **Fail** | 7/18 | | |

No run was unsettled. With every cell judged, every failing C1, C3, C4 and C5 cell is above the band limit.

**Against the baseline, cell by cell where the formats allow.**

- **C2.** The baseline ([`data/plausibility-report.txt`](data/plausibility-report.txt), block model, `smallSignal`) failed 6 cells on each quantity, all studio trick, 251.8-796.2 Hz.
  - Shared: studio trick at 251.8, 317.0, 399.1, 502.4 and 632.5 Hz fails in both.
    - The relDeg error falls steadily, from −4.989 deg at 251.8 Hz to −2.401 deg at 632.5 Hz (−4.989, −4.361, −3.622, −2.956, −2.401).
    - The baseline's errors in the same cells are −5.036, −4.420, −3.697, −3.050 and −2.522 deg.
    - argNOverDDeg mirrors relDeg: from +4.987 to +2.403 deg here, against +5.034 to +2.524 deg in the baseline.
    - This failure is open question A16 ([`open-questions.md`](open-questions.md)).
  - Gone: studio trick at 796.2 Hz (baseline −2.107 deg on relDeg, +2.110 deg on argNOverDDeg) is within ±2 deg here.
  - New: three cells below the C2 cut-offs, which the baseline passed in the analog domain:
    - stock at 12619.1 Hz: relDeg +5.464 deg against ±3; argNOverDDeg −5.389;
    - studio trick at 10023.7 Hz: +3.503 deg against ±2; −3.457;
    - studio trick at 12619.1 Hz: +7.711 deg against ±2; −7.639.
  - Above the band limit (reported, not judged): stock and studio trick at 15886.6 and 20000.0 Hz. The largest is +45.947 deg, studio trick, 20000.0 Hz.
  - Hypothesis, not tested here: the three new cells come from the 48 kHz realisation, which a rendered run contains and `smallSignal` does not. [`filters.md`](filters.md) records that the realisation at 44.1/48 kHz meets the filter share only up to band limits of 11.6-17.9 kHz.
- **C3.** The earlier record of the adopted model is a TypeScript sensitivity run, stock gain only, with the Catmull-Rom window ([`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt); [`open-questions.md`](open-questions.md), A1). It gives 73 of 568 stock cells failing, 2 of 497 within the band limit. Its mean error is −0.319 / −0.481 / −0.472 / −0.393 dB at −45/−40/−35/−30 dBV, and its worst cell is stock 15000 Hz −38 dBV, −2.868 dB.
  - Here, no stock cell within the band limit fails.
  - The stock mean error over all frequencies is −0.152 / −0.314 / −0.305 / −0.226 dB at the same levels: 0.167 dB above the sensitivity run's at each of the four levels.
  - The same worst cell reads −1.739 dB. The Catmull-Rom figure printed beside it is −2.868 dB, the sensitivity run's value.
  - Of the 71 stock cells above the band limit, 71 fail by the Catmull-Rom figure and 39 by the band-limited level (the report lists each).
  - Within the band limit, the worst judged cell is stock 9000 Hz −39 dBV: −0.323 dB, with a Catmull-Rom figure of −0.507 dB.
  - Reading, not a finding: a uniform shift with level is what the change of measurement alone would give, because the Catmull-Rom under-read of a sine depends on its frequency, not its level.
- **C4.** No earlier score of the adopted model exists; the block model is the only baseline. Within the band limit, the block model failed 80 of 280 cells; here none fail. The worst judged cell is stock −40 dBV 10023.7 Hz: −0.328 dB, with a Catmull-Rom figure of −0.602 dB. That is the cell where the block model's worst within the band limit (−2.88 dB) lies.
- **C5 and C1.** The baseline passed both, 62 of 62 and 93 of 93, in the analog domain. Here both pass under P9. With every cell judged, C5 has 58 of 62 and C1 87 of 93, all the failures above the band limit.
- **C6 at 48 kHz.** In all 16 compared cells, the errors equal the TypeScript sensitivity run's for the same variant to the printed three decimals ([`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt), the per-cell table, "with the elements" column).
  - The two stock 5000 Hz up20/back cells, which print no value there, are this report's two mismatches: resolution-limited, t90 − t10 under 3 cycles.
  - So 6 of 18 within ±10% is shared with that run. The block-model baseline had 2 of 18.
- **C6 at 64 samples per cycle.** 7 of 18 here; the block-model baseline had 2 of 18. No adopted-model figure at this rate existed before.

**The C6 5 kHz errors.** These are the report's figures at 48 kHz and at 64 samples per cycle. "Cycles" is the error in cycles of the test frequency.

| Cell | 48 kHz | 64 samples per cycle |
|---|---|---|
| stock up10/away t10 | −18.406% (−36.799 cycles) | −18.924% |
| stock up10/back t10 | +13.604% | −14.252% |
| stock up10/back t90 | −8.874% (passes) | −12.806% (fails) |
| stock up20/away t10 | −43.384% (−1.196 cycles) | −43.384% |
| stock up20/away t90 | +28.157% (+5.167 cycles) | +26.720% |
| stock up20/back t10, t90 | mismatches (resolution-limited) | +0.362%, −2.325% (pass) |
| studio trick up10/away t10 | −21.238% (−48.243 cycles) | −21.642% |
| studio trick up20/away t10 | −43.285% (−1.830 cycles) | −42.328% |
| studio trick up20/away t90 | +67.243% (+15.640 cycles) | +65.727% (+15.287 cycles) |

The up20/away t10 errors near −43% are each under 2 cycles. The up10/away t10 errors are tens of cycles early, and the up20/away t90 errors are 5 to 16 cycles late. At 1 kHz the cells outside ±10% at 48 kHz are:

- stock up10/away t10 −14.303% and t90 −11.349%;
- stock up20/away t90 +18.032%.

Hypothesis, not tested here: the control path sets these times, and the known limits of design §2 are omissions in it (Qn09's collector side, Cn06's return through Qn06's emitter, the stand-in device models). Whether they account for these errors has not been tested.

## How each curve is computed

- **C1, C2 and C5: small signal.** `smallSignal` linearises the model at zero-signal bias in the analog domain, so no band limit arises.
  - C1 is pin 4 / pin 10 for every variant. Magnitude is judged for stock, studio trick and direct path; band-n series and phase are reported only.
  - C2: relDeg = arg(tp33 / pin 8), and argNOverDDeg = arg(N / D), with D = pin 4 with all bands off and N = T − D. Errors are wrapped into (−180°, 180°].
  - C5: boost = |pin 4 of the variant| − |pin 4 all-off|.
- **C3 and C4: settled runs** of `simulate` at 48 kHz (`src/settled-run.ts`).
  - The settling rule matches the fixture's: stops at 0.5, 1, 2 and 4 s, and two whole 20-cycle windows within 0.2%. A run still unsettled at 4 s is a mismatch.
  - Every boost comes from a matched all-off run at the same frequency and level, which is always generated: `c3Boost` throws if it is missing.
  - Cells above the input low-pass band limit at 48 kHz (12.20 kHz, as in [`filters.md`](filters.md) and the report) are judged, and are also counted with those cells reported but not judged. That second count follows the validation-method.md proposal, which the operator has not yet ruled on.
- **C6: step sequences.** Each step is its own run from rest: the first level from 0 to 2 s, the second from 2 to 6 s.
  - Measured with `perCycleEnvelope`, `afterDriveTimes` and `compareC6` (`src/c6-measure.ts`), against the eligible cells of `c6FixtureCells`. preSettled and settled come from the trace by the fixture's rule.
  - Run at 48 kHz and at exactly 64 samples per cycle (64 kHz for 1 kHz, 320 kHz for 5 kHz).

## Results

| Curve | Quantity | Result | Judged cells within tolerance | Worst error |
|---|---|---|---|---|
| C1 | pin 4 / pin 10 magnitude (±0.5 dB) | **Pass** | 93 / 93 | +0.357 dB (studio trick, 20 kHz) |
| C2 | relDeg (±2°) | **Fail** | 45 / 51 | −5.04° (studio trick, 251.8 Hz) |
| C2 | argNOverDDeg (±2°) | **Fail** | 45 / 51 | +5.03° (studio trick, 251.8 Hz) |
| C3 | static gain (±0.5 dB) | **Fail** | 1313 / 1704 | −5.19 dB (stock, 15 kHz, −42 dBV, above the band limit); −2.70 dB within it (studio trick, 9 kHz, −40 dBV) |
| C3 | boost (±0.5 dB) | **Fail** | 791 / 1136 | −2.65 dB within the band limit (studio trick, 3 kHz, −39 dBV) |
| C4 | gain at level (±0.5 dB) | **Fail** | 201 / 310 | Two runs above the band limit unsettled at 4 s (studio trick, 15.9 kHz); −2.88 dB within the band limit (stock, 10 kHz, −40 dBV) |
| C5 | small-signal boost (±0.5 dB) | **Pass** | 62 / 62 | −0.326 dB (studio trick, 1002 Hz) |
| C6 | afterDrive t10/t90, 48 kHz (±10%) | **Fail** | 2 / 18 | +164.6% (studio trick, 5 kHz, up20/away t90, +38.3 cycles) |
| C6 | afterDrive t10/t90, 64 samples per cycle (±10%) | **Fail** | 2 / 18 | +154.2% (the same cell, +35.9 cycles) |

With the above-band-limit cells reported but not judged:

- C3 gain: 250 of 1491 cells fail.
- C3 boost: 243 of 994 fail.
- C4: 80 of 280 fail.

So the C3 and C4 failures are not a band-limit effect.

### Where the failures are

**C2: studio trick, 251.8-796.2 Hz.**

- The error is +5.0° at 251.8 Hz, shrinking to 2.1° at 796.2 Hz, and within ±2° from 1002 Hz up. Stock passes at every frequency.
- relDeg and argNOverDDeg carry the same error with opposite sign, so it lies in the band-side signal (tp33, N), not in the direct branch. Two things confirm this:
  - C1's direct-path phase is within 0.8° there;
  - |N|/|T| agrees with the fixture within 0.06 dB at 251.8 Hz (−28.12 against −28.06 dB).
- So the band-side signal has the right size and the wrong phase.
- At these frequencies only bands 3 and 4 are on, both deep in their stop bands, and N is 15-28 dB below T.
- **Responsible block:** the band-side phase in the studio-trick configuration. The data cannot separate two candidates:
  - the band 3 / band 4 filter phase in their stop bands (Task 3, [`filters.md`](filters.md));
  - the line network's phase with only bands 3 and 4 loading it (G_L and C530 were fitted to the all-on full-node run: Task 6 carry item, "G_L phase checked by C2").

  The second is the more likely, since stock, where every band loads the line, passes. That is a judgement, not a measurement.

**C3 and C4: the onset of compression.** In the table below, error = acfx − fixture (dB). Means are over all of C3's stock frequencies, and the 1 kHz figures are from the stock series.

| Level (dBV) | Mean error | Worst error | 1 kHz, acfx | 1 kHz, fixture |
|---|---|---|---|---|
| −60 | −0.23 | −2.08 (15 kHz, above the band limit) | 14.34 | 14.20 |
| −45 | −1.46 | −3.55 | 12.20 | 14.20 |
| −40 | −2.29 | −4.90 | 9.53 | 11.21 |
| −35 | −1.80 | −4.00 | 7.36 | 8.66 |
| −30 | −1.28 | −3.17 | 5.66 | 6.62 |
| −20 | −0.42 | −1.72 | 4.69 | 4.62 |
| −10 | −0.18 | −0.87 | 4.48 | 4.44 |
| 0 | −0.19 | −0.66 | 4.51 | 4.53 |

- Below the threshold and well above it, the model agrees, as C1 and C5 already show at small signal.
- In between, it compresses too early: its compression curve sits about 3 dB lower in level than the fixture's. At 1 kHz the model reaches the fixture's −40 dBV boost (6.72 dB) near −43 dBV.
- The studio trick shows the same shape, with a −1.49 dB mean at −39 dBV.
- C4 repeats this at −40 and −30 dBV across frequency.
- **Responsible block:** the static transfer from input level to control voltage, which is the detector (Task 4, [`detector.md`](detector.md)), together with how that voltage meets the onset of the gain law.
  - The low-level gain is right, the high-level gain is right, and the gain law reproduces the sweep within 0.17 dB as a function of control voltage. What is wrong is how much control voltage a given level produces.
  - The candidates are the open Task 4 items:
    - (a) the finite detector-amplifier gain;
    - (b) the absolute offset between the rectifier's rest and the control voltage, which the mapping takes from the sweep's baseline;
    - the PWL diode thresholds at the reference currents.
  - **Sensitivities** (not scored, not adopted, not tuning). Each variant replaces Estimated detector elements, one at a time and combined, and reruns C3's 568 stock gain cells and C6 at 48 kHz, and probes the control voltage. This is option (c) of P8 ([`README.md`](README.md)). Every figure is from [`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt); the per-level and per-cell tables are there.

    | Detector variant | Stock cells failing (of 568) | Within the band limit (of 497) | Mean error at −45 / −40 / −35 / −30 dBV (dB) | C6 at 48 kHz within ±10% | Control voltage, stock, 1 kHz, −40 dBV, bands 1 / 2 / 3 / 4 (V) |
    |---|---|---|---|---|---|
    | block-model: PWL diodes, rectifier at 0.1 mA, ideal amplifier gain | 232 | 161 | −1.457 / −2.291 / −1.804 / −1.277 | 2 of 18 | 2.985860 / 3.477723 / 3.054281 / 2.962354 |
    | gain-corrected: amplifier gain −0.97 dB (Task 4 item a, Estimated), PWL diodes | 209 | 138 | −0.997 / −1.752 / −1.386 / −0.988 | 1 of 18 | 2.985345 / 3.461402 / 3.042802 / 2.961500 |
    | exponential-rectifier: rectifier diodes on the 1N914 junction law, ideal gain | 190 | 119 | −0.719 / −1.366 / −1.143 / −0.867 | 1 of 18 | 2.981246 / 3.449516 / 3.006160 / 2.954985 |
    | gain-corrected-exponential-rectifier: both of the above | 101 | 30 | −0.431 / −0.742 / −0.677 / −0.538 | 3 of 18 | 2.981194 / 3.434577 / 2.997917 / 2.954842 |
    | exponential-all: rectifier, pre-integrator pair and integrator diodes exponential (Dn07 on the SFD108 stand-in), ideal gain | 190 | 119 | −0.719 / −1.367 / −1.143 / −0.867 | 6 of 18 | 2.981246 / 3.449524 / 3.006161 / 2.954985 |
    | gain-corrected-exponential-all: the gain correction and every detector diode exponential | 101 | 30 | −0.431 / −0.742 / −0.677 / −0.538 | 7 of 18 | 2.981194 / 3.434584 / 2.997918 / 2.954842 |

    - Why the rectifier was tried: its PWL tangent is set at 0.1 mA, while the rest current through Rn35 is 0.686 µA (bands 1-2) and 1.306 µA (bands 3-4) ([`detector.md`](detector.md), "Rectifier"). At low drive, the onset region, the real diodes sit in their exponential knee.
    - Alone, the exponential rectifier moves the onset error about 0.9 dB toward the fixture at −40 dBV, more than the amplifier-gain correction (0.54 dB). Neither, alone, removes it.
    - Combined, they take the −40 dBV stock mean error to −0.742 dB, with 101 of 568 stock cells failing and 30 of 497 within the band limit. The worst stock cell is −3.217 dB (15 kHz, −39 dBV, above the band limit).
    - **An observation on the other diodes.** On C3 static gain, exponential-all is practically the same as exponential-rectifier: the same 190 and 119 failing cells. At the four tabulated levels (−45/−40/−35/−30 dBV) the mean errors differ only at −40 dBV, in the third decimal (−1.366 against −1.367 dB). The two gain-corrected variants are identical at all four. The per-level tables in the report do differ in the third decimal at many other levels across the range (of 71 levels, 23 differ for exponential-rectifier against exponential-all and 20 for the gain-corrected pair), by at most 0.002 dB in either the mean or the worst-case column. The exponential pre-integrator and integrator diodes move C6 instead: from 1 to 6 of 18 cells within ±10% without the gain correction, and from 3 to 7 of 18 with it.
    - On C6, the exponential rectifier alone shrinks the release errors (steps back: from +45 to +129% down to +6 to +47%), but does not fix attack: stock 1 kHz up10/away t10 goes from −40% to +31%, and the 20 dB steps away keep t90 errors of +72 to +137%. With every diode exponential and the gain correction, the steps back run from −7.443 to +22.791%, and the worst cell is +91.986% (studio trick, 5 kHz, up20/away t90).
    - Dn07's SFD108 law in the exponential-all variants is a stand-in model (audio-circuits `docs/cat22/devices.md`, "SFD108"). No claim about the detector's absolute threshold rests on it.
    - The control voltages are the model's control line at stock, 1 kHz, after 2 s: the mean over the last 100 ms. The report gives each one's change from the 100 ms before, and at −45 and −30 dBV as well as −40 dBV.
    - **Outcome against the P8 rule: a gap remains.** With gain-corrected-exponential-all, 30 of 497 stock C3 cells within the band limit still fail, and C6 at 48 kHz has only 7 of 18 judged cells within ±10%. So the next step the operator approved under P8 applies: the audio-circuits control-voltage request (b), at stock, 1 kHz, −45, −40 and −30 dBV, compared with the control voltages now in the report. The request is [`control-voltage-request.md`](control-voltage-request.md). Request (b) has since been answered and compared ("Control voltage against the card", below); what follows for A1 is the operator's call.
    - These results are diagnostics. No variant is adopted, none was chosen to fit C1-C6, and no figure here is a pass of C3 or C6.
  - Before request (b), no fixture recorded the control voltage, so the data could not separate the detector from the onset region of the gain law. A FET stage whose onset differs between the sweep's .op condition and the running loop would also show this way.
- Above the band limit (15 kHz, −60 dBV), a further −1.5 to −2.1 dB comes from the 48 kHz realisation near Nyquist. C1 at 15 kHz passes in the analog domain.

**C6: detector timing.** Both render rates fail the same cells (the worst is +164.6% at 48 kHz and +154.2% at 64 samples per cycle), so this is not a sampling effect.

- On steps away, the model starts sooner: t10 is −40 to −79%. It finishes later at 20 dB: t90 is +57 to +165%.
- On steps back (release), it is slower throughout: +45 to +129%.
- Only stock 1 kHz up10/away t90 (−5.9%) and up20/away t10 (+9.7%) pass.
- **Responsible block:** the detector's attack and release (Task 4, the pre-integrator and integrator networks).
  - The C3 offset feeds into this too: a step between −50 and −40 dBV straddles the onset, and the model's onset is about 3 dB off. So the start and end of each step sit at different points on the gain curve from the fixture's.
  - The timing error cannot be separated from that static error with this data.
  - As sensitivities (above; not adopted), exponential detector diodes change C6 more than C3: with every diode exponential, 6 of 18 cells are within ±10%, and 7 of 18 with the gain correction as well. The exponential rectifier alone gives 1 of 18, so the change comes with the pre-integrator and integrator diodes. C6 still fails with every variant.

### Model behaviour reported for completeness

- **Loop solve.** The per-sample loop solve takes 3 iterations per sample below the threshold, and at most 16 in a sample at 9.5 dBV (report, "Loop solve").
- **Unsettled runs.** Two C4 runs, studio trick at 15.9 kHz and −50/−40 dBV, are unsettled at 4 s (0.56-0.61% change). They are scored as mismatches.

## What this means: the hybrid fallback goes to the operator

**The block model, as built from Tasks 3, 4 and 6 and the gain law fitted to the sweep, does not meet C3, C4 or C6, and misses C2 in one region.** It meets C1 and C5. The plan's rule applies: the hybrid fallback of the design record §3 is put to the operator now.

That fallback is:

- block filters and summing;
- a circuit model for the detector and the FET stage only.

What the data says, to inform that choice:

- **The linear part is sound in the analog domain.** C1 and C5 pass (worst 0.36 dB and 0.33 dB against 0.5 dB). Both are `smallSignal` results with no digital realisation in them, and no rendered C1 has been run. At 20 kHz the analog model already uses 0.357 of C1's 0.5 dB, so the realisation has only 0.143 dB there ([`filters.md`](filters.md), "Error budget"). Above and below the threshold, the large-signal gain agrees within about 0.2 dB in band. The filters, summing and direct path are not what fails, apart from the C2 studio-trick phase.
- **The failing part is exactly the part the hybrid would replace:** the detector and its meeting with the FET stage.
  - The current detector is already a piecewise-linear circuit model, not a block abstraction. So the hybrid's gain would come from what it adds:
    - exponential diodes in place of PWL at reference currents. For the rectifier alone this was tried as a sensitivity (above): it moves the −40 dBV onset error from −2.29 to −1.37 dB;
    - the detector amplifier's finite gain and real operating point;
    - the FET stage as a device (the Qn06/Cn06 gate feed, the series term the law had to invent, the level dependence the law leaves out), in place of a static law fitted at .op.
  - It is not established that the hybrid would close the 3 dB onset offset. That needs the control-line voltage from audio-circuits at a C3 cell, to tell the detector from the FET stage.
- **A diagnostic before committing to the hybrid** (proposed): ask audio-circuits for V(control) at a few C3 cells, for example 1 kHz at −45, −40 and −30 dBV, stock. With that:
  - if the model's control voltage matches, the gain law's onset under a running loop is at fault;
  - if not, the detector is.

  This uses no new fixture as tuning data; it localises the fault.

**Operator decisions requested:**

1. Proceed to the hybrid (design §3 fallback); or first request the control-voltage diagnostic from audio-circuits; or first run the in-acfx diagnostics further (the exponential rectifier with the amplifier-gain correction, and the remaining PWL diodes made exponential), as sensitivities, to see how much of the onset offset the detector's Estimated diodes and gain account for before choosing.
2. Rule on the 48 kHz band-limit proposal: the 213 above-limit C3 gain cells, the 142 boost cells and the 30 C4 cells are reported both ways here.

Both are now decided ([`README.md`](README.md), P8 and P9). Under P8, option (c) was run first; it leaves a gap ("Sensitivities", above), so the control-voltage request (b) is the next step. Request (b) has since been answered and compared ("Control voltage against the card", below); what follows for A1 is the operator's call.

## Control voltage against the card

The card's control voltage, from audio-circuits at `dc68c49d10bc104565968b3238c6208c885b3afe` in answer to request (b), is vendored at `tests/fixtures/a-type-encoder/control-voltage/` ([`control-voltage.json`](../../../tests/fixtures/a-type-encoder/control-voltage/control-voltage.json); provenance in [`VENDORED.md`](../../../tests/fixtures/a-type-encoder/control-voltage/VENDORED.md)) as a diagnostic fixture: not fitting data, not an acceptance curve. The model's control voltage is set beside it under each of the six detector variants, at stock, 1 kHz, −45, −40 and −30 dBV, in [`data/control-voltage-comparison.txt`](data/control-voltage-comparison.txt) (model fingerprint 077f13213db8e0f0; the report also carries the six variants with the detector elements, "Detector elements against the card", below). Every figure here is from that report.

- **The rules.** Decision 3 of the operator-approved plan, quoted in the report. They are **screening thresholds**: they sort outcomes for reading, and none is a measured uncertainty of these nodes. The 1 mV figure is the circuit's own settling scale, the 0.5 dB figure is C3's tolerance on total encoder gain, and the 10% figure is C6's tolerance on timing. Cells within ±50% of a threshold are marked "near the boundary" in the report.
- **The loop is closed**, so a reading supports or weakens a hypothesis; it does not find a cause.

**(i) Baseline.** The gain law's baselineControlV minus the card's zero-signal mean is +0.0000 mV in all four bands (the vendored control-voltage.md prints the zero-signal mean minus the unforced .op as -7.34e-12, -1.37e-10, -7.24e-11 and -6.24e-11 V in bands 1 to 4 (its sign: zero-signal minus .op, the reverse of (i)'s)): (i) agrees. It is the same for every variant. The model's rest is mapped onto baselineControlV by construction ([`gain-law.md`](gain-law.md), "Composition"), and baselineControlV is the card's own unforced operating point (the first row of the card's gain-stage sweep). So (i) compares two card results, the sweep's held .op and the zero-signal transient mean: it tests A3's mapping assumption card against card, and says nothing about the model's detector rest. The reading "weakens A3's mapping assumption" does not apply.

**(iii) The gain law at the card's own operating point.** The law's gain at the card's mean control voltage and compressor input level, minus the card's compressor gain. It is computed from the card's columns only, so it is the same for every variant. **It is an operating-point proxy, not an isolation of the gain law**: the open-loop law at the mean control voltage need not reproduce a closed-loop RMS ratio, since the control voltage ripples and is correlated with the audio.

- It does not agree in three cells: −45 dBV band 1 (+1.0790 dB), −45 dBV band 4 (+0.7400 dB, near the boundary) and −40 dBV band 1 (+0.5998 dB, near the boundary). The law's ripple spread is +0.0000 dB in each, under 0.25 dB, so the reading is "supports the gain law in the running loop as a cause".
- A 0 dB ripple spread passes trivially: the law is flat below its knee across the whole ripple, so the test is not measuring a small spread.
- The other nine cells agree. The largest residual among them is +0.4117 dB (−40 dBV band 4, near the boundary). Band 2's ripple spread is +0.5586 dB at −40 dBV and +0.3129 dB at −30 dBV (near the boundary); its residuals there agree (+0.0266 and −0.0203 dB).

**(iv) Compressor input level.** The running model's level at each compressor input agrees with the card's in every cell under every variant: model minus card is +0.0680 to +0.1638 dB, the same for all six variants. The reading "supports the level path ahead of the compressor" applies nowhere. The analog design's level is a separate diagnostic in the report and scores nothing.

**(ii) Rise.** Every cell is eligible under decision 2's rule (excluded 0 of 12 for each variant). The gain effect is the law's gain change, at the card's input level and mean control voltage, from the rise difference; positive means the model loses gain relative to the card. The gain law is flat below a control-voltage knee, so many gain effects are exactly 0 dB: that is the law's result, not a measured agreement. Here every gain effect outside band 2 is +0.0000 dB.

| Detector variant | (ii) agrees (of 12 eligible) | Band 2 gain effect at −45 / −40 / −30 dBV (dB) | "Supports the detector, under this variant, as a cause of A1" | No reading applies |
|---|---|---|---|---|
| block-model | 0 | +2.8430 / +2.7774 / +2.3354 | every cell except the three (iii) cells | none |
| gain-corrected | 2 | +2.0531 / +2.0160 / +1.6057 | as block-model, except band 2 at −45 and −40 dBV | band 2 at −45 and −40 dBV |
| exponential-rectifier | 8 | +1.3003 / +1.4232 / +1.3363 | band 3 at every level; band 4 at −30 dBV | band 2 at every level; band 4 at −40 dBV; band 1 at −30 dBV |
| gain-corrected-exponential-rectifier | 9 | +0.4738 / +0.6255 / +0.5747 | band 3 at every level | band 2 at every level; band 4 at −40 and −30 dBV; band 1 at −30 dBV |
| exponential-all | 8 | +1.3007 / +1.4236 / +1.3369 | band 3 at every level; band 4 at −30 dBV | band 2 at every level; band 4 at −40 dBV; band 1 at −30 dBV |
| gain-corrected-exponential-all | 9 | +0.4742 / +0.6259 / +0.5752 | band 3 at every level | band 2 at every level; band 4 at −40 and −30 dBV; band 1 at −30 dBV |

- In the three (iii) cells every variant reads "supports the gain law in the running loop as a cause" instead.
- Every rise difference is positive: in every cell of every variant the model's rise is larger than the card's.
- Band 3 does not agree under any variant: the ratio model/card is 3.6442, 2.5814 and 1.7160 at −45, −40 and −30 dBV under block-model, and 1.1405, 1.1274 and 1.1119 (each near the boundary) under gain-corrected-exponential-rectifier. Its gain effects are +0.0000 dB.
- Band 2's gain effects sit beside A1's offset of about 2-3 dB, as decision 3 sets them: (ii)'s gain effect and (iii)'s residual are both in dB.
- No cell reads "weakens" or "unresolved".

These are readings of the outcomes under the approved rules, not a cause found. No variant is adopted, and nothing is fitted or tuned from them. What follows for A1 is the operator's call ([`open-questions.md`](open-questions.md), A1-A3, "Since compared").

## Detector stages against the card

The card's detector stages, from audio-circuits at `d751e113212453b7effe0f859d7a99626db6462b` in answer to the detector-stages request ([`detector-stages-request.md`](detector-stages-request.md)), are vendored at `tests/fixtures/a-type-encoder/detector-stages/` ([`detector-stages.json`](../../../tests/fixtures/a-type-encoder/detector-stages/detector-stages.json) and its traces; provenance in [`VENDORED.md`](../../../tests/fixtures/a-type-encoder/detector-stages/VENDORED.md)) as a diagnostic fixture: not fitting data, not an acceptance curve. The model's detector stages are set beside the card's in [`data/detector-stages-comparison.txt`](data/detector-stages-comparison.txt) (model fingerprint 077f13213db8e0f0; the report also carries the detector elements, "Detector elements against the card", below), at 1 kHz, −45, −40 and −30 dBV, per band, two ways:

- **(R) Open-loop replay.** Each model stage is driven by the card's own input to that stage, from the traces, repeated for 2 s at 64 kHz, and read over the last 100 cycles. R1 is the amplifier gain, R2 the rectifier and pre-integrator (one stage in the model), R3 the follower and integrator.
- **(C) Closed loop.** The running model at 48 kHz for 2 s from rest, over the last 100 ms, under each of the six detector variants. The loop is closed, so every stage sees the compressor output the whole loop sets.

Every figure here is from that report.

- **The rules.** Decision 4 of the operator-approved plan ([`2026-12-13-a-type-encoder-detector-stages-comparison.md`](../../superpowers/plans/2026-12-13-a-type-encoder-detector-stages-comparison.md)), quoted in the report. They are **screening thresholds**: they sort outcomes for reading, and none is a measured uncertainty of these nodes.
  - Each stage difference, model minus card, is carried to the control line at the card's own later transfer ratios, and turned into a gain effect in dB by the gain law at the card's operating point (positive: the model loses gain relative to the card).
  - A stage agrees when its gain effect is at most 0.25 dB; a gain agrees within ±0.25 dB; a Thevenin mix level within 0.5 dB. Rows within ±50% of a threshold are marked "near the boundary".
- **Eligibility and discrimination.** No row is excluded in R1, R2 or (C). A row gives a reading only when it is discriminating: the gain law is not flat over the row's own line-equivalent difference, and the card's rise is at least 10 mV. R1's gains, and (C)'s Thevenin mix and running gain, are not subject to the discriminating rule. Among the rows that are (R2, and (C)'s rises and rectifier efficiency), only band 2 gives discriminating rows. Elsewhere the law is flat (+0.0000 dB) or the card's rise is under 10 mV; that is the law's result, not a measured agreement.
- **Readings** support or weaken a hypothesis, or state a departure below the card; they do not find a cause.

**(R1) Amplifier gain.** The card's Thevenin gain is the AC RMS of each splitter output over the AC RMS of the Thevenin mix w_in·compressorInput + w_out·compressorOutput, over the traces' 20 cycles. In every band and level, from both splitter outputs, it agrees with the corrected gain (21.2886 dB) and not with the ideal (22.2586 dB):

- the card's gain is 21.1199 to 21.1265 dB from the emitter and 21.0924 to 21.0992 dB from the collector;
- the ideal gain is +1.1321 to +1.1663 dB above it (does not agree), the corrected gain +0.1621 to +0.1963 dB (agrees, each near the boundary);
- every R1 reading is "the card's gain agrees with the corrected".

The fixture's ampGainEmitterDb (45.4584 to 45.5243 dB) is taken against Cn07's + plate, a node near Qn07's virtual ground, so it is a different quantity, reported unscored. Qn07's zero-signal operating point, unscored and the same in every band: the card's collector at 4.4370 V and 1.0009 mA, the model's (`amplifierOperatingPoint`) at 4.3779 V and 1.0234 mA; model minus card −59.0375 mV (−1.33 %) and +22.54 µA (+2.25 %).

**(R2) The rectifier stage as modelled** (law, with Cn08/Cn09 and Rn33/Rn34 omitted). The drive is the card's splitter outputs, AC only, a = (emitter − collector)/2; in band 2 its common mode is 0.21-0.22 % of a's AC RMS. Gain effects in band 2, tp67 / tp66:

| Law | −45 dBV (dB) | −40 dBV (dB) | −30 dBV (dB) | Readings |
|---|---|---|---|---|
| pwl | +5.9359 / +5.9907 | +4.8749 / +4.9216 | +2.7650 / +2.8004 | "supports the rectifier stage as modelled, under this law, as a source of the excess" at every level |
| exponential-rectifier | +0.0000 / +0.0000 | +0.2975 / +0.3574 | +0.2105 / +0.2499 | not discriminating at −45 dBV; "supports ..." at −40 dBV; "weakens the rectifier stage as modelled, under this law, as a source of the excess" at −30 dBV |
| exponential-rectifier-and-pre | +0.0000 / +0.0000 | +0.2986 / +0.3586 | +0.2112 / +0.2508 | not discriminating at −45 dBV; "supports ..." at −40 dBV; at −30 dBV tp67 "weakens ...", tp66 "supports ..." |

- At −40 dBV the card's tp67 rise is 461.8987 mV; the model's is 572.4206 mV under pwl, 467.2315 mV under exponential-rectifier and 467.2504 mV under exponential-rectifier-and-pre.
- Every exponential-law row in band 2 at −40 and −30 dBV is near the boundary. No row reads "departs below the card".
- Each tp66 row includes the Qn09 base-current omission (R3): +0.0000, +0.0609 and +0.0398 dB at −45, −40 and −30 dBV.
- The anode-bias drop the model omits is printed beside each row, unscored. Its zero-signal value is 2.7234 mV in bands 1-2 and 4.7778 mV in bands 3-4, and it cancels in every rise, so the gain effect carries the increment: in band 2 +2.5505, +2.9874 and +4.3880 mV, with gain effects +0.0000, +0.1677 (near the boundary) and +0.1107 dB.

**(R3) Follower and integrator: model omissions, sized by the card.** In the model these stages have unity DC transfer by construction. R3 gives no readings: each omission's gain effect is a size beside the 0.25 dB screen, not a verdict. In band 2:

| Omission | Card transfer at −45 / −40 / −30 dBV | Gain effect at −45 / −40 / −30 dBV (dB) |
|---|---|---|
| Qn09's base current (tp66/tp67) | 0.997661 / 0.997669 / 0.997692 | +0.0000 / +0.0609 / +0.0398 |
| The follower's Vbe rising with current (tp65/tp66) | 0.976179 / 0.976791 / 0.978506 | +0.0448 / +0.6031 / +0.3713 (near the boundary) |
| The control-line leak (line/tp65; detector.md predicts 0.983) | 0.983318 / 0.983453 / 0.983601 | +0.0000 / +0.4307 / +0.2831 (near the boundary) |

- Outside band 2 every omission's gain effect is +0.0000 dB.
- The integrator replay feeds the card's follower trace to the model's integrator. It is stable under both diode laws, and Qn09 is cut off in 0 of 128000 samples. The line's mean is not scored: it is the control-line leak.
- In band 2 at −40 dBV the replayed line's ripple is 0.0677 mV peak-to-peak (pwl) and 0.0684 mV (exponential), with a 2 kHz component of 0.0322 and 0.0325 mV. The card's control ripple there is 9.4555 mV peak-to-peak, 4.7242 mV at 1 kHz and 0.0457 mV at 2 kHz. The report notes (operator, 2026-12-14) that the card's control ripple is almost all at 1 kHz, which a full-wave rectifier through an RC integrator cannot produce, so it arrives by another path.
- Follower traces whose seam departs by more than 1% are flagged "trace seam" and reported, not excluded; in band 2 that is −45 dBV (2.10 %) and −30 dBV (23.96 %).

**(C) Closed loop.** Only the rectifier efficiency reads: tp67's rise over the drive's AC RMS, beside the card's rectifier rise over a's AC RMS (in band 2, 0.925971, 0.948176 and 0.996370 at −45, −40 and −30 dBV). The rises, the Thevenin mix and the running gain are reported, not read. The running gain is the variant's gain by definition (drive = gain·mix), so it repeats R1. The ratios tp66/tp67, tp65/tp66 and line/tp65 are 1 in the model by construction and give no reading: each is R3's omission, sized there.

| Detector variant | Rectifier efficiency gain effect, band 2, −45 / −40 / −30 dBV (dB) | Reading | Thevenin mix, band 2, model minus card, −45 / −40 / −30 dBV (dB; reported, not read) |
|---|---|---|---|
| block-model | +5.8365 / +4.8132 / +2.7545 | "supports rectifier efficiency, under this variant, as a source of the excess" at every level | −2.5356 / −2.3539 / −1.7400 |
| gain-corrected | +5.8193 / +4.7979 / +2.7417 | "supports ..." at every level | −1.7966 / −1.6674 / −1.1626 |
| exponential-rectifier | +0.0000 / +0.3104 / +0.2670 | not discriminating at −45 dBV; "supports ..." at −40 and −30 dBV (near the boundary) | −1.0885 / −1.1290 / −0.9469 |
| gain-corrected-exponential-rectifier | +0.0000 / +0.1885 / +0.1747 | not discriminating at −45 dBV; "weakens rectifier efficiency, under this variant, as a source of the excess" at −40 and −30 dBV (near the boundary) | −0.3071 / −0.3994 / −0.3300 |
| exponential-all | +0.0000 / +0.3113 / +0.2676 | as exponential-rectifier | −1.0889 / −1.1294 / −0.9473 |
| gain-corrected-exponential-all | +0.0000 / +0.1893 / +0.1753 | as gain-corrected-exponential-rectifier | −0.3074 / −0.3997 / −0.3304 |

- No row reads "departs below the card".
- The (C) control-line means equal the control-voltage comparison's model means to the printed digits (144 of 144, for all twelve variants).

These are readings of the outcomes under the approved rules, not a cause found. No variant is adopted, and nothing is fitted or tuned from them. What follows for A1 and A2 is the operator's call ([`open-questions.md`](open-questions.md), A1-A3, "Since compared (detector stages)").

## Detector elements against the card

The detector-stages comparison sized four elements the model left out. The plan [`2026-12-14-a-type-encoder-detector-elements.md`](../../superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md) (design [`2026-12-14-a-type-encoder-detector-omissions-design.md`](../../superpowers/specs/2026-12-14-a-type-encoder-detector-omissions-design.md)) adds them to the research model as six new detector variants, one per existing variant, each with its base's diode laws:

- the control-line leak (Rn10 + Rn11 ∥ Rn12 to ground);
- Qn09's Vbe rising with current, on the BC169 stand-in's law (`BC169.IS`, `BC169.NF`);
- Qn09's base current, with the stand-in's recombination term (`BC169.ISE`, `BC169.NE`; decision 2(b));
- the two-anode rectifier with its bias path (Rn33/Rn34 through Cn08/Cn09).

Each variant solves its own zero-signal rest per band and diode law, maps it onto the gain law's baselineControlV, and applies the elements to departures from that rest. The variants are sensitivities: not scored, not adopted, and nothing is fitted or tuned from them. The rest placement is in every comparison of a counterpart with its base: as decision 4(a) requires, each counterpart's difference from its base includes the rest placement as well as the elements (in band 2, Qn09's solved rest current is 19.0339 µA under pwl and 25.0499 µA under exponential-rectifier (25.0501 µA under exponential-all), against the 22.6316 µA the base variants imply). The block model and the six existing variants are unchanged: in the regenerated reports, only the fingerprint, run-time and reworded lines differ for them.

The three comparisons were rerun under all twelve variants, at model fingerprint 077f13213db8e0f0:

- [`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt) (C3 stock gain and C6 at 48 kHz);
- [`data/control-voltage-comparison.txt`](data/control-voltage-comparison.txt);
- [`data/detector-stages-comparison.txt`](data/detector-stages-comparison.txt).

Every figure here is from those reports.

- **The rules.** They are those of the two sections above, unchanged: decision 3 of the control-voltage plan, and decisions 3 and 4 of the detector-stages plan. The elements plan's operator-approved decisions 4(b), 8-11 and 17 (2026-12-14) are quoted in the detector-stages report and set where a row now reads:
  - R2 runs under three rectifier configurations and two forms (decision 8);
  - R3 under the elements reads by the 0.25 dB stage rule (decision 10);
  - under the six new variants, (C)'s three transfer ratios read as the rectifier efficiency does (decision 9);
  - duplicate R2 rows are printed but counted once (decision 17);
  - the rest diagnostic (decision 11), the tested anode-bias increment, the loading effect and the rest-only controls (decision 4(b)) are unscored and give no reading.

  These are screening thresholds, as above.
- **Readings** support or weaken a hypothesis, or state a departure below the card. None finds a cause.

**The rest (decision 11; a diagnostic, no reading).** In band 2 the solved absolute rest of the line is 2.767413 V under the PWL law, 2.976306 V under exponential-rectifier and 2.976806 V under exponential-all. The card's zero-signal control mean is 2.980979 V. Qn09's solved rest current is 19.0339 µA (pwl) and 25.0499 µA (exponential-rectifier), beside the 22.6316 µA the base variants imply. The cut-off margin is 644.4980 and 857.0253 mV, beside the base's 809.9126 mV. d₀ (tp65 − line) is 48.1508 and 51.7854 mV, beside the card's tp65 − line of 51.3588 mV. Each anode's drop is 1.3294 and 2.7668 mV, beside the parent's card-side estimate of 2.7234 mV. The rest is mapped onto baselineControlV, so it enters no reading.

**C3 sensitivity and C6** (rules unchanged; not scored). Each base beside its counterpart with the elements:

| Base variant | Stock C3 failing within the band limit, of 497: base / with the elements | Stock mean error at −40 dBV (dB): base / with the elements | C6 at 48 kHz, judged cells within ±10%, of 18: base / with the elements |
|---|---|---|---|
| block-model | 161 / 149 | −2.291 / −1.973 | 2 / 2 |
| gain-corrected | 138 / 111 | −1.752 / −1.418 | 1 / 1 |
| exponential-rectifier | 119 / 80 | −1.366 / −1.101 | 1 / 3 |
| gain-corrected-exponential-rectifier | 30 / 2 | −0.742 / −0.479 | 3 / 5 |
| exponential-all | 119 / 81 | −1.367 / −1.104 | 6 / 4 |
| gain-corrected-exponential-all | 30 / 2 | −0.742 / −0.481 | 7 / 6 |

- Against its base, each counterpart's stock mean error moves toward zero at every level: by +0.112 to +0.334 dB. The change includes the rest placement.
- It stays negative. The fewest failures are 73 of 568 stock cells (gain-corrected-exponential-rectifier-with-elements and gain-corrected-exponential-all-with-elements), with 2 of 497 within the band limit. C6 fails under every variant.

**Control voltage** (decision 3; (i) and (iii) do not depend on the variant).

- (iv) agrees in every cell under all twelve variants: model minus card is +0.0680 to +0.1638 dB.
- (ii) every cell is eligible. Every difference is positive: in every cell of every variant the model's rise is larger than the card's.

| Base variant | (ii) agrees, of 12 eligible: base / with the elements | Band 2 gain effect with the elements, −45 / −40 / −30 dBV (dB) |
|---|---|---|
| block-model | 0 / 1 | +2.3565 / +2.3192 / +1.9296 |
| gain-corrected | 2 / 3 | +1.5608 / +1.5525 / +1.1960 |
| exponential-rectifier | 8 / 8 | +0.9570 / +1.0910 / +1.0201 |
| gain-corrected-exponential-rectifier | 9 / 12 | +0.1282 / +0.2913 / +0.2573 |
| exponential-all | 8 / 8 | +0.9606 / +1.0948 / +1.0250 |
| gain-corrected-exponential-all | 9 / 12 | +0.1318 / +0.2950 / +0.2620 |

- Under gain-corrected-exponential-rectifier-with-elements, band 3 now agrees: the ratio is 1.0785, 1.0643 and 1.0485 at −45, −40 and −30 dBV, the first two near the boundary. Under gain-corrected-exponential-all-with-elements it is 1.0788, 1.0646 and 1.0489.
- Readings:
  - Under those two counterparts, every cell outside the three (iii) cells reads "no reading applies". No cell reads "supports the detector, under this variant, as a cause of A1".
  - Under exponential-rectifier-with-elements and exponential-all-with-elements, the readings are their bases'.
  - Under block-model-with-elements, −40 dBV band 2 reads "no reading applies"; the rest are as block-model.
  - Under gain-corrected-with-elements, band 2 reads "no reading applies" at all three levels; the rest are as gain-corrected.
- No cell reads "weakens" or "unresolved".

**(R2) The rectifier stage under the configurations** (decision 8). The configurations are:

- single source: |a| behind r_02, the parent's;
- two diodes: two diodes on ideal anodes at 3.8 V ± a;
- two diodes with the bias path.

Each runs isolated (Qn09 absent) and loaded (Qn09 with its base current, the integrator and the leak). Under the exponential laws, configurations 1 and 2 are one circuit. Gain effects in band 2, tp67 at −40 / −30 dBV:

| Law | Single source, loaded | Two diodes, isolated / loaded | Two diodes with the bias path, isolated / loaded | Readings |
|---|---|---|---|---|
| pwl | +4.6065 / +2.5976 | +4.8701 / +2.7623; +4.6004 / +2.5942 | +4.7592 / +2.6776; +4.4815 / +2.5031 | "supports the rectifier stage as modelled, under this law, as a source of the excess" in every configuration and form, at every level |
| exponential-rectifier | +0.1515 / +0.1146 | the single-source rows (one circuit) | +0.1558 / +0.1164; −0.0012 / +0.0138 | "weakens the rectifier stage as modelled, under this law, as a source of the excess" in every row outside the configuration-1 isolated (parent) rows and their configuration-2 duplicates |
| exponential-rectifier-and-pre | +0.1527 / +0.1155 | the single-source rows (one circuit) | +0.1568 / +0.1171; +0.0000 / +0.0146 | as exponential-rectifier |

- The counts are of distinct circuits (decision 17): configuration-1 isolated rows are "already counted in the parent R2 table", and the exponential configuration-2 rows are "same circuit as configuration 1, not counted again". Under pwl each counted table agrees in 0 of 6 discriminating rows; under each exponential law, in 4 of 4.
- No row reads "departs below the card".
- **The tested anode-bias increment** (unscored; configuration 3's tp67 rise less configuration 2's) in band 2 at −40 dBV:
  - pwl: −3.1479 mV isolated (−0.1798 dB) and −3.2856 mV loaded (−0.1877 dB);
  - exponential-rectifier: −2.5604 mV isolated (−0.1460 dB) and −2.7171 mV loaded (−0.1550 dB).

  The parent's card-side estimate, as the tp67 rise change it predicts, is −2.9874 mV (−0.1706 dB). Each is near the boundary.
- **The loading effect** (unscored; loaded less isolated) at tp67 in band 2 at −40 dBV is −7.5657 mV (−0.4376 dB) for pwl single source, and −2.6366 mV (−0.1504 dB, near the boundary) for exponential-rectifier single source.

**(R3) The follower and integrator under the elements** (decision 10). The card's pre-integrator trace drives Qn09, the integrator and the leak. The report states that R3 tests the follower's Vbe law and the leak, not the base-current omission, which is read only through R2-loaded and (C). The pre-integrator trace's seam excludes bands 1 and 4 at every level, and band 2 at −45 and −30 dBV. Band 3 is eligible but not discriminating (eligible 8 of 24 rows per law). So −40 dBV in band 2 is the one band-2 cell the seam does not exclude, and the one discriminating cell. There, every row reads "weakens the follower and integrator as modelled with the elements, under this law, as a source of the excess":

- pwl: tp65 −0.1422 dB and the line −0.1571 dB, each near the boundary;
- exponential-rectifier: +0.0067 and −0.0081 dB;
- exponential-all: +0.0067 and +0.0060 dB.

Qn09 is cut off in 0 of 128000 samples. Descriptive only, at −40 dBV: the model's tp65/tp66 is 0.971517 (pwl) and 0.977039 (exponential-rectifier) against the card's 0.976791; its line/tp65 is 0.982898 (pwl and exponential-rectifier) and 0.983427 (exponential-all) against the card's 0.983453.

**(C) Closed loop under the counterparts** (decision 9). Each base is followed by its rest-only control (decision 4(b)), whose eb is placed by the solved rest.

- The base-to-rest-only step is +0.0000 mV in every band 2 line rise. The report states that this step is exactly zero while Qn09 never cuts off, because eb enters only the cut-off check: that is by construction, not a finding. By decision 4(b)'s labels the whole base-to-counterpart difference therefore falls in the rest-only-to-counterpart step ("the elements"). But the control cannot respond to the rest placement, so it does not separate the two: as decision 4(a) requires, each counterpart's difference from its base includes the rest placement (Qn09 at 19.0339 and 25.0499 µA against the implied 22.6316 µA). In the line rise at band 2, −40 dBV, that difference is −9.9685 mV (block-model), −9.3512 (gain-corrected), −6.3639 (exponential-rectifier), −5.9185 (gain-corrected-exponential-rectifier), −6.3003 (exponential-all) and −5.8604 mV (gain-corrected-exponential-all).
- At −40 and −30 dBV, every ratio row (tp66/tp67, tp65/tp66, line/tp65) under every counterpart reads "weakens <ratio>, under this variant, as a source of the excess". The largest in size is tp65/tp66 under the two PWL counterparts at −40 dBV (−0.1256 and −0.1312 dB, near the boundary). At −45 dBV they are not discriminating.

| Variant with the elements | Rectifier efficiency gain effect, band 2, −45 / −40 / −30 dBV (dB) | Reading | Line rise gain effect, base → with the elements, −45 / −40 / −30 dBV (dB; reported, not read) |
|---|---|---|---|
| block-model-with-elements | +5.3539 / +4.4155 / +2.4870 | "supports rectifier efficiency, under this variant, as a source of the excess" at every level | +2.8430 / +2.7774 / +2.3354 → +2.3565 / +2.3192 / +1.9296 |
| gain-corrected-with-elements | +5.3338 / +4.3974 / +2.4720 | "supports ..." at every level | +2.0531 / +2.0160 / +1.6057 → +1.5608 / +1.5525 / +1.1960 |
| exponential-rectifier-with-elements | +0.0000 / +0.1632 / +0.1357 | not discriminating at −45 dBV; "weakens rectifier efficiency, under this variant, as a source of the excess" at −40 and −30 dBV (near the boundary), where its base reads "supports ..." | +1.3003 / +1.4232 / +1.3363 → +0.9570 / +1.0910 / +1.0201 |
| gain-corrected-exponential-rectifier-with-elements | +0.0000 / +0.0452 / +0.0460 | not discriminating at −45 dBV; "weakens ..." at −40 and −30 dBV | +0.4738 / +0.6255 / +0.5747 → +0.1282 / +0.2913 / +0.2573 |
| exponential-all-with-elements | +0.0000 / +0.1627 / +0.1355 | as exponential-rectifier-with-elements; its base reads "supports ..." | +1.3007 / +1.4236 / +1.3369 → +0.9606 / +1.0948 / +1.0250 |
| gain-corrected-exponential-all-with-elements | +0.0000 / +0.0447 / +0.0458 | as gain-corrected-exponential-rectifier-with-elements | +0.4742 / +0.6259 / +0.5752 → +0.1318 / +0.2950 / +0.2620 |

- No (C) row reads "departs below the card".
- The (C) control-line means equal the control-voltage comparison's model means to the printed digits, for all twelve variants (144 of 144).

**Numerical uncertainty** (decision 13; unscored). The elements detector's discretisation error at 48 kHz, at 1 kHz in bands 2 and 3, is at most 4.74e-4 V under pwl and at most 2.24e-6 V under exponential-rectifier and exponential-all (the line, or its 10-cycle window mean). The classic detector's is at most 2.65e-4 V and 7.56e-6 V. At 5 kHz, 48 kHz has no sample-synchronous window, so no 48 kHz figure is given there.

**The omissions that remain** are listed in the report, unscored:

- the splitter's source resistance (design §9);
- Cn07, and Cn06's return through Qn06's emitter;
- the rectifier diodes' series resistance;
- the BC169 stand-in parameters decision 2 leaves out. Of these, VAF (the Early effect) is named with its order of size (about +5.7 % at V_bc = −8 V), unsized here.

**Band 2's excess under the elements, as the reports give it.**

- No approved rule defines whether the excess "closes". So the approved reading of band 2's rise, (ii) of the control-voltage comparison (decision 3), and the (C) line rise beside the 0.25 dB stage screen are given side by side. Each counterpart's difference from its base includes the rest placement.
- In both, the line rise's gain effect in band 2 falls under every counterpart. Under the two gain-corrected exponential counterparts it is +0.1282 to +0.2950 dB, against +0.4738 to +0.6259 dB for their bases; it is positive in every cell.
- By (ii), band 2 agrees at every level under both gain-corrected exponential counterparts (12 of 12 eligible cells overall under each), as it did under their bases.
- The (C) line-rise row is reported, not read. Beside the 0.25 dB stage screen, the report marks it as agreeing at −45 dBV (near the boundary), and as not agreeing at −40 and −30 dBV (near the boundary), under both of those counterparts.
- By stage, the readings are:
  - the rectifier efficiency weakens under every exponential counterpart at −40 and −30 dBV, and still supports under the PWL ones;
  - every (C) ratio weakens;
  - R3 under the elements weakens under every law;
  - R2 supports under the PWL law in every configuration and form, and weakens under the exponential laws in every newly counted row.

  Under the two gain-corrected exponential counterparts, tp67's rise (reported, not read) has a gain effect of +0.1388 and +0.1246 dB at −45 dBV, +0.3041 and +0.2934 dB at −40 dBV, and +0.2677 and +0.2599 dB at −30 dBV.

These are readings of the outcomes under the approved rules, not a cause found. No variant is adopted, and nothing is fitted or tuned from them. What follows for A1-A3, and whether any variant is taken further, is the operator's call ([`open-questions.md`](open-questions.md), A1-A3, "Since compared (detector elements)").

## Carry items checked here

- **Task 3: the Q281 base impedance** (−0.19 dB at 20 Hz, weight 1.0327). C1 direct path at 20 Hz is within tolerance: the worst direct-path error is 0.155 dB, at 20 Hz. Not material at the C1 tolerance.
- **Task 4:**
  - (a) Detector-amplifier finite gain: reported as a sensitivity above. It moves C3 by about 0.5 dB at the onset, and is not adopted.
  - (b) The rest-to-control offset: taken from the sweep's baseline ([`gain-law.md`](gain-law.md), "Composition"). It is a candidate for the C3 onset offset.
  - (c) and (d): no separate test here; they fall under the C6 failure.
  - (e) Loop resolution at the fitted law: [`gain-law.md`](gain-law.md), "Loop transmission". The resolution part stays below 1e-9 dB, and the loop solve's iteration counts are above.
- **Task 6:**
  - G_L phase: checked by C2. Stock passes; the studio trick fails at 250-800 Hz (above).
  - The addition stage at 20 kHz: C1 stock at 20 kHz passes (+0.22 dB).
  - Record weight 1.37461 against 1.36854 simulated (0.04 dB): below the C1 and C3 tolerances, and not separable in these results.

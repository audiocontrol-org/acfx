# A-type Encoder — Lab

This lab is the C++ build of the A-type noise-reduction encoder's adopted model,
`gain-corrected-exponential-all-with-elements`. It covers the input low-pass, the four band
filters, the four band compressors (the FET attenuator's gain law, the in-band limiter, the
make-up section, and a circuit-model detector closed by a per-sample loop solve), and the two
linear summing networks.

The model was adopted by the operator on 2026-12-16
(`docs/superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md` and its
Correction). Its reference is the frozen TypeScript tool `tools/a-type-encoder-research`. The lab
is checked against that tool through a committed fixture, and it never runs TypeScript.

The plan is `docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md` (plan A).
`docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md` (plan B) scores the lab against
the card's C1–C6 measurements.

## Theory: the adopted model (design §2)

- **Filters, summing and the gain law (the FET stage)** are the block model's:
  - the filters as in `docs/a-type-encoder/research/filters.md` and `block-model.md`;
  - the gain law in the adopted form approved under P1 (`gain-law.md`).

  The attenuator factor is Rds = Rs + r0/(1 − Vgs/Vp) through the two-FET ladder, and it is open
  at or below pinch-off. At the baseline control voltage both FETs are pinched off, so the gain
  there is 1.
- **The detector** is a circuit model in place of the block model's detector. It has:
  - Qn07's finite-gain correction (A2), −0.97 dB;
  - every detector diode exponential: the rectifier, the pre-integrator pair and the integrator
    diodes;
  - the four elements:
    - the control-line leak (Rn10, Rn11∥Rn12);
    - Qn09 as a transistor with its base current (the BC169 stand-in);
    - the anode-bias path (Rn33/Rn34 through Cn08/Cn09), with the rectifier in configuration 3;
  - the detector's own rest, solved per band and mapped onto `baselineControlV` (A3).

  The lab solves it as the reference does:
  - one 13-unknown dense Newton system per sample (`detector-system.h`);
  - scaled partial pivoting and junction limiting;
  - trapezoidal companions;
  - a trial/accept split, so that the loop can try drives without committing state.
- **The loop.** Each sample, the compressor solves for the control voltage c where the detector
  driven by the gain stage at c returns c (`band-compressor.h`):
  - it brackets from the committed line in steps of 1e-3 V, doubling each time;
  - Illinois regula falsi then narrows the bracket to 1e-12 V, in at most 100 evaluations.
- **Known limits.** These remain omissions. They are not defects to fix in this step:
  - Qn09's collector side: the Early effect is unsized, because card-values has no collector
    node;
  - Cn06's return through Qn06's emitter;
  - the stand-in device models, BC169 and the SFD108 for Dn07.

## Walkthrough: the headers

Every header says at its top what it models, what it omits and what it follows in the reference.
Read them in this order.

Since the core effect plan's Task 1 (2026-12-17), every header below except `detector-circuit.h`,
`band-compressor.h` and `encoder.h` lives in `core/primitives/a-type-encoder/`. They moved there with the
real-time engine, which uses them, and the lab includes them from there. Two pieces of the lab's own headers moved
out unchanged:
- `solve-status.h` holds `SolveFailure`, `SolveStatus`, `DetectorSample`, `EncoderTaps` and `EncoderStatus`, from
  `detector-circuit.h` and `encoder.h`;
- `generated-filter.h` holds `GeneratedFilter`, from `encoder.h`.

| Header | What it is |
|---|---|
| `a-type-encoder-card-parameters.h` | GENERATED (`tools/a-type-encoder-research/scripts/cpp-reference.ts --write headers`). Holds the card's component values, junction laws and gain laws per band, and stamps naming the reference fingerprint and the source hashes. |
| `a-type-encoder-filter-tables.h` | GENERATED. The index of the filter tables: the rate list (44.1, 48, 64, 88.2, 96, 176.4, 192 and 320 kHz), `kFilterTables` and the 48 kHz band limits. The types are in `a-type-encoder-filter-table-types.h`; each rate's input low-pass, band filters and make-up sections are in `a-type-encoder-filter-tables-<rate>.h`. |
| `a-type-encoder-summing-tables.h` | GENERATED. The index of the summing tables, `kSummingTables`. The types and line configurations are in `a-type-encoder-summing-table-types.h`; each rate's trapezoidal step operators for the line and addition networks, per line configuration (all 16 band combinations under the band-off rule, each with its class: stock is the hardware-reference baseline, the rest Estimated), are in `a-type-encoder-summing-tables-<rate>.h`. |
| `dense-solve.h` | An in-place N-unknown dense solve with scaled partial pivoting. |
| `detector-elements.h` | One band's detector circuit and the layout of its unknowns for each drive node. It also holds the series junction-string current (rtsafe from a start). |
| `detector-system.h` | The detector's rows and Jacobian for one sample, and the residual check of a solution. |
| `detector-newton.h` | The Newton solve with junction limiting, and the solver tolerances the lab names (`kReferenceSolverTolerances`). |
| `detector-rest.h` | The detector's DC operating point at zero drive. It runs in `prepare()` and throws on a failed solve rather than return a made-up rest. |
| `detector-circuit.h` | The detector as the compressor reaches it: `trial(drive)` and `accept()`. It keeps a sticky `SolveStatus` (decision 7) and warm-starts a sample's later trials from the previous trial (WARM). |
| `limiter-tables.h` | The in-band limiter tabulated once per band: 16001 points from 0 to 0.8 V, built once per process and shared read-only (decision 4(a)). |
| `gain-stage.h` | The FET attenuator's law, the limiter read from the tables, and the make-up section. |
| `band-compressor.h` | The gain stage and the detector, closed by the loop solve. It records loop statistics, and every output is quiet NaN after a failure. |
| `summing-networks.h` | Steps the two linear summing networks with their generated operators. |
| `encoder.h` | The whole encoder, in the reference's per-sample order: the input low-pass, each on band's filter and compressor, the line network, the addition network and the output sum. It exposes the taps tp33, pin 8 and pin 4, and each band's control voltage. |

**Real-time rules.**
- `prepare()` may allocate and throw. The per-sample path (`trial`, `accept`, `step`,
  `processSample`, `process`) allocates nothing, takes no locks and throws nothing. Every buffer
  is sized at prepare.
- A failure sets a sticky status, and from then on every output is quiet NaN. Nothing falls back
  to a last good value.
- The lab compiles as C++17, and only `acfx_core` include paths are used. It knows nothing of
  JUCE or the boards.
- It is built with `-ffp-contract=off` (decision 3): it rounds each product and sum separately,
  as the reference does.

## Graduation target

- **Already graduated.** The junction laws are in the shared primitives (design Correction):
  - `core/primitives/circuit/models/diode.h`: the recombination term and series resistance, and
    `evaluateJunction`;
  - `core/primitives/circuit/models/junction-limit.h`: pnjlim forward and the reverse floor;
  - `core/primitives/circuit/models/forward-active-bjt.h`: Qn09's forward-active law, cut off at
    Vbe ≤ 0.
- **Moved with the engine (core effect plan, Task 1).** The detector's 13-unknown system, its Newton solve and its
  rest (`detector-system.h`, `detector-newton.h`, `detector-rest.h`) are in `core/primitives/a-type-encoder/`. The
  real-time engine solves its rest with them and rescues with the 13-unknown system.
- **Stays in the lab.** The lab's per-sample detector (`detector-circuit.h`), its loop (`band-compressor.h`) and its
  encoder (`encoder.h`) stay here, as the solvers of `component-abstractions`, `diode-clippers` and `opamp-stages`
  stay in theirs.
- **The next step.** The lab's headers are the input to the encoder effect plan, together with
  the real-time reformulation that the operator set as its own step after plan B (below). They
  are also that reformulation's exact reference.

## Measurements

- **Equivalence with the TypeScript reference** (Task 14,
  `tests/core/a-type-encoder-equivalence-{detector,compressor,encoder}-test.cpp`). The tests read
  `tests/fixtures/a-type-encoder/adopted-model-reference/adopted-model-reference.json` and check
  its stamps against the generated headers'.
  - Every recorded sample is within the operator's approved tolerance for its trace and channel:
    10 × the lab's own sensitivity floor (Task 13), or the band minimum where the floor is 0.
  - The 4 rests and the 16 replays are bit-identical.
  - The 24 tone bursts differ by at most 8.88e-14 V. The closest any channel comes to its
    tolerance is a ratio of 0.077, on band 3, +9.5 dBV, tp67. These differences come from WARM;
    without it the bursts are bit-identical.
  - On the −50 → −30 dBV step, pin 4 differs by 1.68e-15 V, pin 8 by 7.13e-16 V and control
    voltage 2 by 7.99e-15 V. tp33 and the other three control voltages are bit-identical.
- **Allocation** (Task 15, `tests/core/a-type-encoder-no-allocation-test.cpp`).
  - The test runs three encoders (stock, studio trick, all off) and one compressor per band for
    1.25 s each: silence, −60 and +9.5 dBV sines, a level step, and a 5 kHz burst whose release
    takes Qn09 through cut-off.
  - Result: 0 heap allocations, every output finite, every status clear.
- **Cost** (Tasks 9 and 11, `tests/core/a-type-encoder-cost-benchmark-test.cpp`, skipped by
  default).
  - Evaluations: the loop takes 3.00 detector evaluations per sample when quiet, 3.3–3.9 at mid
    levels and 5.0–5.7 at +9.5 dBV. The largest seen on one sample is 18.
  - Per evaluation: the first trial of a sample costs 3.1–13.9 µs, later trials 2.8–3.8 µs, and
    the accept 0.8–2.1 µs.
  - Overall: on average 9.64 µs per band-sample, so the four-band encoder takes about 38.5 µs per
    sample. **That is about 185% of one core at 48 kHz: the lab is not real-time.**
  - The worst single sample measured is typically 60–90 µs, with outliers up to 680 µs that look
    like scheduling jitter.
  - The operator's real-time target is the whole four-band encoder at ≤ 50% of one core at
    48 kHz, every loop trial included, with a worst-case single-sample check. Meeting it needs a
    5–10× reformulation, designed as its own step after plan B, with this lab as its reference.
- **Scores against the card (C1–C6).** Plan B produces these, in
  `docs/a-type-encoder/research/data/adopted-model-scores.txt`.

## Real-time engine

The real-time engine is a reformulation of the same model for real-time use. Its records are:
- design: `docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md`;
- plan: `docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md`.

The lab stays its exact reference. The engine's headers are the `realtime-*.h` files and `string-tables.h`, in
`core/primitives/a-type-encoder/` since the core effect plan's Task 1, and its entry
point is `RealtimeEncoder` (`realtime-encoder.h`).

- **The formulation (R6x, design §4).** It uses the lab's circuit and equations, with the same trapezoidal step at the
  same rate and no oversampling.
  - **Strings.** The pre-integrator, attack and release diode strings are tabulated one-port laws (cubic Hermite).
  - **Unknowns.** The loop's control line is joined into the Newton system as an unknown, in place of the lab's outer
    bracket. That leaves six node unknowns (anode 1, anode 2, tp67, tp66, tp65, the line), with the rectifier and
    Qn09's junctions kept as state and limited by pnjlim.
  - **Line step.** The line's step has a trust region (halved on a reversal) and snaps onto the attenuator FETs'
    pinch-off corners.
  - **Convergence.** The step tolerance is 1e-7 V, and the cap is 100 iterations.
  - **The rescue (design §4b).** A sample whose reduced solve reaches the cap is solved again from the committed state
    by the full 13-unknown joint system (`realtime-joint-rescue.h`). That system is the lab's equations with the line
    as a column, the exact diode laws and the same step. Its cap is 200 iterations, and every rescue is counted in
    the stats. If the rescue fails too, the sample is a decision-7 failure, recorded by value with NaN outputs.
  - **Paths.** There are two paths: the scalar reference, and an AVX2 path that solves the four bands as lanes of one
    vector step. The default is automatic: AVX2 where the CPU has it, chosen at prepare.
  - **Real-time rules.** There is no allocation, lock or throw per sample.
- **The tables and their range (design §5, §5a).** The string tables are built once per process and shared read-only.
  - A fine table runs at 5 mV over ±40 V, and a coarse one at 0.5 V out to ±700 V.
  - Beyond ±700 V the exact law runs (`seriesCurrent`), and each such evaluation is counted.
  - The limiter keeps plan A's table. Beyond its end, Newton's intermediate iterates use a linear extension. A
    converged drive beyond the table (|Vth| > 264.75 V) is `limiterDriveBeyondTable`.
  - The measured input range is at least +60 dBV on sines, with 4.6 dB margin on the converged drive.
  - The rates are those the generated headers have: 44.1, 48, 64, 88.2, 96, 176.4, 192 and 320 kHz.
- **Fidelity against the lab (plan Task 6; decision 2's bound is 8.7e-4 × peak and a control ratio ≤ 1).** The
  comparison set covers 44.1, 48, 96 and 192 kHz: 1984 band runs and 2836 band-set runs, with tone bursts, stress
  drives, steps and toggles.
  - The worst ε is 2.311e-8, against a bound of 8.7e-4. The worst control-voltage ratio is 1.852e-4, against 1.
  - The two paths give the same figures. On the whole set no sample reaches the cap: the mean is 3.36 iterations per
    band-sample, and the most on one sample is 75.
  - The engine's 13 failures there are all beyond the limiter table, on inputs the lab also fails.
- **Cost (plan Task 7's re-gate).** Measured on an AMD Ryzen 3 3100, one thread, with load 1.2–1.8 from other tenants.
  The figures are the share of one core (mean, loudest case ≤ +15 dBV) and the worst 32-sample block's share of its
  budget (median of 5).

  | Rate | x86-64 scalar | x86-64-v3 scalar | x86-64, AVX2 dispatch (default) |
  |---|---|---|---|
  | 44.1 kHz | 22.7% / 45.3% / 87.1% | 20.6% / 40.6% / 76.9% | 10.2% / 21.4% / 42.2% |
  | 48 kHz | 24.3% / 48.2% / 84.8% | 22.0% / 43.1% / 77.9% | 10.8% / 22.3% / 45.4% |
  | 96 kHz | 42.5% / 95.0% / 144% | 38.7% / 85.1% / 131% | 18.7% / 43.6% / 79.9% |
  | 192 kHz | 75.3% / 143% / 234% | 68.3% / 129% / 204% | 33.1% / 73.5% / 133% |

  - **The ≤ +15 dBV targets.** The targets are ≤ 50% at 44.1 and 48 kHz, and a block ≤ 100% at 96 and 192 kHz. The
    AVX2 dispatch meets them at 44.1, 48 and 96 kHz. **192 kHz is not real time on this CPU class**, and the scalar
    path is real time at 44.1 and 48 kHz only.
  - **Real-time ceilings.** These are the highest level at which every block stays ≤ 100%, in dBV at 44.1 / 48 / 96 /
    192 kHz. A test that is skipped by default pins them.
    - The recorded figures come from the re-gate's whole-range scan after the review (before the rescue, load 1.1–1.6).
      They are the pin test's figures, and it passes within 1 dB of them.
    - After the rescue (load 1.2–1.4) the scalar builds read the same. The AVX2 dispatch read 1 dB higher on the pin
      test and within 1 dB on the cost run's own scan.

    | Build | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
    |---|---|---|---|---|
    | x86-64 scalar (recorded; after the rescue the same) | +36 | +32 | −38 | below −40 |
    | x86-64-v3 scalar (recorded; after the rescue the same) | +37 | +33 | −36 | below −40 |
    | AVX2 dispatch (recorded) | +41 | +38 | +37 | −27 |
    | AVX2 dispatch after the rescue: the pin test | +42 | +39 | +38 | −28 |
    | AVX2 dispatch after the rescue: the cost run's scan | +41 | +38 | +37 | −29 |

  - **The guaranteed worst single sample** is a bound, not a measurement. It is four bands at the cap plus a rescue to
    its cap, which comes to about 4.4 ms in the tables and 10.6 ms with the out-of-range path at 44.1 and 48 kHz.
    - The rescue's start recovers the string internals: three `seriesCurrent` solves and two junction-voltage
      recoveries. The bound takes their cost from the exact string laws, measured from 40 V to 1e4 V per sign.
    - Beyond 1e4 V, or where a solve runs to its own cap (500 and 100 iterations), the start's cost is bounded in
      iterations by those caps but not measured in time.
  - Apple Silicon and Windows have not been measured.
- **Scores (plan Task 9).** The scoring runner's `--engine realtime` mode scores the engine. In
  `docs/a-type-encoder/research/data/realtime-engine-scores.txt`, all 562 C1–C6 cells have the same verdict and
  mismatch status as the lab's `adopted-model-scores.txt`. Every printed value is equal at the report's precision.
  One sample was rescued over the scoring, and the run took 63 s against the lab's 468 s.
  - The two reports' provenance lines give different coefficient sha256s: b102dec… for the lab's and 93de35a… for the
    engine's. The change comes from the new per-rate tables (44.1, 96 and 192 kHz, design §5); the scores did not
    change.
- **The core effect's hooks (plan `docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md`, Task 3).**
  Each defaults to its reference position, where the engine is bit for bit its pre-plan self (the frozen copy in
  `tests/core/frozen/a-type-encoder-engine-dec968a/`): all four compressors run whatever the band set (R6); a band
  output gain into the summing line; Amount on the tp61 term of pin 4; the detector timing factor on Cn06 and Cn10;
  a per-band linked control voltage, max(Vc_own, Vc_other); and the rest snapshot (`restState`, `restoreRest`).
- **Known limits.**
  - **C2 and C6.** The engine reproduces the lab, including its misses on C2 and C6 against the card.
  - **An off band's failure fails the encoder (R6).** Every band's compressor runs, an off band's included, and the
    encoder's status is the first failing band's. So a mask with bands off fails wherever stock fails on the same
    input (an off band's compressor sees the same band filter output in both), although the off band's output never
    reaches the summing line. The failure response is the effect's (design §8: mute, flag, restore).
  - **Robustness is heuristic.** It rests on the trust region, corner snapping and per-junction limiting, and is
    measured, not proven:
    - the comparison and stress sets run with 0 failures inside the range;
    - the rescue catches the rest. The one family found, onsets where the full-wave rectifier hands conduction from
      one diode to the other, is rescued every time. That is 85 of 13,938 onsets in a neighbourhood scan of the
      scored cells, plus one scored sample.
  - **The guard set.** The out-of-range string path and the limiter extension steer only intermediate iterates.
  - **Rescue cost.** A rescue costs about 5 µs an iteration, against about 0.6 µs for the reduced solve. One that
    runs long can break a block's budget, although none has been seen to.
  - **The worst-case bound.** It is far above a period at every rate: it is a bound, and the measured blocks are the
    real-time evidence.
- **Tests.** The engine's tests are the `a-type-encoder real-time*` suites in `acfx_a_type_encoder_tests`. The
  benchmark and ceilings are in `acfx_a_type_encoder_realtime_x86_64` and `..._x86_64_v3`, and are skipped by default:

  ```
  ACFX_REALTIME_ENGINE_PATH=automatic ./build/test/tests/acfx_a_type_encoder_realtime_x86_64 -tc="*engine's cost*" --no-skip
  ./build/test/acfx_a_type_encoder_scoring --engine realtime --jobs 8 --output /tmp/realtime-scores.txt
  ```

## Running it

```
export PATH=/home/linuxbrew/.linuxbrew/bin:$HOME/.bun/bin:$PATH
cmake --preset test
cmake --build --preset test --target acfx_lab_a_type_encoder_harness -j 2
./build/test/acfx_lab_a_type_encoder_harness
```

The harness (`harness/a-type-encoder-harness.cpp`, host-only) prints each band's detector rest
and, for a −30 dBV 1 kHz burst, the control voltage's minimum, maximum and final value. It exits
non-zero on any failure.

The lab's tests are in their own executable, so that only they compile with
`-ffp-contract=off`:

```
cmake --build --preset test --target acfx_a_type_encoder_tests -j 4
./build/test/tests/acfx_a_type_encoder_tests
./build/test/tests/acfx_a_type_encoder_tests -tc="a-type-encoder sensitivity floor*" --no-skip   # Task 13, about a minute
```

## Scope: what is intentionally not here

- No effect, plugin target or UI; these follow in their own plans.
- The real-time reformulation is not in the lab itself: it is the real-time engine (its own section above), with
  the lab as its reference.
- None of the eleven other model variants; they stay in TypeScript as sensitivities.
- No fitting: no parameter is tuned to C1–C6 or to the card's control voltage.
- No rates beyond the generated 44.1, 48, 64, 88.2, 96, 176.4, 192 and 320 kHz. `prepare()` refuses any other
  rate and names it.

## Known limits

- **Band 1's filter at 44.1 kHz.** It errs by up to 0.1484 dB in magnitude and 0.872° in phase
  against its analog response over its fit band (10 Hz to 17 kHz). That exceeds the worst error the
  48, 64 and 320 kHz tables reach over their own fit bands (0.0541 dB, 1.153°). It is the tool's
  best design at that rate, and the operator accepted it on 2026-12-16 as a known limit of the
  44.1 kHz realisation.
  - The generator's fit check (`checkFilterFits` in `scripts/cpp-reference-tables.ts`) pins its
    figures and refuses if they move by more than 1e-4 dB or 1e-3°.
  - Every other filter at 44.1, 88.2, 96, 176.4 and 192 kHz is within that bound (88.2 and 176.4 kHz: core
    effect plan, Task 2; the generator prints every figure).

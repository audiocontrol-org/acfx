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

| Header | What it is |
|---|---|
| `a-type-encoder-card-parameters.h` | GENERATED (`tools/a-type-encoder-research/scripts/cpp-reference.ts --write headers`). Holds the card's component values, junction laws and gain laws per band, and stamps naming the reference fingerprint and the source hashes. |
| `a-type-encoder-filter-tables.h` | GENERATED. The index of the filter tables: the rate list (44.1, 48, 64, 96, 192 and 320 kHz), `kFilterTables` and the 48 kHz band limits. The types are in `a-type-encoder-filter-table-types.h`; each rate's input low-pass, band filters and make-up sections are in `a-type-encoder-filter-tables-<rate>.h`. |
| `a-type-encoder-summing-tables.h` | GENERATED. The index of the summing tables, `kSummingTables`. The types and line configurations are in `a-type-encoder-summing-table-types.h`; each rate's trapezoidal step operators for the line and addition networks, per line configuration (stock, studio trick, all off, each band alone), are in `a-type-encoder-summing-tables-<rate>.h`. |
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
- **Stays in the lab.** The detector's 13-unknown solver stays here, as the solvers of
  `component-abstractions`, `diode-clippers` and `opamp-stages` stay in theirs.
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
  `docs/a-type-encoder/research/data/adopted-model-scores.txt`. They are not yet run.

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
- No real-time reformulation; that is a later step, described above.
- None of the eleven other model variants; they stay in TypeScript as sensitivities.
- No fitting: no parameter is tuned to C1–C6 or to the card's control voltage.
- No rates beyond the generated 44.1, 48, 64, 96, 192 and 320 kHz. `prepare()` refuses any other
  rate and names it.

## Known limits

- **Band 1's filter at 44.1 kHz.** It errs by up to 0.1484 dB in magnitude and 0.872° in phase
  against its analog response over its fit band (10 Hz to 17 kHz). That exceeds the worst error the
  48, 64 and 320 kHz tables reach over their own fit bands (0.0541 dB, 1.153°). It is the tool's
  best design at that rate, and the operator accepted it on 2026-12-16 as a known limit of the
  44.1 kHz realisation.
  - The generator's fit check (`checkFilterFits` in `scripts/cpp-reference-tables.ts`) pins its
    figures and refuses if they move by more than 1e-4 dB or 1e-3°.
  - Every other filter at 44.1, 96 and 192 kHz is within that bound.

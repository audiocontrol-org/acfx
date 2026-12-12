# A-type encoder: research write-up

This directory is the acfx research write-up for the A-type encoder: how acfx turns the CAT22 card into DSP. It completes Milestone 1 on the acfx side. The design is `docs/superpowers/specs/2026-12-11-a-type-encoder-research-writeup-design.md`, and its parent is the design record `docs/superpowers/specs/2026-12-08-a-type-encoder-acfx-design.md`.

## The audio-circuits commit everything cites

Every circuit fact, card value and Simulated figure here is cited from audio-circuits (`oletizi/audio-circuits`, `circuits/cat22` and `docs/cat22`) at commit **a53fdee55c0750528b93aba15ee6fc7ce9d9c344**. That is the `auditCommit` of [`data/card-values.json`](data/card-values.json). The verifier refuses a checkout whose HEAD is not that commit, or whose `circuits/cat22` has local changes.

The reference curves C1-C6 are vendored separately at `tests/fixtures/a-type-encoder/reference/`, with their own measurement and writer commits (`README.md` and `VENDORED.md` there).

## Files

### Write-up

| File | What it covers |
|---|---|
| [`README.md`](README.md) | This index: the audit commit, the files and the Milestone 1 exit criteria. |
| [`block-model.md`](block-model.md) | The block diagram (both branches, every detector loop, the C2 taps, the loads), the limiter as a static clipper with its knee, the correction sum, the addition stage and the output sum with their weights and transfers, the band-off rule and the studio trick. |
| [`filters.md`](filters.md) | The input low-pass and the four band filters: their transfer functions from card values, and their zero-latency realisation. At 88.2/96 kHz the realisation meets 0.1 dB / 1 deg over 20 Hz-20 kHz. At 44.1/48 kHz it meets the filter share only up to band limits of 11.6-17.9 kHz. Also the oversampling proposal for the operator. |
| [`detector.md`](detector.md) | The detector, rectifier and non-linear integrator of each band, its attack and release, and how the detector loop is resolved at zero latency: an instantaneous per-sample solve, with a measured error bound. |
| [`validation-method.md`](validation-method.md) | How acfx measures each of C1-C6 (stimulus, configurations, quantity, approved tolerance) at a declared test level scale; the handling of cells above the 44.1/48 kHz band limits; the C6 envelope and timing rules (`src/c6-measure.ts`, `src/c6-fixture.ts`) and where they differ from audio-circuits; the missing-result rule and coverage reporting; the direct-path unity and block-size targets; the fit-residual label; and whether C2 covers the direct/correction-path relative phase. The test level scale and the open choices are proposals for the operator. |
| [`calibration.md`](calibration.md) | The U37 working relation (Dolby Level ≈ 300 mV RMS at pin 10 at 850 Hz, −10.46 dBV) with its classes, the proposed plugin default that follows from it, and the operator's choice: approve the relation, or keep U37 open with the −18 dBFS RMS default labelled Estimated. |
| [`gain-law.md`](gain-law.md) | The FET gain-stage law fitted to the vendored gain-stage sweep (fit residuals): the default form's residual, the adopted form (series term, sweep G0, through the clipper), exclusions, the residual against level, and how the block model maps the detector output onto the control voltage. |
| [`plausibility.md`](plausibility.md) | Agreement checks of the analysis-only block model against C1-C6. C1 and C5 pass; C2 (studio trick, 250-800 Hz), C3, C4 and C6 fail, with the responsible blocks and the hybrid fallback put to the operator. |
| [`gain-stage-sweep-request.md`](gain-stage-sweep-request.md) | The request to audio-circuits for the open-loop gain-stage sweep. The gain law is fitted to that sweep and to nothing else. |
| [`provenance.md`](provenance.md) | The parameter provenance table: one row per DSP parameter, with value, unit, card values, evidence class (computed from the inputs; every fit Estimated, with its data named), how it was obtained and the code that computes it. Generated; do not edit by hand. |
| [`open-questions.md`](open-questions.md) | The DSP-side open questions A1-A21: each with what it blocks and what would close it, citing audio-circuits U ids for circuit questions. |

### Data

| File | What it is | Written by |
|---|---|---|
| [`data/card-values.json`](data/card-values.json) | Every CAT22 card value and semiconductor type the write-up uses, each with its unit, tolerance, evidence class, method and audio-circuits source, pinned to the audit commit. Read through `src/card-values.ts` (`cardValue`, `loadCardValues`, `loadCardValuesFile`). | `scripts/build-card-values.ts` |
| [`data/card-values-verify.txt`](data/card-values-verify.txt) | The verifier's check of the card values against the audio-circuits checkout at the audit commit. | `scripts/verify-card-values.ts` |
| [`data/filters-report.txt`](data/filters-report.txt) | The filter transfer functions, realisations and their errors at each sample rate. | `scripts/filters-report.ts` |
| [`data/realisation-feasibility.txt`](data/realisation-feasibility.txt) | The lower bound on realisation error with no oversampling. | `scripts/realisation-feasibility.ts` |
| [`data/oversampling-latency.txt`](data/oversampling-latency.txt) | Resampler latency estimates for the oversampling proposal. | `scripts/oversampling-latency.ts` |
| [`data/detector-report.txt`](data/detector-report.txt) | The detector records, attack and release figures and the loop-resolution bound. | `scripts/detector-report.ts` |
| [`data/block-model-report.txt`](data/block-model-report.txt) | The correction-sum weights, the common-line load, the addition stage from the common line to pin 8 / pin 7, the output-sum weights and the limiter knee. | `scripts/block-model-report.ts` |
| [`data/gain-law-fit.json`](data/gain-law-fit.json) | The fitted gain law of each band (r0, Vp, Rs, the sweep context, residuals by level), read by the block model and the provenance table. | `scripts/fit-gain-law.ts` |
| [`data/gain-law-report.txt`](data/gain-law-report.txt) | The gain-law fit: default and adopted forms, exclusions, residuals and the loop transmission at the fitted law. | `scripts/fit-gain-law.ts` |
| [`data/plausibility-report.txt`](data/plausibility-report.txt) | The block model against C1-C6: every failing cell, every C6 cell and the per-level error tables. | `scripts/plausibility.ts` |

`provenance.md` is written by `scripts/provenance-table.ts` (run from `tools/a-type-encoder-research/`: `bun scripts/provenance-table.ts`), from the card values, the Task 3 and 4 code and `data/filters-report.txt`, and `data/gain-law-fit.json`. A test checks that the committed file is the generator's output.

The scripts and their code live in `tools/a-type-encoder-research/` (Bun, strict TypeScript; `bun test`, `bunx tsc --noEmit`).

`scripts/check-designators.ts` checks that every concrete designator a document names ([RCQD] and three digits, such as R109) is in the card values, either as an entry or as a semiconductor. Generic notation such as Rn09 is not checked. Run it from `tools/a-type-encoder-research/`:

```
bun scripts/check-designators.ts ../../docs/a-type-encoder/research/block-model.md
```

It exits 1 and lists every missing designator.

## Operator decisions

Decisions the operator made on the proposals in this write-up (2026-12-11):

| Question | Decision | Where |
|---|---|---|
| Test level scale | Full scale = 1.0 V RMS at pin 10 (0 dBV), AES17 reading | [`validation-method.md`](validation-method.md), "The test level scale" |
| Plugin calibration (U37) | (A): approve the working relation, Dolby Level ≈ 300 mV RMS at pin 10 at 850 Hz; default −18 dBFS RMS. audio-circuits records the U37 approval under its own rules. | [`calibration.md`](calibration.md), "Proposal for the operator" |
| Direct-path unity | Deferred to the Milestone 2 product design (whether acfx has a "card direct path off" state) | [`validation-method.md`](validation-method.md), "Direct-path unity" |
| Direct/correction-path relative phase at level | (a): C2 plus C4; (b) is requested only if the model shows phase moving with level | [`validation-method.md`](validation-method.md), "Direct/correction-path relative phase" |
| Oversampling at 44.1/48 kHz | Zero latency stands; the question is taken up at Task 10 with the figures. Task 10's write-up is proposal P7 below, pending. | [`filters.md`](filters.md), "Operator proposal: oversampling"; P7 below |
| Limiter lab | gain | [`block-model.md`](block-model.md) |

## Milestone 1 exit criteria

These are the §11 Milestone 1 exit criteria of the input spec (`docs/superpowers/specs/2026-12-08-dolby-a-encoder-design.md`, "Milestone 1 — Technical research"), as the write-up design restates them (§2, Goals), plus the design record's addition (§9, item 1). Each is judged on the evidence as it stands at Task 10. A criterion is met only if all of it is.

| Criterion | Status | Evidence |
|---|---|---|
| The encoder architecture is sufficiently understood to implement a prototype. | **Not met** | Every block is specified ([`block-model.md`](block-model.md), [`filters.md`](filters.md), [`detector.md`](detector.md), [`gain-law.md`](gain-law.md)) and every parameter is traced ([`provenance.md`](provenance.md)). Against C1-C6 ([`plausibility.md`](plausibility.md)), the block model passes **C1** (93 of 93 judged cells; worst +0.357 dB, studio trick, 20 kHz) and **C5** (62 of 62; worst −0.326 dB, studio trick, 1002 Hz). It fails **C2** (45 of 51 on relDeg and on argNOverDDeg; studio trick 251.8-796.2 Hz, worst −5.04° at 251.8 Hz against ±2°), **C3** (gain 1313 of 1704, worst within the band limit −2.70 dB, studio trick, 9 kHz, −40 dBV; boost 791 of 1136, worst within the band limit −2.65 dB, studio trick, 3 kHz, −39 dBV), **C4** (201 of 310; worst within the band limit −2.88 dB, stock, 10 kHz, −40 dBV; two runs unsettled at 4 s) and **C6** (2 of 18 at 48 kHz and at 64 samples per cycle; worst +164.6%, +38.3 cycles, studio trick, 5 kHz, up20/away t90). The control path is where it fails, and the data cannot yet say whether the detector or the gain law's onset is at fault (open question A1). Design §5a's rule applies: the hybrid fallback goes to the operator (P8). |
| Known uncertainties are documented. | **Met** | [`open-questions.md`](open-questions.md): A1-A21, each with what it blocks and what would close it, circuit questions cited by audio-circuits U id. It carries every "carry" item of the ledger: the Qn07 detector gain (A2), the control-voltage offset (A3), the fast-attack sensitivity (A4), the bilinear Nyquist error (A6), G0 and the loop bound (A7), the limiter overlap (A8), compression below the limiter flag (A9), the fitted Rs (A10), G0 below the card values (A11), the missing pin-10 to stimulus-node transfer (A12), the Q281 base impedance (A14), the unchecked G_L phase (A16), the addition stage without capacitances (A17), and the settling flags carried to Milestone 2 (A20). [`provenance.md`](provenance.md) gives every parameter its class, computed from its inputs: 89 rows, Documented 1, Derived 31, Simulated 8, Estimated 49; the 13 fits are all Estimated, with their data named. |
| Reference behaviour and validation targets are defined. | **Not met** | Defined: the measurement of each of C1-C6 at the fixtures' approved tolerances, the C6 rules, the missing-result rule and coverage reporting, the fit-residual label and the operator-approved test level scale ([`validation-method.md`](validation-method.md)); the relative-phase criterion (operator decision (a)). Not yet defined: how cells above the 44.1/48 kHz band limit are judged (P9, pending; at 48 kHz that is 213 C3 gain cells, 142 C3 boost cells and 30 C4 cells, plus C1 at 12.6, 15.9 and 20 kHz and C2 at 15.9 and 20 kHz); whether oversampling removes that limit (P7, pending); the filter error budget split (P6, pending); the block-size criterion (bit-exact, or within 1e-6 relative), still a proposal; and the §9.7 direct-path unity target, which cannot be tested as written until the Milestone 2 product design decides on a direct-path-off state (operator decision; A19). |
| Operator-approved reference curves are vendored into acfx (design record §9, item 1). | **Met** | C1-C6 are vendored at `tests/fixtures/a-type-encoder/reference/` from audio-circuits `3c6bf874968224c89cb9554f710bed9095d9fd0d`, every tolerance marked approved in `VENDORED.md` there (C6's ±10% approved 2026-12-11). The gain-stage sweep is vendored beside them as fitting data, approved at `98d5423a1ce92606e3a393d813c2c4dc72734bf0` (`tests/fixtures/a-type-encoder/gain-stage/VENDORED.md`). |

Two of the four criteria are met. Milestone 1 does not close on this evidence. What would close the two that are not met is P8 (and whatever it leads to, until C2-C4 and C6 agree) for the first, and rulings on P6, P7 and P9 plus an approved block-size criterion for the third.

## Operator proposals pending

The proposals of write-up design §5, and the ones the later tasks raised. An agent does not decide them (design record §4). P2, P4 and P5 are already decided and are listed for completeness.

| Id | Proposal | Status | Evidence | Where |
|---|---|---|---|---|
| P1 | **The gain-law derivation.** The data was decided (design §5b): the vendored gain-stage sweep only. The form is proposed: the adopted form (a fitted series term Rs in each channel, G0 from the sweep, fitted through the clipper), in place of the plan's default static form. | Pending | Adopted form: fit residual max 0.055-0.170 dB, RMS 0.015-0.064 dB over 1996 points. Default form: max 0.86-1.28 dB, above the plan's 0.5 dB. Rs (271-673 ohm) is a fit with no identified part (A10), and G0 sits 0.74-0.79 dB below the card values (A11). Both are Estimated in [`provenance.md`](provenance.md). Approve the adopted form as the gain lab's law, or take its fitted terms as a reason for the hybrid's FET stage (P8). | [`gain-law.md`](gain-law.md) |
| P2 | Calibration / U37. | Decided (A), 2026-12-11 | The audio-circuits closing commit for U37 is still to come (A21). | [`calibration.md`](calibration.md) |
| P3 | **Validation-class downgrade.** Proposed: none of C1-C6 is downgraded. No parameter was fitted to them. The two fits in the model are labelled fit residuals where they are checked: the gain law against the sweep, and G_L's 1 kHz stock cells against the audio-circuits full-node run. | Pending | The 13 fits in [`provenance.md`](provenance.md) and their data: the 12 gain-law parameters (the sweep) and G_L (one Simulated run), none a C fixture. | [`validation-method.md`](validation-method.md), "The fit-residual label" |
| P4 | Direct/correction-path relative-phase tolerance. | Decided (a), 2026-12-11 | C2 is the criterion. Its studio-trick failure is a small-signal error, not phase moving with level, so it does not trigger the (b) request; it is A16. | [`validation-method.md`](validation-method.md) |
| P5 | Test level scale. | Decided, 2026-12-11 | 1.0 V RMS at pin 10 = 0 dBFS RMS, AES17 reading. | [`validation-method.md`](validation-method.md) |
| P6 | **The filter error budget split:** the band filters take 1 deg and 0.1 dB from 20 Hz to 20 kHz, a third of C2's stock allowance and a fifth of C1's. | Pending | Met in full at 88.2/96 kHz (worst 0.038 dB, 0.42 deg); at 44.1/48 kHz only up to 11.6-17.9 kHz. Whole-path C1 passes with worst +0.357 dB. | [`filters.md`](filters.md), "Error budget (proposal)" |
| P7 | **Oversampling at 44.1/48 kHz.** | Pending; written up below with a recommendation | See "P7: oversampling" below. | [`filters.md`](filters.md), "Operator proposal: oversampling" |
| P8 | **Go to the hybrid fallback** (design §3: block filters and summing, a circuit model for the detector and the FET stage), **or first ask audio-circuits for the control voltage** at a few C3 cells (stock, 1 kHz, −45, −40 and −30 dBV), to tell a detector fault from a gain-law fault. | Pending (raised by Task 9) | C3, C4 and C6 fail, and C2 fails for the studio trick (exit table above). The failing part is the control path, which the hybrid would replace. The model's control voltage is not in any fixture, so the fault cannot be placed: the gain law reproduces the sweep within 0.17 dB against control voltage, and the Estimated −0.97 dB detector-gain correction moves C3's stock mean error at −40 dBV only from −2.29 to −1.75 dB (209 of 568 stock cells still fail). It is not established that the hybrid would close the 3 dB onset offset. The control-voltage readings would localise it without becoming fitting data (A1). | [`plausibility.md`](plausibility.md), "What this means" |
| P9 | **Above the band limit at 44.1/48 kHz:** cells above the lowest filter-share band limit on the path are reported, not judged, for C1 and C2; and the same rule extended to C3, C4 and C5. | Pending (C1/C2 rule from Task 7; C3-C5 extension raised again by Task 9) | At 48 kHz the extension covers 213 C3 gain cells, 142 C3 boost cells and 30 C4 cells. With them reported, not judged, C3 gain still fails 250 of 1491, C3 boost 243 of 994 and C4 80 of 280: the ruling does not change whether C3 and C4 pass. At 15 kHz and −60 dBV the 48 kHz realisation adds −1.5 to −2.1 dB of its own. | [`validation-method.md`](validation-method.md), "Above the band limit at 44.1 and 48 kHz"; [`plausibility.md`](plausibility.md) |

### P7: oversampling at 44.1/48 kHz

The operator decided (2026-12-11) to keep zero latency and take this question up at Task 10, with the figures. They do not settle it, because the choice trades latency against accuracy, and the design record (§6, "Oversampling vs. latency") gives that trade to the operator. So it stays a proposal, with a recommendation.

**What the evidence shows.**

- **The filters.** At 44.1/48 kHz no stable causal zero-latency filter meets the filter share to 20 kHz; for band 4 and the input low-pass at 44.1 kHz the lower bound shows it impossible, whatever the design ([`filters.md`](filters.md), "the lower bound"). The realisations hold the share up to 11.63-17.94 kHz and miss by 0.5-6.4 dB and up to 79.9 deg above it. 2x oversampling gives the full band within the share: worst 0.038 dB and 0.42 deg at 88.2/96 kHz.
- **The detector chain.** Its bilinear error near Nyquist, in DC-referenced terms in the fast-attack state, is 28.7 dB at T0 = 100 (band 3, 44.1 kHz) against 16.90 dB at 96 kHz. At T0 = 10, near the fitted law's largest T0 (3.65-9.95), it is 3.978 dB at 44.1 kHz against 1.711 dB at 96 kHz ([`detector.md`](detector.md), "The bound"). Oversampling reduces it but does not remove it. A chain realisation that keeps the high-frequency gain is needed at any rate (A6).
- **The checks.** The C3, C4 and C6 failures are not band-limit effects: they stand with the above-limit cells reported, not judged (P9). C6 runs at 1 and 5 kHz, below every limit. Oversampling would change none of the exit criteria's results.
- **The cost.** A linear-phase 2x resampler's round trip is about 54 samples (1.22 ms) at 44.1 kHz and 31 samples (0.64 ms) at 48 kHz for 80 dB, or 69 and 39 samples (1.56 and 0.80 ms) for 100 dB ([`data/oversampling-latency.txt`](data/oversampling-latency.txt); Kaiser estimates, not designed filters). A minimum-phase resampler adds no latency, but its phase error falls in band near 20 kHz, the frequencies the realisation already struggles with. That error has not been computed.

**Options.**

- **(a) Zero latency at every rate** (the present decision). Full band at 88.2/96 kHz; at 44.1/48 kHz the band limits stand, and P9 decides how the cells above them are reported.
- **(b) 2x linear-phase oversampling at 44.1/48 kHz.** Full band at every rate, at 0.64-1.56 ms of latency at those rates, which departs from the zero-latency requirement there (input spec §6.7).
- **(c) 2x minimum-phase oversampling at 44.1/48 kHz.** No latency; its in-band phase error near 20 kHz needs its own check against the 1 deg share before it can be chosen.
- **(d) Both (a) and (b), as a user choice.** A product option, and so a scope decision for the operator.

**Recommendation: keep (a), and decide again once C2-C4 and C6 agree.** On this evidence the failures that keep Milestone 1 open lie below the band limits, and oversampling would not move them. The detector chain's Nyquist error needs a better realisation at any rate (A6). Option (c) cannot be judged until its phase error is computed. Once the control path agrees, the 44.1/48 kHz band limit becomes the largest known error left. That is the point at which to compute (c)'s phase error and choose between (a), (c) and (d).

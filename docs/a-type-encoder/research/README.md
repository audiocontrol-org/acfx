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
| Oversampling at 44.1/48 kHz | Zero latency stands; the question is taken up at Task 10 with the figures | [`filters.md`](filters.md), "Operator proposal: oversampling" |
| Limiter lab | gain | [`block-model.md`](block-model.md) |

## Milestone 1 exit criteria

These are the §11 Milestone 1 exit criteria as the write-up design states them (§2, Goals), plus the design record's addition (§9, item 1). The "where met" column is filled in at Task 10.

| Criterion | Where met |
|---|---|
| The architecture is understood well enough to prototype. | Filled in at Task 10. |
| Known uncertainties are documented. | Filled in at Task 10. |
| Reference behaviour and validation targets are defined. | Filled in at Task 10. |
| Operator-approved reference curves are vendored into acfx (design record §9, item 1). | Filled in at Task 10. |

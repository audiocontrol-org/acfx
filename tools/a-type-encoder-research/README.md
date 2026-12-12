The A-type encoder research tooling: analysis scripts and a validating reader for the vendored reference fixtures (C1-C6) in `tests/fixtures/a-type-encoder/reference/`. This package holds no product code.

Setup and tests:

    cd tools/a-type-encoder-research
    bun install
    bun test
    bun run typecheck

Running a script: `bun run scripts/<name>.ts`. Each script is listed here as it is added, with its inputs and outputs.

Card values: `docs/a-type-encoder/research/data/card-values.json` holds the CAT22 card values the write-up cites, read from audio-circuits at the `auditCommit` it records (loader: `@/card-values`). Numeric parts are `entries` in SI units; transistors and diodes are `semiconductors` (`{designator, type, evidenceClass, source}`). A part with no tolerance mark on the sheet carries the sheet key's default explicitly (`toleranceDefaults`: resistor 0.05, capacitor 0.2), not null; fitted, supplied and model parameters carry `tolerance: null`. FET parameters use units "V", "A/V^2", "1/V" and "F". Device-model parameters (`SPF321.*`, `1N914.*`, `SFD108.*`, `BC169.BF`) are read from the model files in `lib/sim/models/` (`@/audit-models`), all classed Estimated; the revision check covers those files. The encoder's nominal rails (`rail_18v`, `rail_10v`, `rail_9v1`, `rail_3v8`, `rail_3v2`, unit "V", Documented) come from `CAT22_ENCODER_RAILS` in `circuits/cat22/composition.ts`.

- `scripts/build-card-values.ts <checkout> <auditCommit>` regenerates the JSON (refuses unless HEAD is `auditCommit` and `circuits/cat22` is clean).
- `scripts/verify-card-values.ts <checkout>` re-reads the checkout and compares every entry; exit 2 on a wrong revision or local changes, exit 1 on any mismatch. Its output is committed as `card-values-verify.txt`. Both import the audio-circuits modules directly from the checkout.

Band filters (Task 3; write-up `docs/a-type-encoder/research/filters.md`). The modules:

- `@/band-filters`: analog transfer functions of the input low-pass and bands 1-4, from card values (buffers taken as ideal).
- `@/sos-design`: one optimised second-order-section design.
- `@/realisation`: the chosen zero-latency realisation (`discretise`, `realise`), its error, and `bandLimitHz`.
- `@/band-limit`: the band-limit scan, refined around every pole and zero.
- `@/filter-features`: poles and zeros as frequency features (width, Q) and the feature screen the selection applies.
- `@/design-cache`: a disk cache of optimised designs in `.design-cache.json` (git-ignored), keyed by the full input, so a relaunched script or the tests reuse finished designs. Delete the file to recompute.
- `@/feasibility`: a convex lower bound on what any stable, causal, non-oversampled realisation can reach.

The scripts (the first two take several minutes each on an empty design cache; run them detached, for example `nohup bun scripts/filters-report.ts > report.txt &`, and they resume from the cache if relaunched):

- `scripts/filters-report.ts` writes `docs/a-type-encoder/research/data/filters-report.txt`. It gives each block's analog response, band 2's weights, and per sample rate (44.1, 48, 88.2, 96 kHz) the realisation's error, band limits and coefficients.
- `scripts/realisation-feasibility.ts` writes `data/realisation-feasibility.txt`: per block and rate, the bound, the bilinear transform's error and the chosen realisation's error.
- `scripts/oversampling-latency.ts` writes `data/oversampling-latency.txt`: Kaiser estimates of a 2x resampler's round-trip latency.

Detector, rectifier and integrator (Task 4; write-up `docs/a-type-encoder/research/detector.md`). The modules:

- `@/detector`: `DetectorBand` and `detectorBand(band)` (weights, amplifier gain, attack, release, evidence), the time-constant breakdown and the linearised chain per state.
- `@/diode`: piecewise-linear diodes (Estimated) as tangents to the 1N914 and SFD108 models at a stated current.
- `@/detector-amplifier`: Estimated corrections (finite Qn07 gain, coupling corners, rectifier rest point).
- `@/detector-loop`: the loop-resolution error bound (DC-referenced) against the continuous loop as a function of the loop gain T0, for the instantaneous solve and the one-sample delay; throws only on a negative T0, an unstable loop, a resolution error of the whole DC level, or a failed solve.
- `@/loop-solver`: the Task 4 loop-resolution measurement's per-sample solve of the **linearised** loop (a bracketed Newton solve of the monotone loop equation), run sample by sample so its error is measured against the exact discrete closed loop. The block model does not use it: its non-linear loop is solved by a bracketed secant (Illinois) search on g(c) = c − c'(c) in `@/compressor-sim` (Task 9).
- `@/detector-exp`: the rectifier with exponential 1N914 diodes in place of the 0.1 mA PWL tangent. It is a sensitivity only (not scored, not adopted), selected by the compressor option `rectifier: "exponential"` and reported by `scripts/plausibility.ts`.

`scripts/detector-report.ts` writes `docs/a-type-encoder/research/data/detector-report.txt` (about 20 s).

`bun test` takes several minutes on an empty design cache (the 44.1/48 kHz selection runs many designs) and seconds once the cache holds them. The tests that need the designs set their own long timeouts (`test/filter-features.test.ts`, and the `beforeAll` warm-up in `test/block-sim.test.ts`), so a cold run passes; it is just slow.

Scripts: `src/fixtures.ts` exports `loadFixture`, `column` and `FIXTURE_DIR`. Import it as `@/fixtures`.

Provenance table (Task 10; `docs/a-type-encoder/research/provenance.md`). `scripts/provenance-table.ts` writes it from the card values, the Task 3 and 4 code with `data/filters-report.txt` (`@/filters-report-file`), and `data/gain-law-fit.json`. The rows are built in `@/provenance-filters`, `@/provenance-detector`, `@/provenance-gain` and `@/provenance-sums`; `@/provenance` computes each row's evidence class from its inputs (a fit is always Estimated) and renders the table. `test/provenance.test.ts` checks every row and that the committed file is the generator's output, so rerun the script after changing any input.

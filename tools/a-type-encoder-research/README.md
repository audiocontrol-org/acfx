The A-type encoder research tooling: analysis scripts and a validating reader for the vendored reference fixtures (C1-C6) in `tests/fixtures/a-type-encoder/reference/`. This package holds no product code.

Setup and tests:

    cd tools/a-type-encoder-research
    bun install
    bun test
    bun run typecheck

Running a script: `bun run scripts/<name>.ts`. Each script is listed here as it is added, with its inputs and outputs.

Card values: `docs/a-type-encoder/research/data/card-values.json` holds the CAT22 card values the write-up cites, read from audio-circuits at the `auditCommit` it records (loader: `@/card-values`). Numeric parts are `entries` in SI units; transistors and diodes are `semiconductors` (`{designator, type, evidenceClass, source}`). A part with no tolerance mark on the sheet carries the sheet key's default explicitly (`toleranceDefaults`: resistor 0.05, capacitor 0.2), not null; fitted, supplied and model parameters carry `tolerance: null`. FET parameters use units "V", "A/V^2", "1/V" and "F".

- `scripts/build-card-values.ts <checkout> <auditCommit>` regenerates the JSON (refuses unless HEAD is `auditCommit` and `circuits/cat22` is clean).
- `scripts/verify-card-values.ts <checkout>` re-reads the checkout and compares every entry; exit 2 on a wrong revision or local changes, exit 1 on any mismatch. Its output is committed as `card-values-verify.txt`. Both import the audio-circuits modules directly from the checkout.

Band filters (Task 3): `@/band-filters` gives the analog transfer functions of the input low-pass and bands 1-4 from card values (buffers taken as ideal); `@/realisation` the discrete realisation (optimised second-order sections) and its error; `@/feasibility` a convex lower bound on what any stable, causal, non-oversampled realisation can reach.

- `scripts/realisation-feasibility.ts` writes `docs/a-type-encoder/research/data/realisation-feasibility.txt`: per block and sample rate (44.1, 48, 88.2, 96 kHz), the bound, the bilinear transform's error and the optimised design's error.

Scripts: `src/fixtures.ts` exports `loadFixture`, `column` and `FIXTURE_DIR`. Import it as `@/fixtures`.

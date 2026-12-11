The A-type encoder research tooling: analysis scripts and a validating reader for the vendored reference fixtures (C1-C6) in `tests/fixtures/a-type-encoder/reference/`. This package holds no product code.

Setup and tests:

    cd tools/a-type-encoder-research
    bun install
    bun test
    bun run typecheck

Running a script: `bun run scripts/<name>.ts`. Each script is listed here as it is added, with its inputs and outputs.

Scripts: none yet. `src/fixtures.ts` exports `loadFixture`, `column` and `FIXTURE_DIR`. Import it as `@/fixtures`.

**Frozen as the reference for the C++ lab.** As of 2026-12-16 this tool is the reference for the C++ lab in `core/labs/a-type-encoder/` (design `docs/superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md` and its Correction; plan `docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md`). It is not extended. The C++ lab is built from it and checked against it. Its reports and tests stay as the research record.

The one addition is `scripts/cpp-reference.ts` and its three modules, `cpp-reference-tables.ts`, `cpp-reference-summing.ts` and `cpp-reference-fixture.ts`. It refuses to run if `src/`, `card-values.json` or `gain-law-fit.json` have local changes, or if the model fingerprint is not the reference's. Its commands:

- `bun scripts/cpp-reference.ts --write headers` writes the lab's three generated headers in `core/labs/a-type-encoder/`: `a-type-encoder-card-parameters.h`, `a-type-encoder-filter-tables.h` and `a-type-encoder-summing-tables.h`.
- `bun scripts/cpp-reference.ts --write fixture` writes `tests/fixtures/a-type-encoder/adopted-model-reference/adopted-model-reference.json` and its `README.md`. It refuses unless the headers on disk equal their regeneration.
- `--check headers` and `--check fixture` regenerate in memory and compare byte for byte with the files on disk. They exit 1 on any difference and print the first differing line.

Every output carries five stamps: the model fingerprint, the generator's sha256, the coefficients' sha256, and the sha256 of each vendored data file. The C++ tests check that the headers' stamps and the fixture's agree.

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

Detector elements (plan `docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md`; write-up `docs/a-type-encoder/research/plausibility.md`, "Detector elements against the card"). The detector's omitted elements, as sensitivities only (not scored, not adopted, not used to tune):

- the control-line leak;
- Qn09 on the BC169 stand-in's law with its base current;
- the two-anode rectifier with its bias path.

They are selected by the compressor option `detectorElements: "card"`, in the six variants with the elements of `@/detector-variants` (one per existing variant, each with its base's diode laws). `REST_ONLY_CONTROLS` there are the rest-only controls (decision 4(b)): diagnostics, not variants. The parameters `BC169.IS`, `BC169.NF`, `BC169.ISE` and `BC169.NE` are vendored beside `BC169.BF`. The modules:

- `@/qn09`: Qn09's forward-active law (IS, NF, BF and the ISE/NE recombination term), cut off at Vbe ≤ 0; the stand-in parameters it omits are listed in its header.
- `@/detector-elements-circuit`: the elements circuit in absolute volts per band, diode law and topology (`RECTIFIER_CONFIGS`: single source, two diodes, two diodes with the bias path; `CARD_ELEMENTS`). Its diode laws are the base variant's.
- `@/detector-elements-system`, `@/detector-elements-stamp`, `@/detector-elements-junctions`, `@/detector-elements-branch`, `@/detector-elements-currents`: the circuit as one Newton system per sample (preallocated workspace, junction models, each branch's current at a solution).
- `@/detector-elements-solve`: the joint solve (junction steps limited as ngspice's DEVpnjlim, PWL branches by region search, residual checks).
- `@/detector-rest`: the detector's own zero-signal rest per band, diode law and topology, solved with every capacitor open (`detectorRestFor`).
- `@/detector-elements-step`: one trapezoidal sample of the elements circuit.
- `@/detector-model`: the detector as the compressor reaches it: `classicDetector` (the block model's and the exponential sensitivities, unchanged), `elementsDetector`, and the rest-only control. A trial never changes the committed state.
- `@/detector-replay-elements`: open-loop replays from the card's traces: R2 under each rectifier configuration and form (`replayRectifierConfig`), R3 under the elements (`replayElementsFromTp66`), and the rest-only integrator replay (`replayIntegratorRestOnly`).
- `@/detector-stages-elements`: the detector-stages comparison's rows for the elements (decisions 4(b), 8-11 and 17). `@/detector-stages-elements-sections` runs the replays for the report, and `@/detector-stages-elements-report` formats them.
- `@/detector-discretisation`: the elements detector's discretisation error at 48 kHz, beside the classic detector's, printed in the detector-stages report as a numerical uncertainty (unscored).
- `@/detector-sensitivity-text` and `@/control-voltage-report`: text for the sensitivity report's base/counterpart pairs and the control-voltage report's "(ii) Rise" section.

Frozen copies of the detector steps, the compressor and the elements solve, taken before each change, are in `test/frozen/`. The tests compare the current code with them side by side, for bit-identity.

`scripts/bench-detector-elements.ts` (the plan's decision 13, the run-time gate) times a 2 s `controlVoltsAt` run under every variant and rest-only control, at 1 and 5 kHz and −40 and −20 dBV, one at a time, and then the replays on one cell. It projects the twelve-variant regeneration from the committed reports' run times. Run it alone, with nothing else running: `bun scripts/bench-detector-elements.ts`.

`bun test` takes several minutes on an empty design cache (the 44.1/48 kHz selection runs many designs) and seconds once the cache holds them. The tests that need the designs set their own long timeouts (`test/filter-features.test.ts`, and the `beforeAll` warm-up in `test/block-sim.test.ts`), so a cold run passes; it is just slow.

Scripts: `src/fixtures.ts` exports `loadFixture`, `column` and `FIXTURE_DIR`. Import it as `@/fixtures`.

Provenance table (Task 10; `docs/a-type-encoder/research/provenance.md`). `scripts/provenance-table.ts` writes it from the card values, the Task 3 and 4 code with `data/filters-report.txt` (`@/filters-report-file`), and `data/gain-law-fit.json`. The rows are built in `@/provenance-filters`, `@/provenance-detector`, `@/provenance-gain` and `@/provenance-sums`; `@/provenance` computes each row's evidence class from its inputs (a fit is always Estimated) and renders the table. `test/provenance.test.ts` checks every row and that the committed file is the generator's output, so rerun the script after changing any input.

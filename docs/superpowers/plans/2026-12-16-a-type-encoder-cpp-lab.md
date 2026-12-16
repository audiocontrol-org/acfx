# A-Type Encoder C++ Lab Implementation Plan (plan A)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: **approved by the operator, 2026-12-16, with every recommendation** (the equivalence inputs as the recommended sample: 6 of C3's 71 levels and 1 of its 8 frequencies per band, about 12 MB; the tolerance method as recommended, the figure itself set by the operator after the floor is measured; every other open decision as recommended; P9 and P10 confirmed as written).

This is plan A of two. Plan B, `docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-scoring.md`, holds the C1-C6 scoring rules, the parallel runner, the scored run, the write-up and the final hand-off. Plan B's rules task can run in parallel with this plan once Task 4 here (the JSON reader) is in.

**Goal:** Build the adopted model, `gain-corrected-exponential-all-with-elements`, as a C++ lab in `core/labs/a-type-encoder/`, real-time safe, and show it equivalent to the frozen TypeScript reference through a committed fixture, within a tolerance the operator approves from a measured floor. Measure its cost before the whole lab is built. Mark the TypeScript tool as the reference and record P8 and Milestone 1's closure. Nothing is tuned.

**Architecture:**
- **One generator script**, the only addition to the frozen TypeScript tool (design §3.4), writes from the tool's own modules and the vendored data: the parameter header, the per-rate coefficient tables (filters, make-up sections, the summing networks' trapezoidal step operators), and the equivalence fixture. Each output carries the tool's `modelFingerprint()` (which hashes `src/`, card-values.json and gain-law-fit.json), the generator scripts' content hash, and a hash of the generated coefficients (the fingerprint does not cover the filter coefficients: they come from the git-ignored optimiser cache, so the coefficient hash is what proves two outputs equal).
- **Shared primitives, laws only** (design Correction): the diode law with the recombination term and the series resistance as the reference treats it, the forward-active BJT law (the reference's law exactly), and junction limiting forward and reverse (the reference's `limitJunction`), under `core/primitives/circuit/models/`. Nothing else in `core/primitives/circuit/` changes.
- **The lab carries its own detector solver**, as `core/labs/component-abstractions`, `diode-clippers` and `opamp-stages` do: the reference's 13-unknown dense Newton system (anode 1, anode 2, tp67, tp66, tp65, the line; the rectifier junctions d1 and d2, the Dn04-Dn05 junction vj, Qn09's Vbe, the attack junctions a1 and a2, the release junction r), solved by Gaussian elimination with scaled partial pivoting (a zero or non-finite pivot is singular), the rest solved with every capacitor open, then a trial/accept trapezoidal step.
- **Summing networks** step by generated discrete operators, no circuit solve.
- **The cost gate comes first**, right after the detector step exists (Task 9), before the gain stage, compressor and encoder are built.
- **Checks:** unit tests with independently derived expectations, never agreement with the card; the equivalence tolerance proposed from a measured sensitivity floor (Task 13) before the comparison is read (Task 14); an allocation test.

**Tech Stack:** C++20 for test and tool targets; lab and primitive headers compile as C++17 (`acfx_core` is `cxx_std_17`). CMake 4.5.1 and Ninja from Homebrew, the presets, doctest, the allocation sentinel. TypeScript (strict) on Bun for the generator.

**Spec:**
- Design: `docs/superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md`, approved 2026-12-16, with its Correction (b02c2eb). This plan implements its §3.1, §3.2 and §3.4's tool README, plus the P8 and Milestone 1 record; plan B implements §3.3 and the rest of §3.4. Together they meet §6.
- Reference: `tools/a-type-encoder-research` at b02c2eb, model fingerprint 077f13213db8e0f0 (as the committed reports print it).
- Conventions: `docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md`.

## What the code holds

- `core/primitives/circuit/models/diode.h`: Shockley `Is·(exp(v/(n·Vt)) − 1)`, no recombination term (Dn07's SFD108 stand-in has ISR 2.787e-6 A, NR 1.954), no series resistance (1N914 RS 0.6458 Ω; SFD108 65.98 Ω), forward `pnjlim` only. There is no BJT anywhere in `core/`.
- The reference (detector-elements-system.ts, -solve.ts, -junctions.ts, qn09.ts, detector-rest.ts, detector-elements-step.ts): the rectifier junctions carry no RS; the Dn04-Dn05 pair is two identical 1N914 junctions with a common vj, its row 2·vj + 2·RS·I(vj) − (tp67 − tp66) = 0; the attack string's rows I1(a1) − I2(a2) = 0 and a1 + a2 + (RS1 + RS2)·I1(a1) − (tp65 − line) = 0; the release row r + RS·I(r) − (line − tp65) = 0; Qn09's row vbe − (tp66 − tp65) = 0, its base current leaving tp66 and its emitter current entering tp65; each capacitor its trapezoidal companion i = (v − base)/k, k = h/(2C), base = v + k·i, Cn10 behind Rn37 as (tp66 − base)/(Rn37 + k). Newton limits each junction step by `limitJunction` (pnjlim forward above vcrit with a step over 2·nvt; otherwise a negative proposal floored at −vold − 1 from vold > 0, or 2·vold − 1 from vold ≤ 0), with nvt = min(N, NR)·V_T and vcrit = nvt·ln(nvt/(√2·(IS + ISR))) per diode and the same with IS + ISE, min(NF, NE) for Qn09; converges when no step is limited and every |Δx| < 1e-14 V, within 200 iterations; checks every KCL residual under 1e-12 A + 16·ε·Σ|branch currents| and every capacitor's trapezoidal identity under 1e-12 V plus its rounding floor.
- The summing networks (summing-network.ts) step by mna.ts's `transientStepper`: a precomputed inverse of the nodal matrix with every capacitor at 2C/h, an input matrix, and per-capacitor history (geq·vPrev + iPrev). That operator is linear and time-invariant per configuration and rate.
- The band filters' realisations come from an optimiser whose cache (`.design-cache.json`) is git-ignored.
- The C++ build has no JSON reader. CMake and Ninja are at `/home/linuxbrew/.linuxbrew/bin`, not on PATH by default. The machine is an AMD Ryzen 3 3100: 4 cores, 8 threads, 15 GB shared with another project.

## Operator decisions for this plan

Settled and not reopened: the design and its Correction (the lab-local 13-unknown solver; only the laws and junction limiting in the primitives; generated discrete coefficients for the summing networks; the two-plan split); Qn09's law in the BJT primitive is the reference's exactly, zero at Vbe ≤ 0 (the smooth Gummel-Poon form would move tp65 by about 2.4e-9 V through rb = 35.79 kΩ during every cut-off); one generator script writing headers and fixture, stamped as above; JSON through nlohmann/json, host-only (v3.11.3 via CPM under `ACFX_BUILD_TESTS`, never linked by `acfx_core`); the lab harness is required by the lab-folder contract and is built (Task 16); P8 and Milestone 1 are recorded at the start (Task 1) and their figures updated in plan B's write-up; execution is subagent-driven with a separate implementer and reviewer per task.

Open, each a recommendation for the operator to approve or change:

1. **The equivalence inputs (design §3.2), a narrowing to put plainly.** Recommended set, about 12 MB of JSON at 17 significant digits:
   - **Rests:** per band, the reference's `detectorRest` for CARD_ELEMENTS under exponential-all.
   - **Sine bursts per band:** each band's compressor alone, 48 kHz, on its stimulus node, a sine on the test scale (peak √2·10^(L/20) V) at **6 of C3's 71 levels** (−60, −45, −30, −15, 0, +9.5 dBV) and **1 of C3's 8 frequencies per band** (band 1: 40 Hz; band 2: 1 kHz; band 3: 5 kHz; band 4: 15 kHz), 30 ms on then 30 ms off; every sample of y, `controlVolts()` and the four detector nodes. This is a narrowing of "sine bursts per band at the C3 levels"; the alternatives are all 71 levels (about 140 MB at one frequency) or all 8 frequencies at the 6 levels (about 50 MB), or a binary format.
   - **The detector-stages replay inputs:** the detector alone, open loop at 64 kHz from its own rest, driven by the card's signed splitter trace for each of the 16 traces (four bands × zero signal, −45, −40, −30 dBV), repeated for 2 s as detector-replay-elements.ts does; the drive and every sample of tp67, tp66, tp65 and the line over the last two trace periods (2560 samples), and every 128th sample over the run.
   - **A step:** the whole encoder, stock, 48 kHz, 1 kHz on pin 10 from −50 to −30 dBV at 0.25 s, 0.75 s; every sample of tp33, pin 8, pin 4 and the four control voltages.
   - **Recommended: this set**, stating the narrowing in the fixture's README.
   - Operator, 2026-12-16: the fixture is 22.35 MB — bursts 10.4, replays 5.2, step 6.7 — accepted as is; the 12 MB estimate counted only the bursts.
2. **The equivalence tolerance, by measurement.** Task 13 measures the C++ lab's own sensitivity floor per trace, without reading the fixture: each trace is rerun with the loop tolerance at 0.5e-12 V, the Newton step tolerance at 5e-15 V, and the input perturbed by +1 and −1 ulp per sample; the floor is the largest |difference| from the nominal run over these reruns. The proposal is then:
   - voltage traces: 10 × the floor, capped at 1% of the tightest criterion tolerance the trace feeds (validation-method.md: ±0.5 dB for C1, C3, C4, C5; ±2 deg for C2's studio trick; so 0.005 dB as a relative amplitude, 5.8e-4 × the trace's peak, and 0.02 deg of relative phase, for y, tp33, pin 8, pin 4; for control voltages, the voltage whose gain effect through the attenuator's slope at the trace's operating point is 0.005 dB);
   - currents at rest: the node tolerance × the local small-signal conductance (I_E0: × gE at rest; I_B0: × gB);
   - d₀ and Vbe0 (differences of two nodes): 2 × the node tolerance.
   - The reason for measuring rather than arguing: the loop and the detector are dissipative, but a difference of rounding size can move a decision point (which side the bracket expands to, the Illinois iteration count, the sample at which Qn09 cuts off), and the size of that effect is not knowable in advance.
   - The final figure is the operator's: Task 13 stops and presents the measured floor, the proposed figures and their caps. If Task 14 then fails, the cause is diagnosed and reported; the tolerance is not widened and nothing is adjusted to fit the fixture.
   - **Recommended: this method.**
   - **Operator, 2026-12-16 (after Task 13): the proposals are approved as computed** (979b584):
     - 10 × the floor per trace and channel, with the caps as computed; no cap binds;
     - where a channel's floor is exactly 0, its tolerance is the candidate minimum: 10 × the same band's zero-signal replay floor (8.9e-15 V in bands 1-2, 4.4e-15 V in bands 3-4), for node voltages and for the zero-floor burst and replay channels alike;
     - the rest's iE0 and iB0: that node tolerance × gE and × gB at rest; d0 and Vbe0: 2 × the node tolerance.
     - The floors come from Task 13's test (`tests/core/a-type-encoder-sensitivity-floor-test.cpp`); Task 14 applies them.
3. **Floating-point contraction.** Recommended: `-ffp-contract=off` on every target that compiles the lab (`acfx_core_tests`, the lab harness, plan B's scoring tool), set in CMake, so no compiler fuses multiply-adds that the reference rounds separately. The alternative is the compiler default (GCC on x86-64 without `-march` does not emit FMA, but nothing pins that).
   - Operator, 2026-12-16 (after Tasks 4-5): the flag is not set on `acfx_core_tests`, so the rest of the suite keeps the compiler's default. The lab's tests build into their own executable, `acfx_a_type_encoder_tests` (`tests/a-type-encoder-tests.cmake`, included from `tests/CMakeLists.txt`, registered with ctest per test case), with `-ffp-contract=off` on the whole target, nlohmann/json linked, `tools/` on its include path and the three `ACFX_A_TYPE_ENCODER_*_DIR` definitions. Every later lab test goes there; the lab harness and plan B's scoring tool keep the flag as before.
4. **The limiter table.** The table is 16001 points per band, each point a bisection of a diode with RS (limiter.ts), about 0.1 s per band to build; plan B prepares an encoder per run, about 2700 runs. Options: (a) build each band's table once per process, immutable, shared read-only by every encoder (`LimiterTables`, prepared once and passed to `prepare()`); (b) build it in every `prepare()`; (c) generate it into a data file read by the host (the lab would then need file input, which the core must not do). **Recommended: (a).**
5. **The summing networks' generated form.** (a) The reference's own trapezoidal step operator per network, configuration and rate: the inverted nodal matrix, the input matrix and each capacitor's geq and terminal map, so the C++ performs the reference's arithmetic; (b) bilinear transfer functions per input. **Recommended: (a).** Configurations: stock, studio trick, all off and each band alone (seven line networks); the addition network is the same for all.
6. **Rates generated.** 48 kHz for everything; 64 and 320 kHz for plan B's C6 at 64 samples per cycle (plan B, decision 4). **Recommended: generate all three now**; the cost is a few table entries.
7. **A failure inside `process()`.** The reference throws; `process()` may not. Recommended: the encoder records the first failure by value (band, sample index, kind: no convergence, singular pivot, a residual over its limit, a limiter drive beyond the table, no loop bracket) in a sticky status; from that sample on it stops solving and writes quiet NaN to every output. This is not a fallback: no value is fabricated and the failure stays visible. Every test and plan B's runner check the status after a run and treat a failure as an error naming it. The effect plan must revisit this for a product audio path. Alternative: keep the non-converged iterate and flag it.

## Global Constraints

- **Where.** `/home/orion/work/acfx-work/dolby-a-encoder`, branch `feature/dolby-a-encoder`; `git pull` before each task.
- **Toolchain.** Prepend to PATH in every shell: `export PATH=/home/linuxbrew/.linuxbrew/bin:$HOME/.bun/bin:$PATH`.
- **Memory.** Before every build, `free -h`. Build with `-j 4` when "available" is at least 6 GiB, otherwise `-j 2`. While a build runs, watch memory from a background loop (`while sleep 30; do free -h | sed -n 2p; done > <scratchpad>/free.log &`, stopped afterwards by its PID). Never build while the generator, the full ctest run or a benchmark runs; never two of those at once. Long runs go detached (`nohup ... > <scratchpad>/<name>.log 2>&1 &`) and are watched with bounded waits.
- **Commands.**
  - Configure once: `cmake --preset test`. Build: `cmake --build --preset test --target acfx_a_type_encoder_tests -j 4` (or `-j 2`); the full suite also needs `--target acfx_core_tests` (operator, 2026-12-16: the lab's tests are their own executable, decision 3).
  - Focused tests: `./build/test/tests/acfx_a_type_encoder_tests -ts="a-type-encoder*"`, or the whole lab executable with no filter (each new file declares `TEST_SUITE("a-type-encoder <area>")`; the primitive laws use `TEST_SUITE("junction laws")`, run with `-ts="junction laws"`). A new lab test source is added to `tests/a-type-encoder-tests.cmake`, not to `acfx_core_tests`' list.
  - Full suite: `ctest --preset test` (detached). Portability: `scripts/check-portability.sh`.
  - TypeScript: `tools/a-type-encoder-research/node_modules/.bin/tsc --noEmit -p tools/a-type-encoder-research`.
- **C++.**
  - Lab namespace `acfx::labs::a_type_encoder`; includes `"primitives/..."`, `"labs/a-type-encoder/..."`, `"dsp/..."`.
  - Files at 500 lines or fewer, tests and generated headers included.
  - Each new file opens with a header comment: what it models, what it omits, and the reference module it follows.
  - Descriptive names; no numeric prefixes or version numbers in any name or format string.
  - No `process()`, `step()`, `trial()` or `accept()` path allocates, locks or throws. Fixed-capacity `std::array` for the 13-unknown system and its scratch; anything else sized in `prepare()`, never resized.
  - No fallbacks outside tests: a missing rate table, band or fixture field throws at `prepare()` or load, naming it. The new `Diode` fields default to the existing behaviour (`Isr = 0`, `nr = 1`, `Rs = 0`), stated in the header; `evaluate`, `vCrit` and `limitJunctionVoltage` stay unchanged.
  - The solver tolerances (loop 1e-12 V, Newton step 1e-14 V, 200 iterations, 100 loop evaluations) are named constants equal to the reference's, passed explicitly in a `SolverTolerances` struct so Task 13 can perturb them; no default arguments.
- **The reference is frozen.** Nothing under the tool's `src/`, `test/` or existing scripts changes; the generator lives in `scripts/`.
- **Tests.** Expectations come from closed forms, hand-solved networks (bisection written in the test), circuit identities, or finite differences of the module's own residuals for its Jacobian. Never agreement with the card. Equivalence reads the fixture only.
- **Process.** Commit and push each unit by explicit path. No AI or Claude attribution in commit messages. No hooks; never `--no-verify`; never bare `git stash`. An agent never authors the acceptance criteria for its own artifact. No temporal project-management terms, no "production-ready", no baseless statistics.

## Review Focus

1. **The reference's equations, exactly.** The 13 rows and their Jacobian as "What the code holds" lists them; the limits; the convergence test; the rest start (anodes 3.8 V, tp67 3.4 V, tp66 = tp67, tp65 = tp66 − 0.55 V, line = tp65 − 0.05 V, d1 = d2 = 3.8 − 3.4, vj = (tp67 − tp66)/2, vbe = tp66 − tp65, a1 = a2 = (tp65 − line)/2, r = line − tp65); the step's start from the last accepted solution; the loop solve (bracket from the committed line, step 1e-3 doubling to 1e3, Illinois, 1e-12 V, 100 evaluations, re-evaluation at the root); the frames (every node relative to its own rest; control volts = baselineControlV + line).
2. **Primitives' existing behaviour.** `Diode::evaluate`, `vCrit`, `limitJunctionVoltage` bit-identical to a frozen copy; full suite green.
3. **Real-time safety.** Nothing allocates, locks or throws in the audio path (Task 15).
4. **Independent expectations** in every unit test.
5. **The cost gate** is applied before the gain stage is built (Task 9), with measured, not assumed, parallel speed-up.
6. **The tolerance** is proposed from the measured floor before the fixture comparison is read (Tasks 13, 14).
7. **The generated data** is reproducible (`--check`) and checked against the vendored data (Task 4).
8. **Nothing tuned.**

---

### Task 0: Toolchain check and baseline

**Outcome (2026-12-16).** g++ 15.2.0; the `test` preset uses Unix Makefiles. Four tests needed a standard header GCC 15 no longer includes transitively (ccf18e7). Baseline: 1023 of 1026 pass in 3.6 s. Three pre-existing Linux failures, outside the encoder, are the known baseline (operator, 2026-12-16: proceed, fix separately): `templated float default reproduces the pre-template golden bit-exactly` (modulated-delay golden; corrected 2026-12-16 after the Tasks 4-5 review: the golden matches exactly with FMA contraction on, `-O2 -mfma -ffp-contract=fast`, so this failure is the macOS build's fused multiply-adds, not libm), `AR2+AR3: overflow and underflow in sequence` (aborts), and `FR-046a/FR-046b: one full arrival-to-reply pass allocates nothing across all five named stages` (Nucleo adapter). Every later task checks that no test beyond these three fails. Reference fingerprint 077f13213db8e0f0 confirmed.

- [ ] **Step 1:** `git pull`; `free -h`; `cmake --version` (expect 4.5.1, ≥ 3.21), `ninja --version`, `g++ --version`.
- [ ] **Step 2:** `cmake --preset test`; build `acfx_core_tests` (memory rule above); record wall time and the peak from the background `free` loop.
- [ ] **Step 3:** `ctest --preset test` (detached). Expected: all pass; record the count. Any failure stops the plan and is reported.
- [ ] **Step 4:** In `tools/a-type-encoder-research`: `bun -e 'import { modelFingerprint } from "./src/run-cache.ts"; console.log(modelFingerprint())'`. Expected 077f13213db8e0f0; otherwise stop.
- [ ] **Step 5:** Nothing to commit; report the figures.

### Task 1: Record P8 and Milestone 1's closure

**Files:** Modify `docs/a-type-encoder/research/README.md`: the P8 row's status, "Decided, 2026-12-16: the circuit-model detector adopted (the detector half of the hybrid); the FET stage stays the block gain law", citing the design; the Milestone 1 exit section, "closed by the operator on 2026-12-16 with the gaps stated as known exceptions; the C++ lab starts Milestone 2", each exception named with its figures from the committed reports (C2's studio trick, C3, C4, C6, and the deferred direct-path unity target P15).

- [ ] **Step 1:** Edit. Check every figure the new text quotes against its source report with a scratch script (each figure located by pattern); paste its output in the commit body.
- [ ] **Step 2: Commit and push.** "Research: P8 decided and Milestone 1 closed with stated exceptions (design 2026-12-16)".

### Task 2: The generator: headers and tables

**Files:**
- Create: `tools/a-type-encoder-research/scripts/cpp-reference.ts` (entry), `scripts/cpp-reference-tables.ts`, `scripts/cpp-reference-summing.ts` (each ≤ 500 lines).
- Create (generated): `core/labs/a-type-encoder/a-type-encoder-card-parameters.h`, `core/labs/a-type-encoder/a-type-encoder-filter-tables.h`, `core/labs/a-type-encoder/a-type-encoder-summing-tables.h` (split further if any passes 500 lines).

**Interfaces:**
- `bun scripts/cpp-reference.ts --write headers` / `--check headers`. `--check` regenerates in memory and compares everything except nothing: the outputs contain no commit hash, no date and no path that varies, so they are byte-reproducible. It exits 1 on any difference, printing the first differing line.
- Every header carries `kModelFingerprint` (`modelFingerprint()`), `kGeneratorSha256` (sha256 over the three generator scripts' bytes, in name order), `kCoefficientSha256` (sha256 over every generated number's 17-digit text, in output order), `kCardValuesSha256`, `kGainLawFitSha256`.
- `a-type-encoder-card-parameters.h` (namespace `acfx::labs::a_type_encoder::generated`):
  - `struct DiodeParameters { double is, n, rs, isr, nr; }` → `kDiode1N914` (isr 0, nr 1), `kDiodeSfd108` (diode.ts `diodeModel`).
  - `struct Qn09Parameters { double is, nf, bf, ise, ne; }` → `kQn09` (qn09.ts).
  - `kNominalKelvin = 300.15`; the lab forms V_T = k·T/q with diode.ts's constants.
  - `struct BandParameters` × 4: the raw card values the lab reads, each field commented with its designator, and the derived scalars, each commented with the function it came from: `theveninEb`, `rb`, `leakOhm`, `rail38`, `rail32`, `r33`…`c06` (`elementsCircuit(band, "exponential-all", CARD_ELEMENTS, baseline)`); `detectorWeightInput`, `detectorWeightOutput`, `amplifierGain` (detector.ts); `gainCorrection` (`GAIN_CORRECTION`); the gain law (`r0Ohm`, `pinchOffV`, `seriesOhm`, `gateScaleQn01`, `gateScaleQn02`, `sourceVoltsQn01`, `sourceVoltsQn02`, `baselineControlV`, `baselineGainDb1k`; gain-law-file.ts); `r06`, `r07`, `r08` (`attenuatorParts`); `limiterRthOhm` (`limiterNetwork`); `mixingResistorOhm`.
  - `outputSumGain`, `outputSumRecordScale` (`outputSum()`).
- `a-type-encoder-filter-tables.h`: `struct DigitalFilterTable { double sampleRateHz; int order; double b[kMaxFilterOrder + 1]; double a[kMaxFilterOrder + 1]; }`; per rate in decision 6's set: `inputLowPass`, `bandFilter[4]` (`discretise`), `makeup[4]` (the bilinear of M(s)/|M(1 kHz)| as compressor-sim.ts forms it); `kBandLimit48kHz` for the input low-pass and bands 1-4 (`bandLimitHz(tf, 48000, 0.1, 1)`, for plan B's P9).
- `a-type-encoder-summing-tables.h` (decision 5(a)): per rate, the addition network's operator and each of the seven line-network configurations' operators: `nodes`, `inputs`, `inverse[n][n]`, `inputMatrix[n][k]`, per capacitor `geq` and its terminals (unknown index or input index), and the indices of `line`, `pin8` and `tp61`. The script builds them with mna.ts's own `transientStepper` construction applied to `lineNetlist(bandsOn)` and `additionNetlist()`; it first asserts that stepping its tables in TypeScript over 1000 samples of random inputs reproduces `transientStepper`'s voltages bit for bit.
- [ ] **Step 1:** Write the scripts. Every value comes from the tool's modules, never typed; numbers printed with `toPrecision(17)`. The script refuses to write if `git status --short` on the tool's `src/`, card-values.json or gain-law-fit.json is not empty, or if `modelFingerprint()` is not 077f13213db8e0f0.
- [ ] **Step 2:** `cd tools/a-type-encoder-research && bun scripts/cpp-reference.ts --write headers` (detached if the design cache is cold), then `--check headers`: exit 0. Typecheck. `git status --short tools/a-type-encoder-research/src` empty.
- [ ] **Step 3: Commit and push** the scripts and headers. "Research: generator for the C++ lab's parameter, filter and summing tables".

### Task 3: The generator: the reference fixture

**Files:** Modify `scripts/cpp-reference.ts` (add `scripts/cpp-reference-fixture.ts`). Create (generated) `tests/fixtures/a-type-encoder/adopted-model-reference/adopted-model-reference.json` and its `README.md` (contents per decision 1, the narrowing stated, the generator command, the stamps, "generated: regenerate, never edit").

**Interfaces:** `--write fixture` / `--check fixture`. The JSON: `format` ("acfx a-type-encoder adopted-model reference"), the five stamps, `options` (the adopted variant's options read from `DETECTOR_VARIANTS` by id), then `rests`, `bursts`, `replays`, `step`, each with its inputs and outputs. Produced through the reference's entry points: `detectorRest(elementsCircuit(...), null)`; `createCompressor(lawFor(loadGainLaws(), band), 48000, options)` (`step`, `controlVolts`, `lastSample`); for replays `elementsRestState` and `elementsStep` with `{ node: "splitter", a }` at h = 1/64000, the trace from `loadDetectorStagesTraces` repeated by `periodic`; for the step `createBlockModel({ bandsOn: BANDS_ON.stock }, 48000, options)` one sample per `process`.
- [ ] **Step 1:** Write it. Before writing it asserts the options equal `{ detectorGainScale: GAIN_CORRECTION, diodeLaw: "exponential-all", detectorElements: "card" }` and that its stamps equal the headers'.
- [ ] **Step 2:** Run detached, then `--check fixture`: exit 0. Report the size. Typecheck.
- [ ] **Step 3: Commit and push.** "Research: the adopted model's reference fixture for the C++ equivalence tests".

### Task 4: JSON for host code; build flags; the generated data checked

**Files:**
- Modify: `cmake/dependencies.cmake` (under `if(ACFX_BUILD_TESTS)`: `CPMAddPackage(NAME nlohmann_json GITHUB_REPOSITORY nlohmann/json GIT_TAG v3.11.3)`); `tests/CMakeLists.txt` (add the new test sources as each task creates them; link `nlohmann_json::nlohmann_json`; `target_compile_options(acfx_core_tests PRIVATE -ffp-contract=off)` under decision 3; compile definitions `ACFX_A_TYPE_ENCODER_FIXTURE_DIR`, `ACFX_A_TYPE_ENCODER_REFERENCE_DIR`, `ACFX_A_TYPE_ENCODER_RESEARCH_DATA_DIR`, absolute, as `ACFX_MODULATED_DELAY_GOLDEN`; `tools/` on the include path for plan B). As built after the operator's ruling of 2026-12-16 (decision 3): the link, the flag, the definitions and `tools/` are on `acfx_a_type_encoder_tests` in `tests/a-type-encoder-tests.cmake`, and `acfx_core_tests` is as it was before Task 4.
- Create: `tests/support/a-type-encoder-json.h`, `tests/core/a-type-encoder-parameters-test.cpp`.

- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder parameters")`):
  - every raw designator field equals its `card-values.json` entry exactly, every gain-law field its `gain-law-fit.json` value;
  - derived scalars recomputed in the test from the raw ones, formulas written there: theveninEb = rail_9v1·Rn38/(Rn38 + Rn39); rb = Rn38 ∥ Rn39; leakOhm = Rn10 + Rn11 ∥ Rn12; weights Rn25/(Rn25 + Rn26), Rn26/(Rn25 + Rn26); amplifierGain = Rn28/(Rn25 ∥ Rn26); gateScaleQn02 = Rn10/(Rn10 + Rn11 ∥ Rn12); gainCorrection = 10^(−0.97/20); within 1e-15 relative;
  - the headers' and the fixture's stamps are equal, and the card-values and gain-law-fit hashes equal sha256 of the files (computed in the test);
  - each filter table has a[0] = 1 and its poles inside the unit circle (Jury test in the test).
- [ ] **Step 2:** Configure, build, run the suite, then the full suite.
- [ ] **Step 3: Commit and push.** "Test: JSON reader for host tests; the generated tables checked against the vendored data".

### Task 5: The junction laws in the primitives

**Files:**
- Create: `tests/core/frozen/diode-frozen-<sha>.h` (verbatim copy, namespace `acfx::frozen_<sha>`, header "not core code"), `core/primitives/circuit/models/junction-limit.h`, `core/primitives/circuit/models/forward-active-bjt.h`, `tests/core/junction-laws-test.cpp`.
- Modify: `core/primitives/circuit/models/diode.h`; `core/primitives/README.md` (the circuit table); `tests/CMakeLists.txt` (as built: `tests/a-type-encoder-tests.cmake`, decision 3).

**Interfaces:**
- `junction-limit.h`: `struct JunctionLimit { double nvt, vcrit; };` `double limitJunctionStep(double vNew, double vOld, const JunctionLimit&) noexcept;` (the reference's `limitJunction`).
- `Diode` gains `double Isr = 0.0; double nr = 1.0; double Rs = 0.0;`, and `DiodeSample evaluateJunction(double vj) const noexcept` (Is·expm1(vj/(n·Vt)) plus, when Isr ≠ 0, Isr·expm1(vj/(nr·Vt)); its derivative), `JunctionLimit junctionLimit() const noexcept` (nvt = min(n, Isr > 0 ? nr : n)·Vt, vcrit = nvt·ln(nvt/(√2·(Is + Isr)))). Rs is carried for the caller's branch row, as the reference treats it; the law itself is at the junction voltage.
- `forward-active-bjt.h`: `struct BjtSample { double iC, iB, iE, gB, gE; bool active; };` `struct ForwardActiveBjt { double Is, nf, bf, Ise, ne, Vt; BjtSample evaluate(double vbe) const noexcept; JunctionLimit junctionLimit() const noexcept; };` — the reference's law (qn09.ts), zero at Vbe ≤ 0; the header lists every omitted Gummel-Poon parameter and the collector side. No netlist element: the laws are physics only.
- **Operator, 2026-12-16 (after the Tasks 4-5 review), a change to `core/primitives/circuit` beyond this task's list, approved:** the netlist solvers model the Shockley law only, so `NewtonSolver::plan` (`validateDiode`, newton-solver.h) and the three lab solvers (component-abstractions `newton-clipper.h`, diode-clippers `transient-clipper.h`, opamp-stages `opamp-clipper-solver.h`) throw `std::invalid_argument`, naming the component, for a diode with Isr ≠ 0, nr ≠ 1 or Rs ≠ 0 (`Diode::isShockleyOnly()`), rather than silently dropping the term; tested in `tests/core/diode-shockley-only-test.cpp` (in `acfx_core_tests`).
- [ ] **Step 1:** Freeze diode.h; side-by-side test: `evaluate`, `vCrit`, `limitJunctionVoltage` bit-identical to the frozen copy on −5..1 V in 10 mV steps for the existing tests' diode values.
- [ ] **Step 2: Failing tests** (`TEST_SUITE("junction laws")`), expectations from formulas in the test:
  - 1N914 (4.352e-9, 1.906): `evaluateJunction` = Is·expm1(v/(n·V_T)) within 1e-15 relative on −2..1 V; SFD108 (1.943e-5, 2.986, 2.787e-6, 1.954): both terms; g against central differences within 1e-6 relative;
  - limits: vcrit 1N914 ≈ 0.78366 V, SFD108 ≈ 0.37314 V, BC169 ≈ 0.67753 V (from IS + ISE, min(NF, NE)), computed in the test;
  - `limitJunctionStep`: (−3, 0.5) → −1.5; (−5, −0.2) → −1.4; (−0.3, 0.5) → −0.3; a large forward step above vcrit equals pnjlim's log step; small steps untouched;
  - BJT (BC169: 1.8e-14, 0.9955, 400, 5e-14, 1.46): Vbe(I_C) − Vbe(I_C0) = NF·V_T·ln((IS + I_C)/(IS + I_C0)), I_C0 = 20 µA, I_C 1 nA-1 mA, within 1e-12 V (inverse by bisection in the test); I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T)); I_E = I_C + I_B; everything 0 and inactive at Vbe ≤ 0; gB, gE against central differences.
- [ ] **Step 3:** Implement; run the suite, the side-by-side test, the full suite, portability.
- [ ] **Step 4: Commit and push.** "Primitives: diode recombination term and series resistance, forward-active BJT law, reverse junction limiting".

### Task 6: The detector system and its dense solve

**Files:**
- Create: `core/labs/a-type-encoder/dense-solve.h`, `core/labs/a-type-encoder/detector-system.h` (split into `detector-rows.h` if needed); `tests/core/a-type-encoder-detector-system-test.cpp`; `tests/a-type-encoder-tests.cmake`.

**Interfaces:**
- `dense-solve.h`: `template <int N> struct DenseScratch { std::array<double, N * N> a; std::array<double, N> b, x, scale; std::array<int, N> perm; };` `template <int N> int solveDenseInPlace(DenseScratch<N>&) noexcept;` — Gaussian elimination with scaled partial pivoting in the reference's operation order (solveDenseInPlace, detector-elements-solve.ts); returns −1, or the column whose pivot is zero or non-finite.
- `detector-system.h`: `enum class DriveNode { splitter, tp66 };` `struct DetectorElements { ... }` (the band's element values and the four junction laws from the generated parameters); `struct Companion { double k, v, i; }`; `struct StepMode { bool rest; Companion c08, c09, c10, c06; }`; `template <DriveNode D> struct DetectorLayout` (13 unknowns for the splitter drive, in the reference's order; 6 for the tp66 drive: tp65, line, vbe, a1, a2, r); `void evaluateInto(Workspace&, const DetectorElements&, const StepMode&, double drive, const double* x, bool atNodeVoltages) noexcept` — the rows and Jacobian as "What the code holds", and with `atNodeVoltages` every branch at its node voltages (the KCL check form); `ResidualCheck checkSolution(...) noexcept` (KCL and capacitor identities against their limits).
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder detector system")`):
  - `solveDenseInPlace` on a 13×13 matrix with a known solution (built in the test) within 1e-12 relative; a singular matrix returns its column; a NaN entry returns its column;
  - the Jacobian equals central differences of the rows at a random point near rest, within 1e-6 relative, for both drives and in rest and step modes;
  - at a hand-built consistent point (node voltages chosen, each junction set from its own row by bisection in the test), every row is within 1e-12 of 0;
  - each KCL row equals the sum of its branch currents written out in the test.
- [ ] **Step 2:** Implement; run; portability.
- [ ] **Step 3: Commit and push.** "Lab: the detector's 13-unknown system and dense solve".

### Task 7: The rest solve

**Files:** Create `core/labs/a-type-encoder/detector-newton.h`, `core/labs/a-type-encoder/detector-rest.h`, `tests/core/a-type-encoder-detector-hand.h` (doctest-free hand solves), `tests/core/a-type-encoder-detector-rest-test.cpp`; `tests/a-type-encoder-tests.cmake`.

**Interfaces:** `NewtonOutcome newtonSolve(Workspace&, const DetectorElements&, const StepMode&, double drive, std::array<double, 13>& x, const SolverTolerances&) noexcept` (limiting per junction with `limitJunctionStep` and each junction's limit; converged when no step limited and every |Δx| < tolerance; outcome: converged, not converged, singular with column, non-finite). `struct DetectorRest { double anode1, anode2, tp67, tp66, tp65, line, d0, iE0, iB0, vbe0, maxKclResidualA; std::array<double, 13> x; };` `DetectorRest solveDetectorRest(const DetectorElements&, const SolverTolerances&);` — from the reference's fixed start; throws (it runs in `prepare()`) naming band and residuals on failure. A tp66-driven rest takes the splitter rest's tp66, as `detectorRestFor`.
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder detector rest")`): per band, the rest equals an independent hand solve in `a-type-encoder-detector-hand.h` (nested scalar bisection with every law written out: the rectifier currents I_k = Is·expm1((3.8 − Rn33·I_k − P)/(n·V_T)), the pair's series law with RS, Qn09's law, the integrator strings, the leak), within 1e-9 V on every node; every KCL residual under its limit; d₀ = tp65 − line and Vbe0 = tp66 − tp65 exactly; the converged Newton's last step is unlimited and under 1e-14 V.
- [ ] **Step 2:** Implement; run; portability.
- [ ] **Step 3: Commit and push.** "Lab: the detector's own rest, solved with every capacitor open".

### Task 8: The detector step: trial and accept

**Files:** Create `core/labs/a-type-encoder/detector-circuit.h`, `tests/core/a-type-encoder-detector-step-test.cpp`; `tests/a-type-encoder-tests.cmake`.

**Interfaces:** `template <DriveNode D> class DetectorCircuit { public: void prepare(int band, double sampleRateHz, const SolverTolerances&); const DetectorRest& rest() const noexcept; double trial(double drive) noexcept; void accept() noexcept; double line() const noexcept; const DetectorSample& sample() const noexcept; const SolveStatus& status() const noexcept; };` — for the splitter drive, `drive` is the signed a (anode 1 takes +a through Cn09, anode 2 −a through Cn08); for the tp66 drive, tp66's departure from rest. Capacitor history at rest as `elementsRestState` (Cn09 = −anode 1, Cn08 = −anode 2, Cn10 = tp66, Cn06 = line, i = 0). Each trial starts Newton from the committed solution and commits nothing; a trial whose drive is bit-identical to the last one's from the same state returns it; `accept()` checks the residuals (KCL and capacitor identities) and commits, or records the failure (decision 7).
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder detector step")`), each derived in the test:
  - zero drive for 0.2 s keeps every node within 1 µV of rest;
  - a → −a gives the same tp67, tp66, tp65 and line within 1e-12 V (the test first asserts Rn33 = Rn34, Cn08 = Cn09);
  - every accepted step of a sine drive has every KCL and capacitor residual under its limit;
  - rejected trials interleaved change nothing: bit-identical to the run without them;
  - a falling drive takes Qn09 through cut-off with tp65 and the line continuous (no jump over twice the largest neighbouring step);
  - **the leak divider** (tp66 drive, as the reference's `{ node: "tp66" }`): tp66 held at rest + 1 mV, no integrator diode conducting (asserted); after 30 time constants the line's rise is the tp65 rise × leakOhm/(leakOhm + Rn40) within 1e-12 V, and the tp65 rise is 1 mV less Vbe(I_E) − Vbe(I_E0), I_E from the hand-solved KCL at tp65.
  - **Amendment, the leak divider. Operator, 2026-12-16: approved.** The expectation above cannot hold with exponential integrator diodes, which always conduct: at rest the attack string carries about 0.73% of Rn40's current, and the divider formula is off by about 2.1e-7 V per 1 mV. It is replaced by an independent DC hand solve of tp65's and the line's KCL with the diode laws (bisection in the test), tp65 and the line within 1e-12 V, plus the tp65 relation above (1 mV less Vbe(I_E) − Vbe(I_E0), within 1e-12 V); the divider formula's difference is printed. The test steps at 1 kHz, because at 48 kHz the line stalls about 2.2e-12 V short of DC once its per-step change falls below half an ulp.
- [ ] **Step 2:** Implement; run; portability.
- [ ] **Step 3: Commit and push.** "Lab: the detector's trapezoidal trial and accept".

### Task 9: The cost gate

Before anything else of the lab is built.

**Files:** Create `tests/core/a-type-encoder-cost-benchmark-test.cpp` (cases marked `* doctest::skip()`, run with `-tc="<name>" --no-skip`); `tests/a-type-encoder-tests.cmake`.

- [ ] **Step 1: Measure, with nothing else running:**
  - µs per detector trial, splitter drive at 48 kHz, on sines whose amplitudes give the burst levels of decision 1, bands 1-4, and at 320 kHz for band 3 at 5 kHz;
  - the `prepare()` cost of a detector (the rest solve) per band;
  - parallel throughput: the same fixed workload run as independent instances on 1, 2, 4, 6 and 8 threads (std::thread in the test); the measured speed-up at each count.
- [ ] **Step 2: Project** plan B's scored run per class, as cost per run × runs in the class:
  - band-samples per run from the run's length (C3 and C4: the first stop each run can take, 0.5 s or the 40-cycle minimum, with a second line assuming every run reaches 1 s; P10 runs likewise; C6: 6 s at its rate) × bands on (stock 4, studio trick 2, a single band 1, all off 0);
  - × trials per band-sample, taken as the TypeScript block-model loop's measured mean (3.0 to 5.2 evaluations, plausibility-report.txt "Loop solve"), both ends;
  - + the per-run `prepare()` cost (the all-off C3 runs cost only this and their filters);
  - classes: P10 rendered runs, C3 stock, studio trick and all off, C4 likewise, C6 at 48 kHz, at 64 kHz and at 320 kHz;
  - ÷ the measured speed-up at plan B's job count, longest runs scheduled first.
  The gain stage, filters and summing networks are not yet built; the projection adds 10% for them and says so.
- [ ] **Step 3: The gate.** If either end of the projection exceeds 900 s, stop and report the per-class figures to the operator, who decides before Task 10. Otherwise report them and continue.
- [ ] **Step 4: Commit and push** the benchmark, with the measurements in the commit body. "Lab: cost benchmark of the detector, and the projected scoring run".

**Operator, 2026-12-16 (after Task 9's gate failed).** Task 9 projected the scoring run at 1063-2657 s against 900 s, and showed the detector as ported (14-76 µs per band-sample: 3-5.2 trials of 4-14 µs plus a 1.7-3 µs accept) is about 3-15× too slow for real time on one core with four bands at 48 kHz. The operator chose to make the detector fast enough for real time now, before Task 10: reuse solver work across a sample's trials, start each solve nearer its answer, cut the loop's trials. Equivalence with the TypeScript reference is then shown within the measured tolerance (Task 13's floor method); bit-identity is expected to be lost. A speed-up investigation measures what each technique buys and its effect on the outputs, and its findings, the real-time target and the plan amendment go to the operator before Task 10 starts.

**Operator, 2026-12-16 (after the speed-up investigation).** The investigation (scratch, nothing committed) found tuning buys about 1.65-1.86×: warm-starting later trials from the previous trial (WARM) and starting `seriesCurrent`'s rtsafe from the converged junction voltage (FAST_CHECK), both bit-identical to the fixture; a rate-based stop (RATE_STOP) adds a little within 1.43e-13 V. Chord/Jacobian reuse, extrapolated starts, quadratic stops and a Schur elimination fail on loud band 3/4 cases. Real time needs a 5-10× reformulation. The operator chose:
- apply the bit-identical speed-ups (WARM, FAST_CHECK) now, before Task 10, as their own task with the fixture comparison kept bit-identical; RATE_STOP is not applied;
- finish plan A and score under plan B, with the scoring run allowed up to about 25 minutes (900 s gate raised to 1500 s for this one run);
- the real-time target for the plugin's encoder is **the whole four-band encoder at ≤ 50% of one core at 48 kHz, including every loop trial, with a worst-case single-sample check**; it is met by a reformulation designed as its own step after plan B, with this lab as its exact reference.

**Outcome of the speed-ups (2026-12-16).** WARM and FAST_CHECK are in `detector-circuit.h`, `detector-elements.h` (`seriesCurrent` takes a start) and `detector-system.h`, tested in `tests/core/a-type-encoder-detector-speedups-test.cpp`. The fixture's 4 rests and 16 replays are unchanged bit for bit (a scratch comparison; Task 14 owns the committed one). WARM cannot keep one Task 8 property bit for bit: rejected trials before the accepted one move where its Newton stops, within the step tolerance (Newton stops near the root, and where depends on where it starts). That test now holds the accepted steps to 1e-12 V of the run without them (measured: 2.1e-14 V; up to about 6e-14 V over bands 1-4 at 0.1-11.4 V). A new test checks bit for bit that trials never touch the committed state, and that a, b, a ends within 1e-12 V of a lone a (measured: 1.8e-15 V). **Operator, 2026-12-16: WARM kept although not bit-identical inside the loop (≤ ~1e-13 V on the fixture bursts); equivalence is shown within the measured-floor tolerance (Task 13); the Task 8 rejected-trials test is approved at 1e-12 V, with the bit-for-bit committed-state test kept.** For the same reason, the bursts and the step, which run the loop, are expected to differ from the fixture by rounding size; Task 14's tolerance covers that. Task 9's benchmark, rerun with a sample's first and later trials timed apart:
- first trial: 3.1-13.9 µs; later trials: 2.8-3.8 µs; accept: 0.8-2.1 µs (it was 1.7-3);
- serial: 3523 s low, 7760 s high (it was 5473 s and 13767 s);
- wall at 8 jobs: 795 s low, 1735 s high, with a measured 8-thread speed-up of 4.51. Another session's process held one core throughout this run. With Task 9's clean speed-up of 5.20 the same serial costs give about 689 s and 1504 s.
- With the assumed 3.0 and 5.2 trials, either way the high end was at or over the 1500 s gate.
- **Projection with the measured loop evaluations (after Task 11).** Task 9's method again, with these changes:
  - trials per band-sample are the band compressor's measured evaluations, at the measured level nearest each run's level; C6 at 320 kHz uses band 3's;
  - the speed-up is Task 9's clean 5.20 at 8 jobs;
  - low means each run's first stop, high means every run at least 1 s.
  - **With WARM: serial 3760 s and 5590 s, wall 735-1087 s, within the gate.**
  - **Without WARM (bit-identical): serial 5669 s and 8642 s, wall 1102-1674 s, over the gate at the high end.**
  - The measured evaluations per sample on decision 1's bursts are the same with and without WARM:

    | Band | −60 dBV | −45 dBV | −30 dBV | −15 dBV | 0 dBV | +9.5 dBV |
    |---|---|---|---|---|---|---|
    | 1 | 3.00 | 3.00 | 3.43 | 3.54 | 4.19 | 5.22 |
    | 2 | 3.00 | 3.00 | 3.42 | 3.42 | 3.88 | 5.10 |
    | 3 | 3.00 | 3.00 | 3.42 | 3.37 | 3.88 | 5.69 |
    | 4 | 3.00 | 3.00 | 3.44 | 3.34 | 3.86 | 5.71 |

  - Per class, serial seconds, low / high, with WARM (then without):
    - C3 stock: 1128 / 2000 (1777 / 3154)
    - C3 studio trick: 637 / 1127 (1170 / 2075)
    - C3 all off: 10 / 13
    - C4 stock: 388 / 587 (559 / 848)
    - C4 studio trick: 217 / 327 (360 / 544)
    - C4 all off: 6 / 7
    - C6 48 kHz: 234 (337)
    - C6 64 kHz: 156 (225)
    - C6 320 kHz: 684 (809)
    - P10: 300 / 457 (415 / 631)

### Task 10: The gain stage

**Files:** Create `core/labs/a-type-encoder/gain-stage.h`, `core/labs/a-type-encoder/limiter-tables.h`, `tests/core/a-type-encoder-gain-stage-test.cpp`; `tests/a-type-encoder-tests.cmake`.

**Interfaces** (gain-law.ts, gain-element.ts, limiter.ts, limiter-table.ts): `class LimiterTables { public: void build(); const LimiterTable& band(int) const; };` (decision 4(a): built once, read-only; node voltages 0..0.8 V in 16000 steps, drive = v + Rth·(I(v) − I(−v)), each terminal current by 200 bisections of vj + RS·I(vj) = v on [0, v]). `class GainStage { public: void prepare(int band, double sampleRateHz, const LimiterTables&); double attenuatorFactor(double controlV) const noexcept; double clip(double vth) noexcept; double g0() const noexcept; double makeupTrial(double u) const noexcept; void makeupAccept(double u) noexcept; };` — the attenuator against its baseline value; Rds = Rs + r0/(1 − Vgs/Vp), open at or below pinch-off; `clip` by binary search and linear interpolation, odd, a drive beyond the table recorded as a failure (decision 7); g0 = 10^(baselineGainDb1k/20)/smallSignalGain with smallSignalGain = h/drive[1].
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder gain stage")`): the factor is exactly 1 at baselineControlV; with Qn02 pinched off it equals the divider with that leg open (computed in the test); smallSignalGain equals 1/(1 + 2·Rth/(n·V_T/Is + RS)) within 1e-6 relative (the pair's conductance at 0 through RS, derived in the test; the finite first step's error is about 2e-7) [corrected after the Tasks 9-11 review: 2e-7 is the pair conductance's own first-step error; the gain dilutes it by Rth·G_pair/(1 + Rth·G_pair) to about 2.9e-10, and the test holds 1e-8]; `clip(−x) = −clip(x)`; a table node's drive clips to its node voltage exactly; a drive beyond the top records the failure and returns NaN; a rate without tables throws, naming it.
- [ ] **Step 2:** Implement; run; portability.
- [ ] **Step 3: Commit and push.** "Lab: the gain stage (attenuator law, limiter tables, make-up section)".

### Task 11: The band compressor

**Files:** Create `core/labs/a-type-encoder/band-compressor.h`, `tests/core/a-type-encoder-band-compressor-test.cpp`; `tests/a-type-encoder-tests.cmake`.

**Interfaces** (compressor-sim.ts): `template <class Detector> class BandCompressor { public: void prepare(int band, double sampleRateHz, const LimiterTables&, const SolverTolerances&); double step(double x) noexcept; double controlVolts() const noexcept; const DetectorSample& lastSample() const noexcept; const LoopStats& stats() const noexcept; const SolveStatus& status() const noexcept; };` — φ(c) = detector.trial(gain·(w_in·x + w_out·clip(g0·(b0·u + z1)))) with u = attenuatorFactor(baseline + c)·x and gain = amplifierGain·gainCorrection; the reference's bracket and Illinois iteration; re-evaluation at the root; accept; the make-up state advanced.

**Note from the Tasks 6-8 review:** after a failure the detector's `line()` and `sample()` keep the last accepted values (only `trial()` returns NaN), so decision 7's quiet NaN on every output is enforced at the compressor and encoder level: once a status is set, `step()`/`processSample()` write NaN to every output, `controlVolts()` and `lastSample()` included, rather than forwarding the detector's last good values.
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder band compressor")`): with a test-only linear detector (line' = α·line + β·|drive|) and a flat gain stage, c equals the fixed point solved in closed form within 1e-12 V and `stats` counts the evaluations; a fixed point 0.5 V from the start is bracketed; a test detector returning c + 1 records "no bracket" and outputs NaN, then stops solving (decision 7); the real detector at x = 0 for 0.2 s keeps `controlVolts()` within 1 µV of baselineControlV.
- [ ] **Step 2:** Implement; run; portability.
- [ ] **Step 3: Commit and push.** "Lab: the band compressor and its loop solve".

**Outcome (2026-12-16).** `band-compressor.h` takes a second template parameter, the gain stage (default `GainStage`), as a test seam: the closed-form test closes the loop over a linear gain stage. The compressor's failure kinds extend `SolveFailure` (`limiterDriveBeyondTable`, `noLoopBracket`, `loopNotConverged`), and `SolveStatus` gains `value` (the offending drive or input). The loop's measured trials per sample on decision 1's bursts (benchmark case "a-type-encoder cost: the band compressor's loop on the bursts"):
- 3.66 evaluations per sample on average: 3.00 at −60/−45 dBV, 3.3-3.9 from −30 to 0 dBV, 5.0-5.7 at +9.5 dBV, at most 18;
- a single fixture burst reaches 4.19 evaluations per sample (band 1 at 0 dBV, one burst; the benchmark's 3.86 averages four repeats);
- the benchmark's worst single sample is typically 60-90 µs, with outliers up to 680 µs that look like scheduling jitter (one sample can need 18 evaluations of up to 14 µs each); the real-time target's worst-case check needs a jitter-free measurement;
- the re-evaluation at the root returns the memoised trial;
- cost: 9.64 µs per band-sample on average, so the four bands take about 38.5 µs per sample, 185% of one core at 48 kHz.

A scratch comparison with the fixture's 24 bursts:
- the outputs are within 8.9e-14 V on every node and on y (bit-identical at −60 and −45 dBV);
- with WARM disabled the compressor is bit-identical to the reference on all 24 bursts, so WARM is the whole difference.

### Task 12: The summing networks and the encoder

**Files:** Create `core/labs/a-type-encoder/summing-networks.h`, `core/labs/a-type-encoder/encoder.h`, `tests/core/a-type-encoder-encoder-test.cpp`; `tests/a-type-encoder-tests.cmake`.

**Interfaces:** `class SummingStepper { public: void prepare(const SummingTable&); void step(const double* inputs) noexcept; double voltage(int node) const noexcept; };` — rhs = −inputMatrix·inputs + Σ capacitor history, v = inverse·rhs, each capacitor's v and i = geq·v − (geq·vPrev + iPrev) updated, in mna.ts's order. `struct EncoderTaps { double tp33, pin8, pin4; };` `class Encoder { public: void prepare(double sampleRateHz, const std::array<bool, 4>& bandsOn, const LimiterTables&, const SolverTolerances&); EncoderTaps processSample(double pin10) noexcept; void process(span<const double>, span<double> tp33, span<double> pin8, span<double> pin4) noexcept; double controlVolts(int band) const noexcept; const EncoderStatus& status() const noexcept; };` — block-sim.ts's order: input low-pass, each on band's filter and compressor (off bands not computed, their output 0), the line operator, the addition operator, pin 4 = gain·(v33 + recordScale·tp61). A bandsOn without a generated line configuration throws, naming it.
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder encoder")`): all off: pin 4 = gain × the input low-pass output computed in the test from the table's difference equation, within 1e-15 relative, tp61 = 0; one band's line gain at DC equals G_mix/(ΣG_mix,on + G_L), hand-solved, after 10 time constants within 1e-12; silence keeps every output within 1e-12 V of 0 and each control voltage within 1 µV of baseline; `process` equals `processSample` bit for bit; 44.1 kHz throws.
- [ ] **Step 2:** Implement; run; portability.
- [ ] **Step 3: Commit and push.** "Lab: the summing networks and the whole encoder".

**Outcome (2026-12-16), two deviations, accepted by the controller.**
- **(a) The one-band DC test waits longer than the plan says; its criterion is unchanged.** The plan waits 10 time constants. Here τ = C530/(G_mix + G_L) is about half a sample at 48 kHz, so the trapezoidal rule's pole for s = −1/τ, (1 − h/2τ)/(1 + h/2τ), is far from 0: about −0.065 in band 3 and −0.041 in band 4. The discrete transient falls only by |pole| per sample, so 10τ (6 samples) leaves 4e-7 V. The test runs until that pole's decay is under 1e-14, at most 12 samples; the expectation is still G_mix/(G_mix + G_L) within 1e-12 V.
- **(b) An off band's `controlVolts()` is quiet NaN,** since the reference does not compute that band.

Scratch comparison with the fixture's step: within 1.7e-15 V with WARM, bit-identical without it.

### Task 13: The sensitivity floor and the tolerance proposal

Decision 2. The fixture's outputs are not read in this task (its inputs are).

**Files:** Create `tests/core/a-type-encoder-sensitivity-floor-test.cpp` (cases marked skip, run by name); `tests/a-type-encoder-tests.cmake`.

- [ ] **Step 1:** For every trace of decision 1, run the C++ lab with the fixture's inputs at nominal tolerances, then with loop tolerance 0.5e-12 V, with Newton step tolerance 5e-15 V, and with the input at +1 ulp and at −1 ulp per sample (`std::nextafter`). Record per trace the largest |difference| from nominal (the floor), and the sample where it occurs.
- [ ] **Step 2:** Compute the proposal per decision 2 (10 × floor, capped; currents × conductance; d₀ and Vbe0 at 2 × node). Print a table: trace, floor, proposed tolerance, cap, whether the cap binds.
- [ ] **Step 3: Commit and push** the test with the table in the commit body. "Test: the C++ lab's sensitivity floor and the proposed equivalence tolerance".
- [ ] **Step 4: Stop.** The controller presents the table to the operator. The approved figures are recorded in this plan (decision 2) before Task 14.

### Task 14: Equivalence against the reference fixture

**Files:** Create `tests/support/a-type-encoder-reference.h` (fixture loading; the tolerance check reporting the worst sample, its index and both values), `tests/core/a-type-encoder-equivalence-detector-test.cpp` (rests, replays), `-compressor-test.cpp` (bursts), `-encoder-test.cpp` (step); `tests/a-type-encoder-tests.cmake`.

**Note from the Tasks 6-8 review:** after a failure the detector's `line()` and `sample()` keep the last accepted values (only `trial()` returns NaN), so decision 7's quiet NaN on every output is enforced at the compressor and encoder level: once a status is set, `step()`/`processSample()` write NaN to every output, `controlVolts()` and `lastSample()` included, rather than forwarding the detector's last good values.
- [ ] **Step 1: Tests** (`TEST_SUITE("a-type-encoder equivalence")`): each asserts the fixture's stamps equal the headers', drives the C++ lab with the fixture's inputs, and applies the approved tolerances to every recorded sample; each prints the worst difference per trace, pass or fail.
- [ ] **Step 2: Run.** Expected: PASS. A failure is diagnosed (trace, sample, first divergence) and reported; the tolerance is not changed.
- [ ] **Step 3: Commit and push**, worst differences in the body. "Test: the C++ lab against the TypeScript reference fixture".

**Amendment, operator 2026-12-16 (after the Tasks 12-17 review): a committed WARM-off bit-identity test.**
- A test-only seam turns WARM off: `SolverTolerances::warmStartLaterTrials`, default true, read once per trial. The default path is unchanged.
- With WARM off, the rests, replays, bursts and step must equal the fixture bit for bit (`tests/core/a-type-encoder-bit-identity-test.cpp`).
- The test documents that a platform whose libm differs in the last ulp (macOS) may need it marked Linux-only. It is not marked now.
- The runs behind both this test and the tolerance tests are in `tests/support/a-type-encoder-reference-runs.h`. They REQUIRE the fixture's shape first, so a short or empty fixture cannot pass vacuously:
  - 16 replays, each with a 2560-sample window and 1000 strided samples;
  - each burst's band and level exactly once, 2880 samples per trace;
  - non-empty channels.
- From the same review, the approved tolerances are now stored as the floors at full precision (%.17g) and applied as 10 × the floor. The earlier 3-significant-digit table was looser than approved for 99 of 215 channels, by up to 0.35%.

### Task 15: The allocation and real-time test

**Files:** Create `tests/core/a-type-encoder-no-allocation-test.cpp`; `tests/a-type-encoder-tests.cmake`.

**Note from the Tasks 6-8 review:** after a failure the detector's `line()` and `sample()` keep the last accepted values (only `trial()` returns NaN), so decision 7's quiet NaN on every output is enforced at the compressor and encoder level: once a status is set, `step()`/`processSample()` write NaN to every output, `controlVolts()` and `lastSample()` included, rather than forwarding the detector's last good values.
- [ ] **Step 1:** As compressor-no-allocation-test.cpp: build `LimiterTables`, prepare encoders (stock, studio trick, all off) and a band compressor per band outside the measured region; `AllocationSentinel::reset()`; run 0.25 s each of silence, −60 and +9.5 dBV 1 kHz sines, a −50 → −30 dBV step, and a 5 kHz burst whose release takes Qn09 through cut-off; capture `allocations()` before any assertion; assert 0, every output finite, every status clear.
- [ ] **Step 2:** Run; portability.
- [ ] **Step 3: Commit and push.** "Test: the A-type encoder lab allocates nothing in its audio path".

### Task 16: The lab README and harness

**Files:** Create `core/labs/a-type-encoder/README.md` (Theory: design §2 and its known limits; Walkthrough: each header; Graduation target: the junction laws already in primitives, the lab's headers as the input to the effect plan; Measurements: equivalence, allocation, cost, and plan B's scores), `core/labs/a-type-encoder/harness/a-type-encoder-harness.cpp`. Modify `CMakeLists.txt` (target `acfx_lab_a_type_encoder_harness` as the diode-clippers harness, with `-ffp-contract=off` under decision 3).

- [ ] **Step 1:** Write both. The harness prints each band's rest and a −30 dBV 1 kHz burst's control-voltage minimum, maximum and final value; it exits non-zero on any status failure.
- [ ] **Step 2:** Build the target (`-j 2`), run it, portability.
- [ ] **Step 3: Commit and push.** "Lab: README and harness for the A-type encoder lab".

### Task 17: The TypeScript tool marked as the reference

**Files:** Modify `tools/a-type-encoder-research/README.md`: a first paragraph stating the tool is frozen as the reference for the C++ lab (design 2026-12-16 and its Correction), not extended, its reports and tests kept as the research record, and `scripts/cpp-reference*.ts` the one addition, with its commands and outputs.

- [ ] **Step 1:** Edit; confirm the tool's `src/` and `test/` have no change.
- [ ] **Step 2: Commit and push.** "Research: the TypeScript tool marked as the frozen reference".

### Task 18: Hand-off of plan A

- [ ] **Step 1:** Report to the operator: the cost gate's figures; the sensitivity floor and the approved tolerances; the equivalence results (worst difference per trace); the allocation test; the commits; anything a task stopped on. Plan B's runner and scored run follow.

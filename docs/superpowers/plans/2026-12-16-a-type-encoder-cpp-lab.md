# A-Type Encoder C++ Lab Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: **draft for operator approval.** Nothing in this plan starts until the operator has approved it and settled the decisions below. The approval, with any change, is recorded at the head of "Operator decisions" before Task 1.

**Goal:** Build the adopted model, `gain-corrected-exponential-all-with-elements`, as a C++ lab in acfx's platform-independent core (`core/labs/a-type-encoder/`), real-time safe, on the circuit primitives. Check it against the frozen TypeScript reference through a committed fixture, within a tolerance the operator approves. Score it against C1-C6 with a C++ runner whose scored run takes under about 15 minutes. Mark the TypeScript tool as the reference and update the write-up. This is exactly design §3 and §6. The effect, the plugin target and the UI are not in this plan. Nothing is tuned: no parameter is fitted to C1-C6 or to the card's control voltage.

**Architecture:**
- **One generator script** is the only addition to the frozen TypeScript tool (design §3.4). It writes, from the tool's own modules and the vendored data, (a) the C++ parameter and filter-table headers the lab compiles against and (b) the equivalence reference fixture, each stamped with the tool's `modelFingerprint()`. Nothing is copied by hand (design §3.1).
- **Primitives first.** The circuit primitives gain what the adopted detector needs and does not yet have (see "What the code holds", below): the diode's recombination term, series resistance and ngspice's reverse junction limit; a forward-active BJT (the Gummel-Poon forward DC terms with ISE/NE); a voltage-controlled current source; a settable source value; a Newton formulation whose unknowns include the junction voltages (decision 2); and a trial/commit split with a DC operating point in the trapezoidal integrator. A generic direct-form IIR lands in `core/primitives/filters/` for the realised band filters. Every existing caller keeps its behaviour, proved side by side against frozen copies.
- **The lab** composes them: the gain stage (attenuator law, limiter table, make-up section), the detector circuit per band (rest solve, then a trial/accept step), the band compressor (the reference's bracketed secant loop), the summing networks and the whole encoder. `process()` allocates nothing and takes no locks; every buffer is sized in `prepare()`.
- **Checks.** Unit tests with independently derived expectations (hand solves, circuit identities, closed forms), never agreement with the card. Equivalence tests read the fixture; they never run TypeScript. An allocation test like `compressor-no-allocation-test`.
- **Scoring.** A host-only C++ tool under `tools/a-type-encoder-scoring/` applies the approved C1-C6 rules (`validation-method.md`, and the operator's P9 and P10) to the vendored fixtures, running independent cells across cores. It benchmarks a sample first and stops if the projection is over 15 minutes.

**Tech Stack:** C++20 for the test and tool targets; core and lab headers compile as C++17 (acfx_core's `cxx_std_17`). CMake presets, doctest, the allocation sentinel. TypeScript (strict) on Bun for the one generator script.

**Spec:**
- The design, approved by the operator 2026-12-16 with the recommendations: `docs/superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md` (4b7f38b). This plan implements its §3 and §6.
- The validation rules: `docs/a-type-encoder/research/validation-method.md`, with the operator's decisions P9 (cells above the 44.1/48 kHz band limit reported, not judged, C1-C5) and P10 (the C1 small-signal acceptance rule, which C2 and C5 reuse) in `docs/a-type-encoder/research/README.md`.
- The reference: `tools/a-type-encoder-research` at 4b7f38b, model fingerprint as `modelFingerprint()` prints it (the committed reports print 077f13213db8e0f0).
- The previous plan, for conventions: `docs/superpowers/plans/2026-12-14-a-type-encoder-detector-elements.md`.

## What the code holds (grounding the design)

The design assumes the circuit primitives "provide the MNA stamps, the Newton solver and the trapezoidal integration; the diode and BJT models". Grounding that in the code at 4b7f38b:

1. **There is no BJT model** anywhere in `core/`. `components.h`'s variant is `Resistor, Capacitor, Inductor, VoltageSource, CurrentSource, Diode, OpAmp`. Qn09 is new, not an extension.
2. **`Diode` (models/diode.h)** is `Is·(exp(v/(n·Vt)) − 1)`: no recombination term (the SFD108 stand-in for Dn07 carries ISR = 2.787e-6 A, NR = 1.954), no series resistance (1N914 RS = 0.6458 Ω, SFD108 RS = 65.98 Ω), `exp − 1` rather than `expm1`, and `limitJunctionVoltage` is forward `pnjlim` only. The reference also limits reverse steps as ngspice's DEVpnjlim does (`limitJunction`, detector-elements-solve.ts) and takes vcrit from IS + ISR and min(N, NR).
3. **`NewtonSolver` (newton/newton-solver.h)** linearises `Diode` only, gates convergence on max |Δv| over diode biases, and seeds each bias by `limitJunctionVoltage(seed, 0)`. The reference's unknowns are the six node voltages and the seven junction voltages, it converges when no step is limited and every |Δx| < 1e-14 V, and it starts from the last accepted solution.
4. **`ReactiveIntegrator` (integration/reactive-integrator.h)** advances history on every converged `step()`. The compressor's loop evaluates several trials per sample from one committed state and commits only the accepted one, so a trial/commit split is needed. It has no DC operating point (every capacitor open), which the rest solve needs.
5. **`Netlist`** exposes its components read-only after `prepare()`, so the splitter drive ±a, which changes every trial, cannot be set without an addition. The addition stage's netlist (summing-network.ts) has a VCCS (Q531's gm), which the vocabulary lacks, and `MnaSystem` has no asymmetric (transconductance) stamp.
6. **Filters.** The only filter primitive is the SVF. The band filters' 48 kHz realisations come from an optimiser with a git-ignored disk cache (realisation.ts, design-cache.ts), so their coefficients must be generated tables (design §3.1), not recomputed in C++.
7. **No JSON reader** exists in the C++ build, and the vendored C1-C6 fixtures are JSON.
8. **The TypeScript scorer departs from two approved rules.** `scripts/plausibility.ts` scores C1, C2 and C5 on the analog `smallSignal`, while P10 approved a rendered run at −80 dBV checked against −90 dBV; and its summary counts cells above the band limit as judged, while P9 says they are reported, not judged (it prints the within-limit counts beside them). README.md's P10 row says the rule "has not yet been exercised on a rendered run".
9. **The machine.** `cmake` is not installed on this machine (not on PATH, not under ~/.local, /opt or the JetBrains folders); gcc 15.2 is. No C++ build can run here until it is (decision 1). Bun is at ~/.bun/bin.

## Operator decisions for this plan

Each decision below is a recommendation for the operator to approve or change. The design settles, and this plan does not reopen: the scope of §3; one C++ implementation, of the adopted model only (no other variant ported); the parameters from card-values and the gain-stage fit, never copied by hand; real-time rules from the start; equivalence by fixture, never by running TypeScript; the scored run under about 15 minutes, benchmarked on a sample first; nothing tuned; Milestone 1 closed with the gaps stated as known exceptions; P8's record as worded in the design's Status.

1. **The build toolchain.** `cmake` (≥ 3.21, CMakePresets version 3) is missing on this machine.
   - Options: (a) the operator installs it system-wide (`sudo apt install cmake`); (b) a user install without root (`pip install --user cmake`, then `~/.local/bin` on PATH); (c) Kitware's release tarball unpacked under `~/.local/opt`.
   - **Recommended: (a)** if the operator is willing to run it; otherwise (b). Installing software is the operator's call, so Task 0 stops until it is done. The first configure fetches doctest (and, under decision 5, nlohmann/json) through CPM, so it needs the network once.
2. **How the detector sits on the circuit primitives** (design §3.1, "built on `core/primitives/circuit/`"). The reference solves one dense Newton system per trial over 13 unknowns (anode 1, anode 2, tp67, tp66, tp65, the line; the rectifier junctions d1 and d2, the Dn04-Dn05 junction, Qn09's Vbe, the attack junctions a1 and a2, the release junction), each diode's RS inside its junction row.
   - (a) **Node formulation.** Each RS becomes a resistor with its own internal node; diodes and Qn09 are linearised as companions by an extended `NewtonSolver`. About 21 nodes and 6 source branches. Risk: the internal node between a junction and its RS is held, when the junction is reverse biased, by about 9e-8 S beside 1/RS ≈ 1.5 S (1N914), a conductance ratio near 2e7, which may keep Newton from the reference's 1e-14 V step test; and about twice the unknowns per solve.
   - (b) **Junction-branch formulation.** Each junction voltage (each diode's, and Qn09's Vbe) is an augmented unknown in `MnaSystem`, stamped through its existing branch API (`stampBranchB`/`stampBranchC` take arbitrary coefficients; `stampBranchResistance` sets the diagonal): KCL takes I(vj) linearised in vj, and the branch row is vj + RS·I(vj) − (Va − Vc) = 0. This is the reference's own formulation inside the primitives, so there are no ill-conditioned internal nodes and the convergence test can be the reference's. `NewtonSolver` gains this as a selectable formulation; the node formulation stays the default for every existing caller.
   - (c) **Lab-local system.** The lab writes the reference's 13-unknown system with its own small dense solver, using the primitives only for device physics, junction limiting and the trapezoidal companion. Fastest and closest to the reference, but it does not use the MNA stamps or the Newton solver, so it departs from the design's §3.1 sentence.
   - **Recommended: (b).** It keeps the design's reuse and the reference's numerics. It touches `MnaAssembler`, `NewtonSolver` and `ReactiveIntegrator`, so every existing behaviour is pinned side by side first (Global Constraints, "Existing primitives"). Task 13's cost gate measures the per-sample cost once the detector runs; if the projection is over budget there, the operator chooses again (for example (c)) before the scoring runner is built.
3. **Qn09's law in the new BJT primitive.**
   - (a) The reference's law exactly: I_C = IS·expm1(Vbe/(NF·V_T)), I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T)), I_E = I_C + I_B for Vbe > 0, and every current and conductance 0 for Vbe ≤ 0 (qn09.ts; continuous in current at 0). Named `ForwardActiveBjt`, with its omissions (VAF, VAR, IKF, IKR, ISC, NC, BR, NR, RB, RE, RC, the temperature and charge parameters, the collector side) in its header.
   - (b) The Gummel-Poon forward DC terms without the cut-off at 0. Below 0 the currents tend to −(IS·(1 + 1/BF) + ISE) ≈ −6.8e-14 A, which through rb = Rn38 ∥ Rn39 = 35.79 kΩ moves tp65 by about 2.4e-9 V during cut-off, above decision 7's tolerance.
   - **Recommended: (a).** It is the adopted model, and (b) would fail equivalence by construction during every release.
4. **The generated tables** (design §3.1: "produced by script from the vendored data, and a test checks them").
   - Where the generator lives: (a) one script, `tools/a-type-encoder-research/scripts/cpp-reference.ts`, that writes both the headers and the equivalence fixture, so it is "the fixture script" of §3.2 and the only addition (§3.4); (b) two scripts in the tool (contradicts §3.4's "only addition"); (c) a generator outside the tool that imports the tool's modules.
   - What is generated: every scalar the lab needs, each labelled with the vendored designator or the TypeScript function it came from (raw card values and gain-law-fit values by designator; derived values such as theveninEb, rb, leakOhm, the detector weights and amplifier gain, the attenuator parts, the limiter's Rth, the addition-stage bias and the output sum), plus per-rate tables the lab cannot recompute (the input low-pass and band realisations, the make-up section's bilinear coefficients, and the 48 kHz filter-share band limits P9 needs). The lab builds its limiter table itself at `prepare()` from the 1N914 law and Rth, as limiter-table.ts does.
   - The checks: the script's `--check` mode regenerates in memory and fails on any byte difference; a C++ test compares every raw value with `card-values.json` and `gain-law-fit.json` read through the JSON reader, recomputes every closed-form derived value from the raw ones (formulas written out in the test), and asserts the headers' fingerprint equals the fixture's.
   - **Recommended: (a), with the contents and checks above.**
5. **Reading JSON in host code** (the vendored C1-C6 fixtures, card-values for the check, the equivalence fixture). Options: (a) nlohmann/json, pinned (v3.11.3) through CPM under `ACFX_BUILD_TESTS` only, linked by the test binary and the scoring tool, never by `acfx_core`; (b) a small hand-written reader in `tests/support/`; (c) the generator converts everything to a line format the C++ parses. **Recommended: (a).** Host-only, widely used, and the fixtures stay as vendored.
6. **The equivalence inputs** (design §3.2) and the fixture's size. Recommended set, about 12 MB of JSON at 17 significant digits:
   - **Rests:** per band, the reference's `detectorRest` for CARD_ELEMENTS under exponential-all (every node's absolute rest, d₀, I_E0, I_B0, Vbe0).
   - **Sine bursts per band at C3 levels:** each band's compressor alone (`createCompressor` with the adopted options), at 48 kHz, driven at its stimulus node by a sine on the test scale (peak √2·10^(L/20) V) at L = −60, −45, −30, −15, 0 and +9.5 dBV, at one C3 frequency inside the band (band 1: 40 Hz; band 2: 1 kHz; band 3: 5 kHz; band 4: 15 kHz), 30 ms on then 30 ms of silence (2880 samples). Every sample of y, `controlVolts()` and the four `lastSample()` nodes.
   - **The detector-stages replay inputs:** the detector alone, CARD_ELEMENTS under exponential-all, open loop at 64 kHz from its own rest, driven by the card's signed splitter trace for each of the 16 traces (four bands × zero signal, −45, −40 and −30 dBV), repeated periodically for 2 s as detector-replay-elements.ts does. The drive and every sample of tp67, tp66, tp65 and the line over the last two trace periods (2560 samples), and every 128th sample over the whole run.
   - **A step:** the whole encoder, stock, at 48 kHz, 1 kHz on pin 10 stepped from −50 to −30 dBV at 0.25 s (a C6 sequence), 0.75 s. Every sample of tp33, pin 8, pin 4 and the four bands' `controlVolts()`.
   - Alternatives: more levels or frequencies, longer windows (larger fixture), or fewer. **Recommended: the set above.**
7. **The equivalence tolerance.** Proposed: for every trace, max |C++ − reference| ≤ 1e-9 V + 1e-9 × (the trace's peak magnitude); the rests within 1e-12 V (and 1e-18 A for I_B0, 1e-15 A for I_E0).
   - **Reason.** The two implementations solve the same equations in double precision, with the same generated coefficients. They differ in libm last-ulp results (memory note on platform ulps), in elimination order, and in the loop solve, which stops at |g| ≤ 1e-12 V or a bracket under 1e-12 V, so each sample's line may differ by up to about 1e-12 V between implementations whose trial values differ by rounding; the loop is a stable recurrence, so this does not grow. 1e-9 V is about 1000 times that, and at −60 dBV (a 1.4 mV peak) it is 6e-6 dB, far below C3's ±0.5 dB or C6's ±10%. The rests come from one Newton solve each, converged to 1e-14 V steps.
   - **If a trace fails**, the cause is found and reported to the operator with the figures. The tolerance is not widened, and nothing in the lab is adjusted to fit the fixture beyond correcting a demonstrated departure from the reference's equations.
   - **Recommended: as proposed.**
8. **A solver failure inside `process()`.** The reference throws (no convergence, a residual over its limit, a limiter drive outside the table). `process()` may not throw or allocate. Options: (a) the encoder records the first failure by value (band, sample index, kind) in a sticky status, and from that sample on writes quiet NaN to every output, so no output is ever a fabricated value; (b) record the status and keep the non-converged iterate. **Recommended: (a).** Every test and the scoring runner check the status after each run and treat any failure as an error, naming it.
9. **The scoring runner's form** (design §3.3: "a test target or a small tool under `tests/` or `tools/`; the plan settles which"). (a) A host-only executable, `acfx_a_type_encoder_scoring`, in `tools/a-type-encoder-scoring/`, built under the `test` preset and not registered with ctest (a 15-minute run would break the everyday `make test` loop), its rules in headers unit-tested in `acfx_core_tests`; (b) a doctest target excluded from the default ctest run; (c) the lab harness. **Recommended: (a).**
10. **C1, C2 and C5's measurement.** (a) P10 as approved: a rendered run of the C++ encoder at 48 kHz at −80 dBV per C1 grid frequency and configuration, after the C3/C4 settling rule holds, magnitude and phase by a single-bin DFT of output against input over the 20 whole cycles ending at the stop; accepted as small-signal only if the −90 dBV run's magnitude agrees within 0.01 dB; C2 reads tp33 and pin 8 from the same runs and D from the all-off run; C5 is derived from C1's runs. (b) As the TypeScript baseline did, on an analog linearisation (this would need the analog transfer functions in C++, and it would not test the C++ realisation at all). **Recommended: (a)**, since it is the approved rule and design §3.3 asks for the approved rules; the report says the TypeScript baseline used `smallSignal`.
    - P10 leaves the lowering step open ("lowered until it does"). Recommended: 10 dB steps (−90 against −100 dBV, and so on); a cell still not small-signal at −140 dBV is a mismatch with that reason, never dropped.
11. **P9 in the report.** Recommended: each summary verdict and count applies P9 (cells above the band limit reported, not judged, for C1-C5), with the cut-offs of validation-method.md's table from the generated band limits (C1, C3, C4, C5: the input low-pass; C2 stock: the lowest of bands 1-4; C2 studio trick: the lowest of bands 3 and 4). Beside each, the count with every cell judged, labelled as the TypeScript baseline's convention, so the two reports compare.
12. **C6's rates.** The TypeScript report scores C6 at 48 kHz and at 64 samples per cycle (64 kHz for 1 kHz, 320 kHz for 5 kHz). (a) Both, as the baseline (the generator then also emits tables at 64 and 320 kHz; by the controller's estimate this is about a third of the run's cost); (b) 48 kHz only. **Recommended: (a)**, subject to the benchmark gate.
13. **Parallelism and the benchmark.** Recommended: `--jobs 6` (two cores left for the other project), each run from rest in its own worker, results stored by index so the report is independent of scheduling. The benchmark runs a systematic sample, every 20th run of the full ordered run list (about 135 runs), with the same `--jobs`, and projects the full run as the sample's wall time × (total runs / sample runs), printing the projection per class (C1-C5 rendered, C3, C4, C6 at each rate). The gate is 900 s.
14. **The report.** Recommended: `docs/a-type-encoder/research/data/adopted-model-scores.txt`, with plausibility-report.txt's sections and line formats for C1-C6 (each check's summary, worst judged cell, failing cells, C3 by level, the C6 runs), its header naming the C++ commit, the fixture fingerprint, the rates, `--jobs` and the run time, and its summary per decision 11. The TypeScript report's loop-solve section (iterations per sample) is kept as a diagnostic, since it is cheap and compares the two loop solves.
15. **The lab harness.** The lab-folder contract (`specs/three-layer-structure/contracts/lab-folder.md`) requires `README.md` and `harness/`. The design does not mention a harness. Recommended: a minimal harness that prints each band's solved rest and a −30 dBV 1 kHz burst's control-voltage trace summary, and nothing else; or (b) no harness, recorded as a departure from the contract.
16. **When Milestone 1's closure and P8 are recorded.** (a) In Task 1's first commit, from the committed reports (the approval is dated 2026-12-16), with Task 22 updating the exceptions' figures to the C++ scores; (b) only in Task 22. **Recommended: (a).**
17. **Execution.** Subagent-driven, a separate implementer and reviewer per task, as the previous plans. **Recommended.**

## Global Constraints

- **Where.** `/home/orion/work/acfx-work/dolby-a-encoder`, branch `feature/dolby-a-encoder`. `git pull` before starting each task.
- **Toolchain.** `export PATH=$HOME/.bun/bin:$PATH` for Bun. CMake per decision 1.
- **Memory.** 8 cores and 15 GB shared with another project. Before every build, run `free -h`. Build with `-j 4` when "available" is at least 6 GiB, otherwise `-j 2`; never unbounded `-j`. Never build while the scoring run, the generator or the full ctest run is running, and never run two of those at once. Long runs go detached (`nohup ... > <scratchpad>/<name>.log 2>&1 &`, the session scratchpad) and are watched with bounded waits.
- **Commands.**
  - Configure (once per build tree): `cmake --preset test`.
  - Build the tests: `cmake --build --preset test --target acfx_core_tests -j 4` (or `-j 2`, above).
  - Focused tests: `./build/test/tests/acfx_core_tests -ts="a-type-encoder*"` (doctest's test-suite filter; each new file uses `TEST_SUITE("a-type-encoder <area>")`), or `-ts="<suite>"` for a primitive's suite.
  - Full suite: `ctest --preset test` (detached when it is long).
  - Portability: `scripts/check-portability.sh`.
  - TypeScript: `tools/a-type-encoder-research/node_modules/.bin/tsc --noEmit -p tools/a-type-encoder-research` (the tool's pinned compiler; `bunx tsc` fetches a newer one that rejects the tsconfig's `baseUrl`).
- **C++.**
  - Core and lab headers compile under C++17 (`acfx_core` is `cxx_std_17`); tests and tools under C++20.
  - Includes as the repo writes them: `"primitives/..."`, `"labs/a-type-encoder/..."`, `"dsp/..."`. Lab namespace `acfx::labs::a_type_encoder`; scoring tool namespace `acfx::tools::a_type_encoder_scoring`.
  - Files at 500 lines or fewer, tests and generated headers included. Split where a step would pass that.
  - Every new file starts with a header comment: what it models or does, what it omits, and its source in the reference (the TypeScript module it follows).
  - Descriptive names; no numeric prefixes or version numbers in any name (file, directory, format string).
  - No `process()`, `step()`, `trial()` or `accept()` path allocates, locks or throws. Every buffer is sized in `prepare()` (fixed-capacity `std::array` where the size is known at compile time; `std::vector` sized in `prepare()` otherwise, never resized after).
  - No fallbacks or defaults outside tests. A missing rate table, band, card value or fixture field throws at `prepare()` or load, naming it. The only defaulted fields are the new primitive fields whose default is the existing behaviour (`Diode::Isr = 0`, `nr = 1`, `Rs = 0`; the node formulation), each stated in its header; a diode with `Rs > 0` under the node formulation is refused at `plan()`, not ignored.
- **Existing primitives.** Before a task changes `diode.h`, `components.h`, `netlist.h`, `mna-system.h`, `mna-assembler.h`, `newton-solver.h` or `reactive-integrator.h`, it copies the file verbatim into `tests/core/frozen/` (`<name>-frozen-<sha>.h`, namespace `acfx::frozen_<sha>`, a header naming the commit and "not core code: nothing in core/ includes it") and adds a side-by-side test: on the existing diode-clipper, op-amp and RC test netlists, the changed primitive's default path gives bit-identical node voltages, statuses and iteration counts to the frozen copy on the running machine. Never stored hashes (memory: platform last-ulp drift). The full ctest suite passes after each such task.
- **The reference is frozen.** Nothing under `tools/a-type-encoder-research/src/`, `test/` or the existing scripts changes. The generator lives in `scripts/`, which `modelFingerprint()` does not hash (it hashes `src/` and card-values), so the committed reports stay valid.
- **Tests.** Expectations are derived in the test from closed forms, hand-solved networks (bisection written in the test), circuit identities or the C++ primitives' own independent paths. Agreement with the card is never a test of correctness, and no test asserts a card-agreement outcome. The equivalence tests compare with the reference fixture only.
- **Process.**
  - Commit and push each coherent unit, by explicit path (`git add <paths>`). No AI or Claude attribution of any kind in commit messages. No git hooks; never `--no-verify`; never bare `git stash`.
  - An agent never authors the acceptance criteria for its own artifact; the tolerances and rules are the operator's.
  - No temporal project-management terms, no "production-ready", no baseless statistics.

## Review Focus

1. **Equivalence with the reference.** The lab solves the reference's equations: the same branch laws per diode (rectifier junctions without RS; the Dn04-Dn05 pair and the attack and release strings with RS; Dn07 on SFD108 with its recombination term), Qn09 per decision 3, the same limiting (DEVpnjlim; vcrit from IS + ISR and min(N, NR); Qn09's from IS + ISE and min(NF, NE)), the same convergence test (no limited step and every |Δx| < 1e-14 V; 200 iterations), the same rest start (anodes 3.8 V, tp67 3.4 V, tp66 = tp67, tp65 = tp66 − 0.55 V, line = tp65 − 0.05 V, each junction at its share), the same loop solve (bracket from the committed line, step 1e-3 doubling to 1e3, Illinois, 1e-12 V, 100 evaluations) and the same frames (every node relative to its own rest; control volts = baselineControlV + line). Task 15's tests read the fixture within decision 7's tolerance.
2. **Existing callers unchanged.** Every changed primitive's default path is bit-identical to its frozen copy, and the full suite passes (Global Constraints).
3. **Real-time safety.** No allocation, lock or throw in `process()`, `step()`, `trial()`, `accept()`; the allocation test covers the encoder and a band compressor across bursts, steps, cut-off and silence (Task 16). Newton work buffers are sized at `prepare()`.
4. **Independent expectations.** Each unit test's expected values come from the test's own derivation, not from the module under test and not from the card (Global Constraints, "Tests").
5. **Scoring rules exactly as approved.** Each criterion's tolerance, coverage, missing-result rule, settling rule, C6 timing rules (perCycleEnvelope's 64 Catmull-Rom phases, afterDrive, the partner rule, the 3-cycle span), P9 and P10 (decisions 10, 11) are unit-tested on hand-built inputs with analytic answers (Task 18). The report is identical for `--jobs 1` and `--jobs 6` on a sample.
6. **The run-time gate.** Task 13 and Task 19 measure before anything long runs; over 900 s projected, the controller stops and reports the projection and its cause.
7. **Nothing tuned.** No parameter is fitted or adjusted to C1-C6, the card's control voltage, or the fixture.
8. **Figures in the write-up** are checked by script against the committed reports (Task 22).

---

### Task 0: Prerequisites and the baseline

No code.

- [ ] **Step 1:** `git pull`; `free -h`; `command -v cmake && cmake --version`. If cmake is absent, stop and report (decision 1). After the operator has installed it, confirm `cmake --version` reports 3.21 or later.
- [ ] **Step 2:** `cmake --preset test`, then `free -h` and `cmake --build --preset test --target acfx_core_tests -j <4 or 2>`. Record the build's wall time and the peak memory seen in a second terminal (`free -h` every 30 s).
- [ ] **Step 3:** `ctest --preset test` (detached). Expected: every test passes. Record the count. Any failure stops the plan and is reported; it is not fixed here.
- [ ] **Step 4:** `export PATH=$HOME/.bun/bin:$PATH`; in `tools/a-type-encoder-research`, `bun -e 'import { modelFingerprint } from "./src/run-cache.ts"; console.log(modelFingerprint())'`. Expected: 077f13213db8e0f0 (the committed reports' fingerprint). A different value stops the plan: the reference has moved.
- [ ] **Step 5:** Nothing to commit. Report the figures in the task's hand-back.

### Task 1: The generator script: parameter and filter-table headers

Under decision 16(a), this task's first commit also records the approvals (Step 1).

**Files:**
- Modify (Step 1): `docs/a-type-encoder/research/README.md` (the P8 row's status: "Decided, 2026-12-16: the circuit-model detector adopted (the detector half of the hybrid); the FET stage stays the block gain law", with the design's path; the Milestone 1 exit section: closed 2026-12-16 by the operator with the gaps stated as known exceptions, each exception named with its figures from the committed reports, the C++ lab starting Milestone 2).
- Create: `tools/a-type-encoder-research/scripts/cpp-reference.ts` (the generator; at most 500 lines: split into `scripts/cpp-reference-parameters.ts` and `scripts/cpp-reference-fixture.ts` imported by it if needed, all under `scripts/`).
- Create (generated): `core/labs/a-type-encoder/a-type-encoder-card-parameters.h`, `core/labs/a-type-encoder/a-type-encoder-filter-tables.h`.

**Interfaces:**
- `bun scripts/cpp-reference.ts --write headers` writes both headers; `--check headers` regenerates in memory and exits 1 on any byte difference, printing the first differing line.
- `a-type-encoder-card-parameters.h` (namespace `acfx::labs::a_type_encoder::generated`):
  - `inline constexpr char kModelFingerprint[]`, `kGeneratorCommit[]` (the HEAD the script ran at), `kCardValuesSha256[]`, `kGainLawFitSha256[]`.
  - `struct DiodeParameters { double is, n, rs, isr, nr; }`: `kDiode1N914`, `kDiodeSfd108` (diode.ts's `diodeModel`; 1N914's isr = 0, nr = 1).
  - `struct Qn09Parameters { double is, nf, bf, ise, ne; }`: `kQn09` (qn09.ts's `qn09Model`).
  - `inline constexpr double kNominalKelvin = 300.15;` (diode.ts); the lab computes V_T from it with the same constants.
  - `struct BandParameters` per band, array `kBands[4]`: the raw card values the lab reads (R/C designators as named fields, each with its designator in a comment), and the derived scalars: `theveninEb`, `rb`, `leakOhm`, `rail38`, `rail32`, `r33`…`c06` (detector-elements-circuit.ts's `ElementsCircuit`); `detectorWeightInput`, `detectorWeightOutput`, `amplifierGain` (detector.ts); `gainCorrection` (detector-variants.ts's `GAIN_CORRECTION`); the gain law (`r0Ohm`, `pinchOffV`, `seriesOhm`, `gateScaleQn01`, `gateScaleQn02`, `sourceVoltsQn01`, `sourceVoltsQn02`, `baselineControlV`, `baselineGainDb1k`, from gain-law-fit.json through gain-law-file.ts); the attenuator parts (`r06`, `r07`, `r08`); `limiterRthOhm` (limiter.ts's `limiterNetwork`); `mixingResistorOhm` (summation.ts).
  - `struct SummingParameters`: `lineLoadSiemens`, `c530`, every conductance, capacitance and the VCCS gm of `additionNetlist()` by its node names, and `outputSumGain`, `outputSumRecordScale` (summing-network.ts, output-sum.ts).
- `a-type-encoder-filter-tables.h`:
  - `struct DigitalFilterTable { double sampleRateHz; int order; double b[kMaxFilterOrder + 1]; double a[kMaxFilterOrder + 1]; }` (realisation.ts's `discretise`, ascending powers of z⁻¹, a[0] = 1), with `kMaxFilterOrder` the largest order generated.
  - Per rate in {48000, 64000, 320000} (decision 12; only 48000 under 12(b)): `inputLowPass`, `bandFilter[4]`, `makeup[4]` (the bilinear of M(s)/|M(1 kHz)| exactly as compressor-sim.ts forms it).
  - `kBandLimit48kHz`: `bandLimitHz(tf, 48000, 0.1, 1)` for the input low-pass and bands 1-4 (P9's filter-share limits).
- [ ] **Step 1: Record the approvals** (decision 16(a)). Edit README.md as listed. Check every figure the new text quotes against the committed reports with a scratch script (each figure grepped from the report it cites; output pasted in the commit body). Commit and push: "Research: P8 decided and Milestone 1 closed with stated exceptions (design 2026-12-16)".
- [ ] **Step 2: Write the generator's header half.** Every value is computed by calling the tool's modules (`cardValue`, `elementsCircuit(band, "exponential-all", CARD_ELEMENTS, baselineControlV)`, `detectorWeights`, `amplifierGain`, `lawFor(loadGainLaws(), band)`, `attenuatorParts`, `limiterNetwork`, `discretise`, `bilinear`, `bandLimitHz`, `additionNetlist`, `outputSum`), never typed. Numbers are printed with `toPrecision(17)`. The script refuses to write if `git status --short tools/a-type-encoder-research/src docs/a-type-encoder/research/data/card-values.json docs/a-type-encoder/research/data/gain-law-fit.json` is not empty, or if `modelFingerprint()` is not the value Task 0 recorded.
- [ ] **Step 3: Run it.** `cd tools/a-type-encoder-research && bun scripts/cpp-reference.ts --write headers` (detached if the design cache is cold; it resumes from `.design-cache.json`). Then `--check headers`. Expected: exit 0. Typecheck. Confirm `git status --short tools/a-type-encoder-research/src` is empty and `modelFingerprint()` is unchanged.
- [ ] **Step 4: Commit and push** the script and both headers. Message: "Research: generator for the C++ lab's parameter and filter-table headers".

### Task 2: The generator's reference fixture

**Files:**
- Modify: `tools/a-type-encoder-research/scripts/cpp-reference.ts` (the fixture half).
- Create (generated): `tests/fixtures/a-type-encoder/adopted-model-reference/adopted-model-reference.json`, and `README.md` beside it (what it holds, the generator and its command, the fingerprint, "generated, not vendored: regenerate, never edit").

**Interfaces:**
- `bun scripts/cpp-reference.ts --write fixture` / `--check fixture`.
- The JSON: `format` ("acfx a-type-encoder adopted-model reference"), `modelFingerprint`, `generatorCommit`, `options` (the adopted variant's `CompressorOptions`, printed from `DETECTOR_VARIANTS`), then `rests`, `bursts`, `replays` and `step` per decision 6, each with its inputs (sample rate, band, level, frequency, the drive or pin-10 samples) and its outputs, at 17 significant digits.
- Each output is produced through the reference's own entry points: `detectorRest(elementsCircuit(...), null)`; `createCompressor(lawFor(...), 48000, options)` with `step`, `controlVolts`, `lastSample`; for the replays `elementsCircuit(band, "exponential-all", CARD_ELEMENTS, baseline)`, `detectorRest`, `elementsRestState` and `elementsStep` with `{ node: "splitter", a }` at h = 1/64000, the trace read by `loadDetectorStagesTraces` and repeated with `periodic`, as `replayRectifierConfig` drives it; for the step `createBlockModel({ bandsOn: BANDS_ON.stock }, 48000, options)` one sample per `process` call, reading the taps and each compressor's `controlVolts()`.
- [ ] **Step 1: Write the fixture half.** It asserts, before writing, that the adopted variant's options are exactly `{ detectorGainScale: GAIN_CORRECTION, diodeLaw: "exponential-all", detectorElements: "card" }` (looked up by id in `DETECTOR_VARIANTS`), and that the fixture's fingerprint equals the headers'.
- [ ] **Step 2: Run it detached** (`nohup bun scripts/cpp-reference.ts --write fixture > <scratchpad>/fixture.log 2>&1 &`), watched with bounded waits. Then `--check fixture`. Expected: exit 0; the file under about 15 MB (report its size). Typecheck.
- [ ] **Step 3: Commit and push** the script change, the fixture and its README. Message: "Research: the adopted model's reference fixture for the C++ equivalence tests".

### Task 3: JSON for host code; the parameter check

**Files:**
- Modify: `cmake/dependencies.cmake` (under `if(ACFX_BUILD_TESTS)`: `CPMAddPackage(NAME nlohmann_json GITHUB_REPOSITORY nlohmann/json GIT_TAG v3.11.3)`, as doctest is pinned), `tests/CMakeLists.txt` (link `nlohmann_json::nlohmann_json`; include `${CMAKE_SOURCE_DIR}/tools`; compile definitions `ACFX_A_TYPE_ENCODER_FIXTURE_DIR`, `ACFX_A_TYPE_ENCODER_REFERENCE_DIR` (C1-C6) and `ACFX_A_TYPE_ENCODER_RESEARCH_DATA_DIR`, absolute, as `ACFX_MODULATED_DELAY_GOLDEN` is).
- Create: `tests/support/a-type-encoder-json.h` (load a file, throw naming the path and the missing field; typed getters), `tests/core/a-type-encoder-parameters-test.cpp`.

- [ ] **Step 1: Write the failing tests** (`TEST_SUITE("a-type-encoder parameters")`):
  - `every raw card value in the header equals card-values.json`: for each field with a designator, the JSON entry's `value`, exactly (both are the same double printed at 17 digits);
  - `the gain-law fields equal gain-law-fit.json` per band;
  - `derived scalars recompute from the raw values`, formulas written in the test: theveninEb = rail_9v1·Rn38/(Rn38 + Rn39); rb = Rn38·Rn39/(Rn38 + Rn39); leakOhm = Rn10 + Rn11·Rn12/(Rn11 + Rn12); the detector weights Rn25/(Rn25 + Rn26) and Rn26/(Rn25 + Rn26); amplifierGain = Rn28/(Rn25 ∥ Rn26); gateScaleQn02 = Rn10/(Rn10 + Rn11 ∥ Rn12); gainCorrection = 10^(−0.97/20); each within 1e-15 relative;
  - `the headers and the fixture carry the same fingerprint`;
  - `each filter table's first coefficient of a is 1 and its poles are inside the unit circle` (Jury test written in the test).
- [ ] **Step 2: Configure, build, run** `-ts="a-type-encoder parameters"`. Expected: PASS once the reader exists (the headers already do). Run the full suite (the new dependency must not change other targets).
- [ ] **Step 3: Commit and push.** Message: "Test: JSON reader for host tests; the generated parameters checked against the vendored data".

### Task 4: Diode: recombination term, series resistance, reverse limiting

**Files:**
- Freeze: `tests/core/frozen/diode-frozen-<sha>.h`.
- Modify: `core/primitives/circuit/models/diode.h`.
- Create: `core/primitives/circuit/models/junction-limit.h`; `tests/core/diode-junction-law-test.cpp`.

**Interfaces:**
- `junction-limit.h`: `double limitJunctionStep(double vNew, double vOld, double nvt, double vcrit) noexcept;` — pnjlim forward (as `Diode::limitJunctionVoltage`), else for vNew < 0 the floor −vOld − 1 from vOld > 0 or 2·vOld − 1 from vOld ≤ 0 (limitJunction, detector-elements-solve.ts).
- `Diode` gains `double Isr = 0.0; double nr = 1.0; double Rs = 0.0;` and:
  - `DiodeSample evaluateJunction(double vj) const noexcept;` — I = Is·expm1(vj/(n·Vt)) + (Isr == 0 ? 0 : Isr·expm1(vj/(nr·Vt))), g its derivative (diode.ts's `diodeCurrent`/`diodeConductance`);
  - `double junctionNvt() const noexcept;` (min(n, Isr > 0 ? nr : n)·Vt) and `double junctionVCrit() const noexcept;` (nvt·ln(nvt/(√2·(Is + Isr)))), as `junctionLimit`;
  - `double limitJunctionVoltageWithReverse(double vNew, double vOld) const noexcept;` through `limitJunctionStep`.
  - `evaluate`, `vCrit` and `limitJunctionVoltage` are unchanged.
- [ ] **Step 1: Freeze** diode.h and write the side-by-side test: `evaluate`, `vCrit`, `limitJunctionVoltage` of the changed header equal the frozen copy's bit for bit on a grid of biases (−5 V to 1 V, 10 mV) for the clipper tests' diode values.
- [ ] **Step 2: Write the failing tests** (`TEST_SUITE("diode junction law")`), each expectation computed in the test from the formula:
  - the 1N914 values (Is 4.352e-9, n 1.906): `evaluateJunction` equals Is·expm1(v/(n·Vt)) within 1 ulp-scale (1e-15 relative) on −2..1 V;
  - the SFD108 values (Is 1.943e-5, n 2.986, Isr 2.787e-6, nr 1.954): the sum of both terms; g against a central difference within 1e-6 relative;
  - `junctionVCrit`: 1N914 ≈ 0.78366 V, SFD108 ≈ 0.37314 V (from the formula with V_T = 0.025864925786328753; the test computes them, the figures are a sanity print);
  - `limitJunctionStep`: (vNew −3, vOld 0.5) → −1.5; (−5, −0.2) → −1.4; (−0.3, 0.5) → −0.3 (above the floor); a large forward step above vcrit equals pnjlim's logarithmic step; a step below vcrit is untouched.
- [ ] **Step 3: Implement. Run** `-ts="diode junction law"`, the side-by-side test, then the full suite. Expected: PASS.
- [ ] **Step 4: Commit and push.** Message: "Primitives: diode recombination term, series resistance and reverse junction limiting".

### Task 5: The forward-active BJT and the VCCS; settable sources; the transconductance stamp

**Files:**
- Freeze: `components.h`, `netlist.h`, `mna-system.h`, `mna-assembler.h` (as Global Constraints).
- Create: `core/primitives/circuit/models/forward-active-bjt.h`, `core/primitives/circuit/models/vccs.h`; `tests/core/forward-active-bjt-test.cpp`, `tests/core/mna-vccs-test.cpp`.
- Modify: `components.h` (variant gains `ForwardActiveBjt` and `Vccs`; `isNonlinear` is Diode or ForwardActiveBjt; `isLinear` includes Vccs), `netlist.h` (terminal validation for three- and four-terminal elements; `bool setVoltageSourceValue(int componentIndex, double volts) noexcept`, false for an index out of range or not a `VoltageSource`), `mna-system.h` (`void stampTransconductance(NodeId outP, NodeId outN, NodeId ctrlP, NodeId ctrlN, double gm) noexcept`: current gm·(V(ctrlP) − V(ctrlN)) leaving outP and entering outN), `mna-assembler.h` (stamps `Vccs` through it; refuses `ForwardActiveBjt` under the node formulation's companion supply with a descriptive error at `plan()` until Task 6 handles it), every `std::visit` over `Component` (topology signatures, `terminalsOf`).
- Modify: `core/primitives/README.md` (the circuit table: the two elements, `junction-limit.h`).

**Interfaces:**
- `forward-active-bjt.h`: `struct BjtSample { double iC, iB, iE, gC, gB, gE; bool active; };` `struct ForwardActiveBjt { NodeId collector, base, emitter; double Is, nf, bf, Ise, ne, Vt; BjtSample evaluate(double vbe) const noexcept; double junctionNvt() const noexcept; double junctionVCrit() const noexcept; double limitVbe(double vNew, double vOld) const noexcept; };` per decision 3; the header lists every omitted Gummel-Poon parameter as qn09.ts does.
- `vccs.h`: `struct Vccs { NodeId outP, outN, ctrlP, ctrlN; double gm; };`.
- [ ] **Step 1: Freeze and side-by-side tests** for the four headers on the existing test netlists (Global Constraints).
- [ ] **Step 2: Write the failing tests.**
  - `forward-active-bjt-test.cpp` (`TEST_SUITE("forward-active bjt")`), with the BC169 values (IS 1.8e-14, NF 0.9955, BF 400, ISE 5e-14, NE 1.46) typed in the test: the exact increment Vbe(I_C) − Vbe(I_C0) = NF·V_T·ln((IS + I_C)/(IS + I_C0)) for I_C0 = 20 µA, I_C 1 nA to 1 mA, within 1e-12 V (inverting by bisection in the test); I_B = I_C/BF + ISE·expm1(Vbe/(NE·V_T)) and I_E = I_C + I_B; every current and g is 0 at and below Vbe = 0 and `active` is false; g against central differences within 1e-6 relative; `junctionVCrit` from IS + ISE and min(NF, NE) (≈ 0.67753 V, computed in the test).
  - `mna-vccs-test.cpp` (`TEST_SUITE("mna vccs")`): an inverting transconductance stage (input source V on node 1; VCCS gm from node 2 to ground controlled by node 1; R_L from node 2 to ground) gives V2 = −gm·R_L·V exactly as solved by hand; `setVoltageSourceValue` on a divider gives V·R2/(R1 + R2) after the change without re-planning, and returns false for a resistor's index.
- [ ] **Step 3: Implement. Run** both suites, the side-by-side tests and the full suite. `scripts/check-portability.sh`. Expected: PASS.
- [ ] **Step 4: Commit and push.** Message: "Primitives: forward-active BJT, VCCS, settable source value and the transconductance stamp".

### Task 6: Newton: the junction-branch formulation

Under decision 2(b). Under 2(a) this task instead extends the node formulation with BJT companions, RS refusal lifted by internal nodes, reverse limiting and the all-unknown convergence test; under 2(c) it is skipped and Task 11 builds the lab-local system.

**Files:**
- Freeze: `newton-solver.h` (and `mna-assembler.h` if Task 5's copy predates this change).
- Modify: `core/primitives/circuit/newton/newton-solver.h` (split if it passes 500 lines: `newton/junction-branches.h`), `core/primitives/circuit/mna/mna-assembler.h`.
- Create: `tests/core/newton-junction-branch-test.cpp`.

**Interfaces:**
- `enum class JunctionFormulation { node, branch };` `struct NewtonOptions { int maxIterations; double stepTolerance; JunctionFormulation formulation; bool reverseLimiting; bool convergeOnAllUnknowns; };` with the existing constructor kept as is (it builds the node defaults: 50, 1e-9, node, false, false), and `explicit NewtonSolver(const NewtonOptions&)`.
- Under `branch`, `plan()` allocates one branch unknown per diode junction and one per BJT (its Vbe), after the voltage sources and op-amps. Each refresh stamps, for a diode from a to c with RS: KCL row a gets +g at the junction column and −Ieq on the right; row c the opposite; the branch row is (1 + RS·g)·vj − V(a) + V(c) = −RS·Ieq, where I ≈ g·vj + Ieq at the iterate. For a BJT: base row +gB, emitter row −gE, collector row +gC at the Vbe column, with their Ieq; branch row vbe − V(b) + V(e) = 0.
- `struct NewtonState { std::array<double, MaxNodes> nodeVolts; std::array<double, MaxBranches> branchValues; };` `NewtonStatus solve(nl, base, const NewtonState& start, assembler, sys) noexcept` (the existing node-only overload stays). The junction unknowns start at the given values, unlimited (the reference starts from the committed solution).
- Each iteration limits each junction step with `limitJunctionVoltageWithReverse` / `limitVbe` when `reverseLimiting`; converged when no step was limited and every |Δ| (node voltages and branch values) < `stepTolerance`, when `convergeOnAllUnknowns`.
- `NewtonStatus` gains `limitedSteps` and the failing column on a singular pivot; the solution's junction values are read with `sys.branchCurrent(k)` through `NewtonSolver::junctionValue(componentIndex)`.
- [ ] **Step 1: Freeze and side-by-side tests** (the node formulation's default path, bit-identical on the existing netlists).
- [ ] **Step 2: Write the failing tests** (`TEST_SUITE("newton junction branch")`), each against a hand solve in the test:
  - a source V through R into a diode with RS to ground: the current solves V − R·I − RS·I − n·V_T·ln(1 + I/Is) = 0 by bisection in the test; agreement within 1e-12 A at V = 1, 5, −5 V;
  - two identical diodes in series with RS (the Dn04-Dn05 pair) beside a resistor: both junction values equal, and the current equals the bisection of the series law, within 1e-12 A;
  - an emitter follower (base held by a source Q, emitter to a Thevenin E behind R, collector to a rail): the emitter T solves I_E(Q − T) = (T − E)/R by bisection with the decision-3 law; T within 1e-12 V at three values of Q; and when Q ≤ E the follower is cut off, I_E = 0 and T = E exactly;
  - the stopping test: with `convergeOnAllUnknowns` the last iteration has no limited step and every |Δ| < 1e-14 V; a start 2 V into reverse with `reverseLimiting` takes the floor −vold − 1 on its first step (recorded in `limitedSteps`).
- [ ] **Step 3: Implement. Run** the suite, the side-by-side tests, the full suite, portability. Expected: PASS.
- [ ] **Step 4: Commit and push.** Message: "Primitives: Newton junction-branch formulation with reverse limiting".

### Task 7: The integrator: trial and commit; the DC operating point

**Files:**
- Freeze: `reactive-integrator.h`.
- Modify: `core/primitives/circuit/integration/reactive-integrator.h` (split into `integration/reactive-trial.h` if it passes 500 lines).
- Create: `tests/core/integration-trial-commit-test.cpp`.

**Interfaces:**
- `StepResult trial(nl, assembler, sys, newton) noexcept;` — companions from the committed history (computed once per committed state, not per trial), the solve from the committed warm start, nothing committed. `void commit() noexcept;` — commits the last converged trial's per-element {v, i} and warm start; a commit with no converged trial since the last commit is refused by value (`bool`).
- `StepResult solveOperatingPoint(nl, assembler, sys, newton, const NewtonState& start) noexcept;` — every capacitor companion is {0, 0} (open; a netlist holding an inductor is refused, since none is needed here), then `setHistoryFromSolution()` sets each capacitor's v to its solved voltage and i = 0, and the warm start to the solution.
- `step()` is `trial()` then `commit()`, unchanged in its results.
- The integrator carries the Newton junction values in its warm start (`NewtonState`).
- [ ] **Step 1: Freeze and side-by-side tests** (`step()` bit-identical to the frozen copy on the existing RC and diode-clipper netlists, Trapezoidal and BackwardEuler).
- [ ] **Step 2: Write the failing tests** (`TEST_SUITE("integration trial commit")`):
  - an RC driven by a source: two trials at different source values from one committed state, then a trial at the first value, give bit-identical results to the first trial (no hidden state); after `commit()`, the capacitor voltage follows the trapezoidal recurrence v' = ((1 − k/RC')·v + …) written out in the test, within 1e-15 V;
  - an RC with a series resistor into the capacitor (the Rn37/Cn10 branch): the committed current equals (v_node − base)/(R + k), k = h/(2C), with base = v + k·i, within 1e-18 A;
  - the operating point of a diode-resistor network with a capacitor across the diode equals the same network without the capacitor (solved through the same Newton), bit for bit, and the history after it is {v_solved, 0}.
- [ ] **Step 3: Implement. Run** the suite, side-by-side tests, full suite, portability. Expected: PASS.
- [ ] **Step 4: Commit and push.** Message: "Primitives: trial/commit and the DC operating point in the trapezoidal integrator".

### Task 8: The direct-form IIR primitive

**Files:**
- Create: `core/primitives/filters/direct-form-iir.h`; `tests/core/direct-form-iir-test.cpp`.
- Modify: `core/primitives/README.md` (the filters table).

**Interfaces:** `template <int MaxOrder> class DirectFormIir { public: void setCoefficients(const double* b, const double* a, int order); void reset() noexcept; double step(double x) noexcept; };` — transposed direct form II exactly as block-sim.ts's `iir` (y = b0·x + z0; z[i−1] = b[i]·x − a[i]·y + z[i]), `setCoefficients` throws if order > MaxOrder or a[0] ≠ 1.
- [ ] **Step 1: Failing tests** (`TEST_SUITE("direct-form iir")`): the impulse response of a third-order filter equals the difference equation y[n] = Σ b_k x[n−k] − Σ a_k y[n−k] evaluated in the test, within 1e-15 relative over 1000 samples; a filter loaded from `generated::kTables48k.inputLowPass` has a DC gain equal to Σb/Σa (computed in the test) after 10⁵ samples of 1, within 1e-12; setting order MaxOrder + 1 throws.
- [ ] **Step 2: Implement; run; full suite; portability.**
- [ ] **Step 3: Commit and push.** Message: "Primitives: direct-form IIR filter for realised coefficient tables".

### Task 9: The gain stage

**Files:**
- Create: `core/labs/a-type-encoder/gain-stage.h`; `tests/core/a-type-encoder-gain-stage-test.cpp`.

**Interfaces** (following gain-law.ts, gain-element.ts, limiter-table.ts, compressor-sim.ts):
- `class GainStage { public: void prepare(int band, double sampleRateHz); double attenuatorFactor(double controlV) const noexcept; double clip(double vth) noexcept; double smallSignalGain() const noexcept; double g0() const noexcept; MakeupSection& makeup() noexcept; };`
  - `attenuatorFactor`: rawAttenuator(Vc)/rawAttenuator(baselineControlV), channel resistance Rs + r0/(1 − Vgs/Vp) (∞ at or below pinch-off), the two-shunt divider of `attenuatorGain`.
  - The limiter table: node voltages 0..0.8 V in 16000 steps, drive = v + Rth·(I(v) − I(−v)), each terminal current by bisection of vj + RS·I(vj) = v (limiter.ts, 200 halvings from [0, v]); `clip` by binary search and linear interpolation, odd; beyond the table it sets the stage's failure status (decision 8) and returns NaN.
  - `g0 = 10^(baselineGainDb1k/20)/smallSignalGain`; `smallSignalGain = 1/((drive[1])/h)`.
  - `MakeupSection`: the generated biquad (`makeup[band]` at the rate), `out = b0·u + z1` read for the trial, state advanced only at accept (compressor-sim.ts's z1/z2 update).
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder gain stage")`): at baselineControlV the factor is exactly 1; for Vgs at pinch-off on Qn02 the factor equals the divider with that leg open, computed in the test; the limiter table's small-signal gain equals 1/(1 + Rth·2·Is/(n·V_T)·(1/(1 + RS·Is/(n·V_T)))) within 1e-6 relative (the pair's conductance at 0 through RS, derived in the test); `clip(−x) = −clip(x)`; `clip` of a table node's drive returns the node voltage exactly; a drive beyond the top sets the status and returns NaN; preparing at a rate with no table throws, naming the rate.
- [ ] **Step 2: Implement; run; portability.**
- [ ] **Step 3: Commit and push.** Message: "Lab: the A-type encoder's gain stage (attenuator law, limiter table, make-up section)".

### Task 10: The detector netlist

**Files:**
- Create: `core/labs/a-type-encoder/detector-netlist.h`; `tests/core/a-type-encoder-detector-netlist-test.cpp`.

**Interfaces:**
- `struct DetectorNodes { NodeId anode1, anode2, tp67, tp66, c10Inner, tp65, line, driveEmitter, driveCollector, rail38, rail32, theveninEb, collectorRail; };` `struct DetectorComponents { int drivePlus, driveMinus; int cn08, cn09, cn10, cn06; int rect1, rect2, preFirst, preSecond, attackFirst, attackSecond, release, qn09; };`
- `template <...> struct DetectorNetlist { Netlist<kDetectorMaxNodes, kDetectorMaxComponents> netlist; DetectorNodes nodes; DetectorComponents parts; };` `DetectorNetlist buildDetectorNetlist(const generated::BandParameters&, double thermalVolts);` — CARD_ELEMENTS under exponential-all, as detector-elements-circuit.ts describes it:
  - drive sources: +a on the emitter node and −a on the collector node (settable), Cn09 from +a to anode 1 with Rn34 from 3.8 V, Cn08 from −a to anode 2 with Rn33;
  - Dn03 (anode 1) and Dn02 (anode 2) to tp67, 1N914 junctions **without RS** (the reference's rectifier law); Rn35 from tp67 to 3.2 V;
  - Rn36 from tp67 to tp66, beside the Dn04-Dn05 pair (two 1N914 with RS);
  - Rn37 from tp66 to the inner node, Cn10 to ground;
  - Qn09: base tp66, emitter tp65, collector on an ideal rail node (the collector side is omitted: the value only fixes the node, and the decision-3 law has no collector dependence; the header says so); rb from tp65 to the theveninEb source;
  - Rn40 from tp65 to the line, beside the attack string (1N914 then SFD108, each with RS, tp65 to line) and the release (1N914 with RS, line to tp65); Cn06 from the line to ground (Cn06's return through Qn06's emitter omitted, as the reference); the leak, leakOhm, from the line to ground.
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder detector netlist")`): per band, every element's value equals the generated parameter it comes from; the rectifier diodes have Rs = 0 and the pair, attack and release diodes the model's RS; Dn07 is SFD108 with its Isr and nr; the netlist prepares (ground-referenced, no floating node) and has 7 diode junctions and one BJT; a band outside 1-4 throws.
- [ ] **Step 2: Implement; run.**
- [ ] **Step 3: Commit and push.** Message: "Lab: the A-type encoder's detector netlist (adopted model, card elements)".

### Task 11: The detector: rest solve, trial and accept

**Files:**
- Create: `core/labs/a-type-encoder/detector-circuit.h` (split into `detector-rest.h` if needed); `tests/core/a-type-encoder-detector-rest-test.cpp`, `tests/core/a-type-encoder-detector-step-test.cpp`, `tests/core/a-type-encoder-detector-hand.h` (the hand solves, doctest-free).

**Interfaces:**
- `struct DetectorRest { double anode1, anode2, tp67, tp66, tp65, line, d0, iE0, iB0, vbe0; double maxKclResidualA; };`
- `struct DetectorSample { double tp67, tp66, tp65, line; };` (relative to rest)
- `class DetectorCircuit { public: void prepare(int band, double sampleRateHz); const DetectorRest& rest() const noexcept; double trial(double drive) noexcept; void accept() noexcept; double line() const noexcept; const DetectorSample& sample() const noexcept; const SolveStatus& status() const noexcept; };`
  - `prepare` builds the netlist, plans with `NewtonOptions{200, 1e-14, branch, true, true}`, solves the operating point from the reference's fixed start (Review Focus 1), checks every KCL residual against 1e-12 A + 16·ε·Σ|branch currents| (detector-elements-system.ts's limit), sets each capacitor's history (Cn09 = −anode 1, Cn08 = −anode 2, Cn10 = tp66, Cn06 = the line, each with i = 0, elementsRestState), and throws with the band and every residual if the rest fails.
  - `trial(drive)` sets ±drive on the two sources and returns the line relative to rest; a trial whose drive is bit-identical to the last trial's from the same committed state returns that trial (elementsDetector's shortcut, which changes no value). `accept()` runs the residual check on the accepted trial (KCL and each capacitor's trapezoidal identity, each 1e-12 + its rounding floor), then commits. A failure is recorded by value (decision 8).
- [ ] **Step 1: Failing rest tests** (`TEST_SUITE("a-type-encoder detector rest")`): per band, the rest equals an independent hand solve in `a-type-encoder-detector-hand.h` (nested scalar bisection with every law written out in the test: the rectifier currents I_k = Is·expm1((3.8 − Rn33·I_k − P)/(n·V_T)), the pair's series law, Qn09 per decision 3, the integrator strings, the leak), within 1e-9 V on every node; every KCL residual under its limit; d₀ = tp65 − line and Vbe0 = tp66 − tp65 exactly.
- [ ] **Step 2: Failing step tests** (`TEST_SUITE("a-type-encoder detector step")`), each derived in the test:
  - zero drive for 0.2 s holds every node of `sample()` within 1 µV of 0 and `line()` within 1 µV of 0;
  - reversing the drive (a → −a) gives the same tp67, tp66, tp65 and line within 1e-12 V (the test first asserts Rn33 = Rn34 and Cn08 = Cn09 in the band);
  - in every accepted step of a −30 dBV-equivalent sine drive, every KCL residual and capacitor identity is under its limit;
  - a run with rejected trials interleaved (random drives between the accepted ones) is bit-identical to the run without them;
  - a falling drive takes Qn09 through cut-off with tp65 and the line continuous (no jump larger than twice the largest neighbouring step);
  - the leak divider: with the drive held so tp66 rises 1 mV and no integrator diode conducts (asserted), after 30 τ the line's rise is the tp65 rise × leakOhm/(leakOhm + Rn40) within 1e-12 V.
- [ ] **Step 3: Implement; run both suites; portability.**
- [ ] **Step 4: Commit and push.** Message: "Lab: the A-type encoder's detector (rest solve and trapezoidal trial/accept)".

### Task 12: The band compressor

**Files:**
- Create: `core/labs/a-type-encoder/band-compressor.h`; `tests/core/a-type-encoder-band-compressor-test.cpp`.

**Interfaces** (compressor-sim.ts, the elements path): `template <class Detector> class BandCompressor { public: void prepare(int band, double sampleRateHz); double step(double x) noexcept; double controlVolts() const noexcept; const DetectorSample& lastSample() const noexcept; const LoopStats& stats() const noexcept; const SolveStatus& status() const noexcept; };` with `LoopStats { int maxIterations; long totalIterations; long samples; }`.
- Per sample: φ(c) = detector.trial(gain·(w_in·x + w_out·clip(g0·(b0·u + z1)))), u = attenuatorFactor(baseline + c)·x, gain = amplifierGain·gainCorrection; the loop solves c = φ(c) from the committed line with compressor-sim.ts's bracket and Illinois iteration (1e-12 V, 100 evaluations), re-evaluates φ at the root, accepts, advances the make-up state. The template parameter lets the tests use a test-only detector.
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder band compressor")`):
  - with a test-only linear detector line' = α·line + β·|drive| (α, β chosen in the test) and a flat gain stage stub, the converged c equals the fixed point solved in closed form, within 1e-12 V, and `stats` counts the evaluations;
  - the bracket expansion is reached and throws nothing for a detector whose fixed point is 0.5 V away from the start (status stays clear);
  - with the real detector at x = 0 for 0.2 s, `controlVolts()` stays within 1 µV of baselineControlV;
  - a loop that cannot bracket within 1e3 V (a test detector returning c + 1) records the failure by value and outputs NaN (decision 8).
- [ ] **Step 2: Implement; run; portability.**
- [ ] **Step 3: Commit and push.** Message: "Lab: the A-type encoder's band compressor and its loop solve".

### Task 13: The cost gate

No model change. Decision 2's check before the remaining work.

- [ ] **Step 1:** In a test-only benchmark case marked `* doctest::skip()` (run with `./build/test/tests/acfx_core_tests -tc="<its name>" --no-skip`), time 1 s of one band compressor at 48 kHz on a 1 kHz sine at −30 and 0 dBV, bands 2 and 3, with nothing else running. Report µs per band-sample and the loop's mean evaluations per sample.
- [ ] **Step 2: Project** the scored run: the controller's estimate of its size is about 3e8 band-samples (C3: 568 stock and 568 studio-trick runs, most stopping at 0.5-1 s; C4: 155 each; P10's rendered runs; C6 at both rates, the 320 kHz runs the largest share), divided by decision 13's `--jobs`. If the projection exceeds 900 s, stop and report to the operator with the figures and the share per class; the operator chooses (for example decision 2(c), or decision 12(b)) before Task 14.
- [ ] **Step 3: Commit and push** the benchmark case. Message: "Lab: per-sample cost benchmark of the band compressor".

### Task 14: The summing networks and the encoder

**Files:**
- Create: `core/labs/a-type-encoder/summing-networks.h`, `core/labs/a-type-encoder/encoder.h`; `tests/core/a-type-encoder-encoder-test.cpp`.

**Interfaces:**
- `summing-networks.h`: the line netlist (each on band's output as a settable source through its mixing resistor to the line; G_L and C530 to ground; an off band's resistor removed: the band-off rule) and the addition netlist (summing-network.ts's elements, Q531's gm as a `Vccs`), each stepped by `ReactiveIntegrator<Trapezoidal>`'s linear path (the reference's trapezoidal companion 2C/h); `OutputSum { double gain, recordScale; }`.
- `encoder.h`: `struct EncoderTaps { double tp33, pin8, pin4; };` `class Encoder { public: void prepare(double sampleRateHz, const std::array<bool, 4>& bandsOn); EncoderTaps processSample(double pin10) noexcept; void process(span<const double> pin10, span<double> tp33, span<double> pin8, span<double> pin4) noexcept; double controlVolts(int band) const noexcept; const EncoderStatus& status() const noexcept; };` — v33 = input low-pass(pin10); each on band's compressor steps on its band filter's output (an off band's compressor is not computed, as block-sim.ts); the line network steps on the four outputs (0 for an off band); the addition network on the line; pin4 = gain·(v33 + recordScale·tp61).
- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder encoder")`):
  - all bands off: pin 4 equals gain × the input low-pass output, the latter computed in the test by the generated table's difference equation, within 1e-15 relative, and tp61 stays 0;
  - the line network's DC gain from one band's source equals G_mix/(Σ G_mix,on + G_L) (hand-solved in the test) after 10 time constants, within 1e-12;
  - silence (pin10 = 0, 0.2 s, stock) leaves every output within 1e-12 V of 0 and every control voltage within 1 µV of its baseline;
  - `process` over a block equals `processSample` sample by sample, bit for bit;
  - preparing at 44100 Hz (no tables) throws, naming the rate.
- [ ] **Step 2: Implement; run; portability.**
- [ ] **Step 3: Commit and push.** Message: "Lab: the A-type encoder's summing networks and the whole encoder".

### Task 15: Equivalence against the reference fixture

**Files:**
- Create: `tests/core/a-type-encoder-equivalence-detector-test.cpp` (rests and replays), `tests/core/a-type-encoder-equivalence-compressor-test.cpp` (bursts), `tests/core/a-type-encoder-equivalence-encoder-test.cpp` (the step), `tests/support/a-type-encoder-reference.h` (fixture loading, the tolerance check that reports the worst sample with its index and both values).

- [ ] **Step 1: Write the tests** (`TEST_SUITE("a-type-encoder equivalence")`), each reading the fixture, driving the C++ lab with the fixture's inputs, and applying decision 7's tolerance to every recorded sample:
  - the four rests: every node, d₀, I_E0, I_B0, Vbe0;
  - the 16 replays (the C++ `DetectorCircuit` prepared at 64 kHz, driven open loop with the recorded signed drive);
  - the 24 bursts (`BandCompressor<DetectorCircuit>` at 48 kHz): y, controlVolts, the four nodes;
  - the step (`Encoder` stock at 48 kHz): tp33, pin 8, pin 4 and the four control voltages.
  - Every test first asserts that the fixture's fingerprint equals the headers'.
  - Each test prints, on pass and fail alike, the worst |difference| per trace (the evidence for decision 7).
- [ ] **Step 2: Run.** Expected: PASS within the approved tolerance. A failure is diagnosed (which trace, which sample, the first divergence) and reported to the operator; the tolerance is not changed (decision 7).
- [ ] **Step 3: Commit and push**, with the worst differences in the commit body. Message: "Test: the C++ lab against the TypeScript reference fixture".

### Task 16: The allocation and real-time test

**Files:**
- Create: `tests/core/a-type-encoder-no-allocation-test.cpp`.

- [ ] **Step 1: Write the test** (`TEST_SUITE("a-type-encoder no allocation")`), as compressor-no-allocation-test.cpp: prepare the encoder (stock, studio trick, all off) and a band compressor per band outside the measured region; `AllocationSentinel::reset()`; run 0.25 s each of silence, a −60 dBV and a +9.5 dBV 1 kHz sine, a −50 → −30 dBV step and a 5 kHz burst with release through Qn09's cut-off; capture `allocations()` before any assertion; assert 0, and that every output is finite and every status clear.
- [ ] **Step 2: Run; portability.** Expected: PASS.
- [ ] **Step 3: Commit and push.** Message: "Test: the A-type encoder lab allocates nothing in its audio path".

### Task 17: The lab README and harness

Under decision 15(a); under 15(b) only the README, stating the departure.

**Files:**
- Create: `core/labs/a-type-encoder/README.md` (Theory: the adopted model as design §2 states it, with its known limits; Walkthrough: each header; Graduation target: the primitives already graduated in Tasks 4-8, and that the lab's own headers are the input to the effect plan; Measurements: the equivalence tests, the allocation test and the scored report), `core/labs/a-type-encoder/harness/a-type-encoder-harness.cpp`.
- Modify: `CMakeLists.txt` (target `acfx_lab_a_type_encoder_harness`, mirroring the diode-clippers harness).

- [ ] **Step 1:** Write both. The harness prints each band's rest and a −30 dBV 1 kHz burst's control-voltage minimum, maximum and final value, and exits non-zero on any status failure.
- [ ] **Step 2:** Build the target (`cmake --build --preset test --target acfx_lab_a_type_encoder_harness -j 2`), run it, portability.
- [ ] **Step 3: Commit and push.** Message: "Lab: README and harness for the A-type encoder lab".

### Task 18: The scoring rules

**Files:**
- Create, under `tools/a-type-encoder-scoring/` (each ≤ 500 lines): `cell-checks.h` (`CellCheck`, `CurveCheck`, `CheckSummary`, `summarise`, `wrapDegrees`, `passes`; plausibility-check.ts), `settling.h` (`cycleRms`, `windowRms`, `settledWindows`, `cycleBoundaryAtOrBefore`, the stops 0.5/1/2/4 s with at least 40 cycles, 0.2%; settled-run.ts), `small-signal.h` (the single-bin DFT over the 20 whole cycles ending at the stop, decision 10's level rule), `c6-timing.h` (`perCycleEnvelope`, `classifyCrossing`, `afterDriveTimes`, `validTime`, `compareC6`, the missing-result and exclusion rules; c6-measure.ts, c6-fixture.ts), `fixtures.h` (C1-C6 through the JSON reader, refusing an unknown format or a missing column, as fixtures.ts), `band-limit-rule.h` (P9 per decision 11).
- Create: `tests/core/a-type-encoder-scoring-rules-test.cpp`, `tests/core/a-type-encoder-scoring-c6-test.cpp`.

- [ ] **Step 1: Failing tests** (`TEST_SUITE("a-type-encoder scoring")`), each against an analytic answer:
  - `wrapDegrees` (−180 maps to 180; 540 to 180; −190 to 170);
  - `summarise`: a hand-built check's judged, passed, failed, worst (a missing value counts as worst) and the within-limit counts;
  - `cycleRms` of a sine of amplitude A at 5 kHz rendered at 48 kHz (9.6 samples per cycle) equals A/√2 within 1e-4 relative; of a constant equals 0;
  - `settledRun`'s stop selection: at 40 Hz the first stop tried is 1 s; a signal whose envelope settles at 1.5 s is reported settled at 2 s;
  - the DFT: magnitude and phase of a known sinusoid within 1e-9 relative and 1e-7 deg; the level rule: a test signal whose gain differs by 0.02 dB between −80 and −90 dBV moves to −90 against −100, and one never within 0.01 dB by −140 dBV becomes a mismatch with that reason;
  - P9: a 15.9 kHz C2 stock cell is above the 13.00 kHz cut-off and is reported, not judged; a C1 cell at 12.6 kHz likewise against 12.20 kHz (cut-offs from the generated limits, asserted equal to validation-method.md's table to 0.01 kHz);
  - C6 (validation-method.md's own cases): an exponential envelope (τ 5 ms) after a step gives t10 and t90 within one cycle of τ·ln(1/0.9) and τ·ln 10; `instantaneous`, `multiple` and `none` on hand-built envelopes; the partner rule's reason text; a sub-cycle cell (acfx 0.80 ms against the fixture's 0.74 ms gives +8.11% and +0.06 cycles, computed in the test as (0.80 − 0.74)/0.74 and (0.80 − 0.74) ms × 1 kHz); an unsettled run with resolved crossings is a mismatch; a null fixture cell is excluded with its reason; a missing run throws;
  - the vendored C6 reads 18 eligible cells (10 away, 8 back) of 64, with ±10%.
- [ ] **Step 2: Implement; run.**
- [ ] **Step 3: Commit and push.** Message: "Tools: the C1-C6 scoring rules in C++".

### Task 19: The scoring runner and the benchmark gate

**Files:**
- Create: `tools/a-type-encoder-scoring/run-list.h` (every run the six criteria need, in a fixed order: P10's rendered runs, C3, C4, C6 at each rate, with its configuration, frequency, level or step, and rate), `tools/a-type-encoder-scoring/run-pool.h` (a fixed pool of `std::thread`, an atomic next index, results stored by index), `tools/a-type-encoder-scoring/report-writer.h`, `tools/a-type-encoder-scoring/scoring-runner.cpp`.
- Modify: `CMakeLists.txt` (target `acfx_a_type_encoder_scoring` inside `if(ACFX_BUILD_TESTS)`, beside the lab harnesses, linking acfx_core and nlohmann_json, with `tools/` on its include path; not added to ctest; the binary lands at `build/test/acfx_a_type_encoder_scoring`).
- Create: `tests/core/a-type-encoder-scoring-runner-test.cpp`.

**Interfaces:** `acfx_a_type_encoder_scoring --jobs N --output <path>`; `--benchmark` runs the decision-13 sample and prints the projection; `--sample K` runs every K-th run only (for the determinism test). Every flag is required where it applies; a missing one is an error naming it. Each worker owns its `Encoder`, prepared per run from rest, keeping only the taps its criterion reads. Any `EncoderStatus` failure stops the run, naming the run.
- [ ] **Step 1: Failing test** (`TEST_SUITE("a-type-encoder scoring runner")`): the run list holds exactly the runs the fixtures need (counts per criterion computed in the test from the fixture files), and every C3 boost has its matched all-off run.
- [ ] **Step 2: Implement; build** (`free -h` first; `-j 2` if under 6 GiB available).
- [ ] **Step 3: Determinism.** Run `--sample 50 --jobs 1` and `--sample 50 --jobs 6` to two scratch files; `cmp` them (apart from the run-time line). Expected: identical.
- [ ] **Step 4: The gate.** With nothing else running, `free -h`, then `acfx_a_type_encoder_scoring --benchmark --jobs 6`. If the projection is over 900 s, stop: report the projection, its per-class breakdown and the cause to the operator. Nothing long runs until the operator decides.
- [ ] **Step 5: Commit and push** the runner and the test, with the benchmark output in the commit body. Message: "Tools: the parallel C1-C6 scoring runner, with its benchmark".

### Task 20: The scored run and its report

No code.

- [ ] **Step 1:** Confirm the gate passed and that no `core/`, `tools/a-type-encoder-scoring/` or generated-header change is pending. `free -h`.
- [ ] **Step 2:** `nohup ./build/test/acfx_a_type_encoder_scoring --jobs 6 --output docs/a-type-encoder/research/data/adopted-model-scores.txt > <scratchpad>/scoring.log 2>&1 &`; watch with bounded waits. Expected: under about 15 minutes, as projected. If it runs past 1.5× the projection, report the elapsed time and progress to the operator rather than letting it run on unattended.
- [ ] **Step 3: Check** by script: the report's header names the C++ commit and the fixture fingerprint; every C1-C6 fixture cell appears exactly once (counts per criterion against the fixtures); every summary line follows decision 11.
- [ ] **Step 4: Commit and push** the report. Message: "Research: the adopted model's C1-C6 scores from the C++ lab".

### Task 21: The TypeScript tool marked as the reference

**Files:**
- Modify: `tools/a-type-encoder-research/README.md` (a first paragraph: the tool is frozen as the reference for the C++ lab under the design 2026-12-16; it is not extended; its reports and tests stay as the research record; `scripts/cpp-reference.ts` is the one addition, with its commands and outputs).

- [ ] **Step 1:** Edit. Confirm `git status --short tools/a-type-encoder-research/src tools/a-type-encoder-research/test` is empty.
- [ ] **Step 2: Commit and push.** Message: "Research: the TypeScript tool marked as the frozen reference".

### Task 22: The write-up

**Files:**
- Modify: `docs/a-type-encoder/research/detector.md` and `block-model.md` (each names the adopted detector, `gain-corrected-exponential-all-with-elements`, as the working model, with the known limits of design §2, pointing to the design and the C++ lab); `README.md` (P8 decided, as Task 1 recorded it; the data table gains `adopted-model-scores.txt`; the Milestone 1 exceptions' figures updated to the C++ scores, under decision 16(a)); `plausibility.md` (a section pointing to the C++ scores: what was scored, the summary per criterion as the report gives it, and that the TypeScript block model's scores stay as the historical baseline).

- [ ] **Step 1:** Write the additions. Every figure is quoted from a committed report; no conclusion beyond the approved rules.
- [ ] **Step 2: Check every figure** in the changed text (new and existing) against the committed reports with a scratch script (each figure located in its source report by pattern; the script's output pasted in the commit body). Expected: all match.
- [ ] **Step 3: Commit and push.** Message: "Research: the write-up names the adopted model and points to its C++ scores".

### Task 23: Hand-off

- [ ] **Step 1:** The controller reports to the operator: the equivalence evidence (worst difference per trace against the approved tolerance); the allocation test's result; the scores per criterion beside the TypeScript block model's and beside design §4's expectations; the run time and the benchmark's projection; the commits; and anything a task stopped on. What Milestone 2's fidelity work targets is the operator's call.

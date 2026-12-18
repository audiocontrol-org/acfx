# A-Type Encoder Core Effect, CLI and Plugin Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

Status: **approved by the operator, 2026-12-17,** including Task 6's no-click bound.

**Goal:** Turn the real-time engine into a usable effect:
- `acfx::Effect` in `core/effects/a-type-encoder/`, with the full parameter table, the presets, atomic configuration
  changes, stereo link, the level mapping, the real-time warning and failure handling;
- the `atype` CLI in `adapters/cli/`;
- a plugin target through `acfx_add_effect_plugin`;
- 88.2 and 176.4 kHz support and all 16 band combinations.

**Spec:** `docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md`, approved 2026-12-17 with the
recommendation on R1–R7. This plan implements all of it. "Design §n" below means that record.

**Architecture:**
- **The engine,** promoted to `core/primitives/a-type-encoder/` (R1), gains five hooks: band output gains into the
  summing line, an Amount factor on the correction term, a detector timing factor, a linked control-voltage input, and
  a rest-state snapshot. All four compressors run whatever the mask (R6).
- **The effect** wraps one engine per channel:
  - a latched `Configuration`, with ramps and crossfades (design §6);
  - the calibration (design §5);
  - status: the reference indicator, the real-time warning, the failure flag and counters.
- **The CLI and the plugin** are thin adapters over the effect.

**Tech Stack:**
- C++20 for tests, the CLI and the plugin; the core headers compile as C++17.
- CMake and doctest, with the allocation sentinel.
- The TypeScript generator on Bun.
- JUCE and clap-juce-extensions through the existing `desktop` preset.
- dr_wav, pinned through CPM.

## Global Constraints

- **The CLAUDE.md commandments apply.**
  - No AI attribution in commits.
  - Commit and push per task. Pull and rebase before committing.
  - Add files by explicit path.
  - No hooks.
  - Never touch the untracked `.design-cache.before-producer-key.json` or `warm.out`.
- **The exact lab stays the reference.**
  - Its behaviour does not change.
  - Task 1 changes only include paths, and Task 2 changes only generated tables, adding rates and configurations.
  - The lab's bit-identity, equivalence, floor and allocation tests stay green throughout.
- **The engine at its reference positions stays bit-identical to itself before this plan,** at every existing rate on
  both paths: gains 0 dB, Amount 100%, timing 1×, link off, mask unchanged.
- **Real time.** No allocation, locks, I/O or throws in `process()` or on the per-sample path. `prepare` and `reset`
  may throw and allocate.
- **No fallbacks.**
  - The only failure response is design §8 (mute, flag, reset).
  - Unsupported rates, formats or channel counts are descriptive errors.
- **Independent expectations.** No acceptance criterion is authored by the implementer of what it tests. The figures
  here come from the design; any bound this plan proposes is the operator's to approve with the plan.
- **Runs.**
  - Target about 15 minutes or less, and benchmark first.
  - Check `free -h`, the load and `pgrep -a cc1plus` before heavy work.
  - The JUCE build is heavy: build only the A-type plugin target, with `-j4`.
- **Files** ≤ 500 lines, each with a header comment, with descriptive names.
- **Toolchain:** cmake and ninja from `/home/linuxbrew/.linuxbrew/bin`, Bun from `~/.bun/bin`.
- **Known baseline failures:** the templated float golden, AR2+AR3 and FR-046a/b. Only these three may fail.

## Review Focus

1. **Bit-identity at reference positions,** through every hook and through the effect's mapping.
2. **Atomic configuration and transitions** (design §6): no partial configuration ever processed; ramps and
   crossfades as specified.
3. **Stereo link** (design §7): the one-sample lag exactly as specified, on both paths, and independent mode
   untouched.
4. **Failure handling** (design §8): never a NaN out, and recovery at the next block.
5. **New tables:** the same generator and checks; classes labelled.
6. **Adapters stay thin:** no DSP in the CLI or the plugin.

---

### Task 0: Baseline

- [x] Record the HEAD commit and a full ctest run (only the three known failures).
- [x] Record the engine's pin-4 hash fixture: one C3 ramp, one noise run and one C6 step at each existing rate, on both
  paths. Store it as a frozen side-by-side copy, not as stored hashes (memory: platform-ulp goldens). It is the
  bit-identity reference for Tasks 1, 3 and 4.

### Task 1: Promote the engine to `core/primitives/a-type-encoder/` (R1)

- [x] Move the engine's headers there: `realtime-*.h`, `string-tables.h`, and the pieces the engine shares with the
  lab (generated filter and summing tables, card parameters, gain stage, limiter tables, summing networks, the
  detector law headers the engine reuses). Use `git mv` so history follows.
- [x] The lab headers include the shared pieces from their new location. Only include paths change.
- [x] Update the tests, tools, the scoring runner and the README paths.
- [x] `core/primitives/` must not include `core/labs/`. Check with grep.
- [x] **Test:** full ctest is unchanged. The lab's bit-identity tests and the engine fidelity suite pass, and the
  Task 0 fixture is bit-identical.
- [x] Commit: "Primitives: the real-time A-type encoder engine promoted from the lab".

### Task 2: Tables at 88.2 and 176.4 kHz, and all 16 band combinations

- [x] **Generator:** add 88200 and 176400 Hz to the rate list. Extend `LINE_CONFIGURATIONS` to all 16 masks, under the
  band-off rule (Rn09 removed, the summing-node rise kept). Each configuration carries its class: all-on is the
  baseline, the studio trick and the rest are Estimated.
- [x] Generate one header per rate and re-stamp the provenance (stamps only). The lab's `prepare()` rate lookup gains
  the two rates.
- [x] **Tests:**
  - The fit-band filter check at 88.2 and 176.4 kHz, with the existing bound.
    - Any band that exceeds it is a **stop**: report it to the operator, who decides whether it becomes a pinned known
      limit like 44.1 kHz band 1.
  - The 9 new line configurations against the TypeScript block model's summing weights at 48 kHz and one high rate,
    to the generator's existing tolerance.
  - Each of the 16 masks prepares and runs at every rate, on both paths.
  - The 7 old configurations are bit-identical to Task 0.
- [x] Commit and push.

### Task 3: Engine hooks

Add to `RealtimeEncoder`, each defaulting to its reference position, all noexcept on the per-sample path:

- [x] **All four compressors run** (R6). An off band's compressor is prepared and stepped, and only the summing line
  leaves it out.
  - **Test:** pin 4 at the 7 old masks is bit-identical to Task 0. An off band's compressor state matches a run in which
    it is on, sample for sample.
- [x] **Band output gain** `g_n` scales `y_n` into the summing line, after the detector tap (design §4.2).
  - **Tests:** at 1.0, bit-identical. At 0.5, the band's control voltage is unchanged (exact), and pin 8 equals a hand
    computation through the line network, to 1e-12 relative.
- [x] **Amount** `a` multiplies the `tp61` term of pin 4 (design §4.2).
  - **Tests:** at 1.0, bit-identical. At 0, pin 4 equals `kOutputSumGain · tp33`, exactly. The control voltages do not
    depend on `a` (exact).
- [x] **Timing factor** `t` scales the detector's smoothing capacitors.
  - Name the capacitors from `docs/a-type-encoder/research/detector.md` in the code: the ones that set the attack and
    release time constants, not the signal coupling capacitors. If which ones those are is unclear, **stop and ask the
    operator**.
  - Changing `t` between samples keeps the capacitor voltages.
  - **Tests:**
    - at 1.0, bit-identical;
    - at 0.5 and 2×, the settled control voltage of a C3 sine (1 kHz, −30 and −10 dBV) matches the 1× value to 1e-6
      relative (the static curve stays put, design decision 7);
      - **Operator amendment, 2026-12-17:** the bound is 1e-5 relative, plus a law check: the 2× shift is −1/4 of the
        0.5× shift, within [−0.3, −0.2], wherever the 0.5× shift is above 1e-7. Measured settled, the difference
        reaches 7.1e-6 (band 3, −30 dBV, 0.5×). It is the ripple's own shift of the mean: the ripple scales by 1/t, so
        the shift from 1× is c·(1 − 1/t²) (band 3 at −30 dBV fits c = 2.4e-6 to 2% over 0.25×–4×), not a change
        of the static curve.
    - C6's t90 scales by roughly `t`. This is a report, not a gate.
- [x] **Linked control voltage.** An optional per-band external `Vc_other` (NaN when unlinked). The attenuator takes
  `max(Vc_own, Vc_other)` (design §7), on the scalar and vector paths, with the corner handled by the existing
  snapping.
  - **Tests:**
    - NaN gives bit-identity;
    - a constant `Vc_other` below the band's control voltage changes nothing;
    - a constant above it drives the attenuator at that value, checked against the lab's attenuator law at that `Vc`;
    - scalar and vector agree to 1e-12.
- [x] **Rest snapshot.** `restState()` is captured at the end of `prepare`. `restoreRest()` copies it back with no
  solve.
  - **Test:** after a forced failure and a restore, the output equals a freshly prepared engine's, bit for bit.
- [x] Re-run the Task 8 allocation test (engine) with every hook moved off its reference position.
- [x] Commit and push, one commit per hook.

### Task 4: The effect

Files: `core/effects/a-type-encoder/` with `-parameters.h`, `-configuration.h`, `-calibration.h`, `-status.h`,
`-presets.h` and `-effect.h` (design §3).

- [x] **Parameters:** the design §4.1 table, verbatim, as `ParameterDescriptor`s with `static_assert` validity.
  Detector timing uses log skew.
  - **Operator amendment, 2026-12-17:** a continuous value within 1e-5 of its range of its reference position is
    that position (a host's normalized default, as float, lands a rounding away from it). Design §4.1.
- [x] **Calibration:**
  - k(L_ref) from design §5, in double;
  - FS = −10.46 − R + G dBV;
  - the inverse mapping on output (R3).
  - **Test:** a −18 dBFS RMS 850 Hz sine at the defaults reaches pin 10 at 300 mV RMS, within 1e-9 relative.
- [x] **Configuration latch:**
  - pending values are written by `setParameter`;
  - one `Configuration` is built at the start of `process`;
  - ramps of 20 ms for the gains and k;
  - a 20 ms crossfade between the old and new summing lines on a mask change;
  - a 20 ms dry/wet crossfade for bypass;
  - timing and link latch at the block boundary.
  - **Operator amendment, 2026-12-17:** the link crossfades over 20 ms instead. Latched at the block boundary, it
    stepped the quieter channel's control voltage, a click by Task 6's bound (6.1×; 5.0× on a preset recall that
    unlinks). During the crossfade the engine's link input is Vc_own,prev + a·(Vc_other − Vc_own,prev), a running
    0 to 1 or 1 to 0; at a = 1 it is the R7 link exactly. Design §6, §7.
- [x] **Channels:** one engine per channel, mono or stereo; more channels fails `prepare`. In linked mode, each
  channel's `Vc_other` is the other channel's committed control voltage from the previous sample (R7).
- [x] **Status:**
  - the reference indicator (design §4.3; operator amendment 2026-12-17: Reference at −18 dBFS and Bypass off are
    required, as §4.1's reference column says, and in mono the Stereo link setting is ignored);
  - the real-time warning (design §5, M = 6 dB, against the per-channel ceiling, R4/R5; "unmeasured" where no ceiling
    is pinned);
  - the sticky failure flag with its `SolveStatus`;
  - counters for failures, resets and rescues.
- [x] **Failure handling** (design §8):
  - the rest of the block is zero for that channel;
  - the channel is restored at the next block (both channels when linked);
  - the flag can be cleared through an explicit call.
  - **Operator amendment, 2026-12-17:** a failed channel's wet part is silenced, its dry part kept, so with Bypass
    fully on the output is the dry input exactly; the failure is still flagged, counted and restored. A block with a
    channel count other than the prepared one is silent and flagged. Design §8.
- [x] **Float I/O:** float in, double through the engine, float out. Denormals cannot arise in the engine's double
  state at rest. Assert this in a test with a long silence after a loud burst.
  - **Operator amendment, 2026-12-17:** they did arise (the band filters and make-up sections decay into
    subnormals: bands 3 and 4 after about 11 s of silence at 48 kHz, band 1 after about 25 s). The engine now flushes
    them: after each sample every state value and tap below the smallest normal double is set to zero
    (`subnormal-flush.h`, portable, so every adapter and the CLI get it). It is bit-identical wherever no subnormal
    arises (the Task 0 baseline and the effect's bit-identity tests pass unchanged). The test is a gate: no subnormal in
    any engine state, tap or output after the burst and 30 s of silence, at every rate the effect supports, on both
    paths. The flush's cost is reported with Task 7.
- [x] Commit and push, in pieces.

### Task 5: Presets and the reference indicator

- [x] The four presets of design §9. Each sets every parameter, and their labels carry their class. The default is
  "Studio trick (estimated)".
- [x] **Tests:**
  - each preset recalls as one configuration, with no partial-latch block;
  - the reference indicator is true only for "Original encoder" at reference positions, and false while any ramp runs;
  - automation sweeps of the band switches, timing and link.
- [x] Commit and push.

### Task 6: Effect verification

- [x] **Bit-identity:** at reference positions, unlinked and with nothing ramping, the effect's output equals
  `float(pin4 / k)` from the bare engine on the Task 0 inputs, at every rate (7), on both paths.
- [x] **C1–C6 through the effect:** add `--engine effect` to the scoring runner (reference positions, stock and studio
  trick). The full scored run must give every verdict equal to `adopted-model-scores.txt`; any difference is a
  **stop**. Expected run time is about 70 s.
  - **Operator amendment, 2026-12-17:** the runner gains `--engine effect`. The effect does not run at 320 kHz, so
    through the effect the C6 set at 64 samples per cycle is compared at 1 kHz only; the 5 kHz cells at 320 kHz stay
    covered by the engine's own scoring run (`realtime-engine-scores.txt`, verdicts equal to the lab's). Result:
    `effect-scores.txt`, no cell's verdict different from the lab's.
- [x] **Block-size independence:** block sizes 1, 32, 512 and 4096 give identical output on the C3 ramp, the eight C6
  steps and 10 s of −20 dBV noise, at 44.1 and 96 kHz.
- [x] **No clicks (bound approved by the operator with this plan, 2026-12-17).**
  - For each transition (gain, Reference, mask, timing, link, bypass, preset recall), on a 1 kHz −20 dBV sine and on
    noise: the largest |second difference| of the output during the transition window, plus 20 ms after it, must not
    exceed 2× the larger of the same measure over the 20 ms before and the 20 ms after the window.
  - A step in the output with no ramp breaks this by orders of magnitude, so the test separates a click from a ramp.
- [x] **Allocation:** 0 allocations through `process` for every rate, mono and stereo, linked and not, across every
  transition, a forced failure and its reset (engine Task 8's sentinel).
- [x] **NaN:** forced failures in every position of a block; the output never holds a NaN or infinity.
- [x] Commit and push.

### Task 7: Ceilings for the effect

- [x] The benchmark's ceiling run writes `core/primitives/a-type-encoder/a-type-encoder-ceilings.h`: per rate (7), per
  path, per build, with the build stamp.
- [x] The pin test checks the table against a fresh measurement (skip by default), as the ceiling test does now.
- [x] Measure and pin 88.2 and 176.4 kHz, and re-measure the rest.
- [x] **Cost:** the effect's overhead over the bare engine, mean per sample at 48 kHz on both paths. Report it against
  the design's target (under 5% of the engine's mean); exceeding the target is reported, not a stop.
  - Also report a stereo instance's worst block, against one channel's (R5).
- [x] **Test:** the warning's state at the design §5 table's rows, using the pinned table.
- **Operator amendments, 2026-12-17:**
  - **Confirm before counting:** in the ceiling search a failing level is measured twice more and fails only if at
    least 2 of the 3 runs fail; the ceiling is otherwise defined as before. The vote is a pure function with a unit
    test (1 of 3 failing passes, 2 of 3 fails); the writer and the pin test use it, and the run logs every vote.
  - **Stereo limits (amending R5):** the run also measures a stereo instance (two channels, unlinked, the same input)
    per rate and path for both builds, under the same rule; `a-type-encoder-ceilings.h` gains a channel-count column;
    the effect warns against the stereo row when two channels run and the mono row for one. Tests: the lookup by
    channel count, and the warning state for a scalar stereo instance at 48 kHz at the defaults, from the pinned table.
  - All 28 mono rows and the 28 stereo rows are (re-)measured rate by rate, each after the one-minute load falls below
    1.5, nothing compiled meanwhile.
  - **Operator decision, 2026-12-17:** the x86_64 scalar mono 44.1 kHz row was re-measured, and pinned as measured
    (+36 dBV, clean), because the first run was disturbed by machine load (−31 to 0 dBV failed, then everything up to
    +36 passed; it had pinned −32). The measured tables are in design §5.
  - **Operator decision "detect and use", 2026-12-17 (review I1):** every target that compiles the effect gets its
    build identity from one CMake helper (`acfx_set_a_type_encoder_build`), from its architecture and flags; the
    ceilings header `#error`s on a mismatch; elsewhere "unmeasured". Tasks 8 and 9 call the helper on their targets.
  - **Review I2/M3:** no public way to pick a build; the ceiling is resolved once at `prepare`.
  - **Operator decision "re-measure both ways", 2026-12-17 (review M1, M2):** stereo is measured per sample
    alternating channels, as the effect runs it, unlinked and linked; the header gains a link column; the effect warns
    against the row for its channel count and Stereo link. Every stereo row (56) is re-measured under the same rules;
    mono rows are not.
  - **Operator decision, 2026-12-17:** the x86_64_v3 AVX2 stereo-linked 44.1 kHz row was re-measured and pinned as
    measured (−28 dBV, 60 levels above it passing again, isolated failures at −27 and −8), because the first run
    (−9, everything from −8 to +34 passing above it) looked load-disturbed. At the defaults it still warns.
  - **Re-review C1, I-A, M-a (2026-12-18):** the identity is derived by the compiler from its predefined macros under
    the target's real flags (`a-type-encoder-build-identity.h`), exactly the v3 set or the baseline, Linux x86-64
    64-bit; a mismatch gives none, never a broken build. The measurement targets exist only on a Linux x86-64
    GCC/Clang 64-bit host. A probe project tests the detection (ctest `a_type_encoder_build_identity_detection`).
  - **Operator decision I-B, 2026-12-18:** only `-O3 -ffp-contract=fast` (not Debug) counts as the measured build
    (`acfx_use_a_type_encoder_measured_flags`); the lab's tests and the scoring runner read "unmeasured", and the
    tests name a build through the test-only seam (now a friend only under a test-only macro, M-d). The exact rule
    is in design §5.
  - **Operator decision M-g, 2026-12-18:** the linked AVX2 rows (both builds, 7 rates) are re-measured on differing
    material (the scanned level on channel 0, the same sine 10 dB lower on channel 1); each linked row pins the lower
    of the same-signal and differing-level ceilings and records both. The stereo pair is proven bit-identical to the
    effect on that material, and on the AVX2 path where the CPU has it (M-e). Measured 2026-12-18: 13 of the 14 rows
    (same-signal / differing-level, dBV: x86_64 44.1 +34/+37, 48 +33/+33, 64 −32/−19, 88.2 −36/−34, 96 −36/−35,
    176.4 and 192 floor/floor; x86_64_v3 44.1 −28/+37, 48 +32/+33, 64 −32/−19, 88.2 −36/−34, 96 −36/−35, 176.4
    floor/floor). The differing-level material was nowhere worse, so no pinned figure changed. **Operator decision,
    2026-12-18:** x86_64_v3 192 kHz differing-level is not measured (its same-signal row is already at the floor, so
    the pinned figure cannot change). The tables are in design §5.
- [x] Commit and push.

### Task 8: The `atype` CLI

- [x] New adapter `adapters/cli/`, with dr_wav pinned through CPM. Record its licence in the third-party licences
  file.
- [x] The command line as in design §10, with every flag mapped through the parameter table, not parsed
  independently.
- [x] **Formats:**
  - read and write 16-, 24- and 32-bit integer and 32-bit float WAV, mono or stereo;
  - other formats or channel counts are descriptive errors with a non-zero exit;
  - the output format is the input's unless `--format` says otherwise.
- [x] **Metadata JSON:** the configuration, reference status, rate, path, ceiling and warning, counters, and build
  stamps.
- [x] **Build flags:** the release `atype` target calls `acfx_use_a_type_encoder_measured_flags` (`-O3
  -ffp-contract=fast`, the measured flags; design §5), so a baseline or v3 build reads its pinned ceilings; any other
  flags read "unmeasured".
- [x] **Tests** (`tests/adapters/cli/`):
  - a round trip in each format;
  - the CLI output equals the effect's output on the same input, in 512-sample blocks;
  - every error path;
  - the metadata fields are present with their values;
  - `--preset` and `--bands` match the parameter table.
- [x] Commit and push.

### Task 9: The plugin target

- [x] Add an `acfx_add_effect_plugin` call to `adapters/plugin/CMakeLists.txt`:
  - EFFECT_TYPE `acfx::ATypeEncoderEffect`;
  - PRODUCT "acfx A-Type Encoder" (no "Dolby", record §3);
  - a unique PLUGIN_CODE and CLAP_ID `org.acfx.a-type-encoder`;
  - CLAP features audio-effect.
  - Development builds use the harmonic-readout editor (record §7).
  - The plugin's targets that compile the effect call `acfx_use_a_type_encoder_measured_flags` (`-O3
    -ffp-contract=fast`, the measured flags; design §5); any other flags read "unmeasured".
- [x] Build the target under the `desktop` preset on this machine (VST3 and CLAP; AU is macOS only). If JUCE cannot
  build here, **stop and report**; do not work around it.
- [x] **Tests:**
  - any existing plugin tests run for the new target;
  - the parameter list the plugin exposes matches the table (names, ranges, defaults).
- [x] Commit and push.
- **Done 2026-12-18:**
  - Target `acfx_plugin_a_type_encoder`, PLUGIN_CODE `Aate` (the others: `Asvf`, `Amdl`); the shared-code target
    calls `acfx_use_a_type_encoder_measured_flags` once (the VST3 and CLAP wrappers compile only their wrappers);
    `acfx_add_effect_plugin` links no `juce_recommended_lto_flags`.
  - Built under `desktop` on the Linux x86-64 desktop: `acfx A-Type Encoder.vst3` and `.clap`.
  - Identity: the plugin's `plugin-processor.cpp` compiles with `-DACFX_A_TYPE_ENCODER_MEASURED_FLAGS=1 -O2 -g -O3
    -ffp-contract=fast` and its preprocessor gives `ACFX_A_TYPE_ENCODER_BUILD "x86_64"`; the plugin test checks the
    effect inside the plugin reads the pinned x86_64 rows at 48 kHz, mono and stereo.
  - Adapter glue (all plugins): an effect's `prepare` that throws (the A-type encoder at an unsupported rate) no
    longer escapes `prepareToPlay`; the plugin keeps the message (`prepareError()`), logs it, and is silent until a
    later `prepareToPlay` succeeds. Mono and stereo only was already the factory's layout rule.
  - Tests: `tests/adapters/plugin/` (desktop configured with `-DACFX_BUILD_TESTS=ON`; no plugin tests existed
    before): the §4.1 table (names, kinds, ranges, units, defaults), the timing skew, layouts, identity, a refused
    rate, audio.
  - **Review and operator decisions, 2026-12-18:**
    - JUCE re-exports the shared code's compile definitions to the VST3/CLAP wrappers; `acfx_add_effect_plugin` now
      keeps `ACFX_EFFECT_TYPE`, `ACFX_EFFECT_HEADER` and `ACFX_A_TYPE_ENCODER_MEASURED_FLAGS` out of that re-export,
      so only the shared code compiles with the measured macro. ctest `a_type_encoder_measured_flags_targets`
      checks, from `compile_commands.json`, that no target which skipped the identity helper has it (I2).
    - The plugin test reads the identity from the effect inside the plugin (`status().build`), not re-derived (M8).
    - Session state (versioned XML, refused if unknown, applied as one transaction), the four presets as programs
      through the host-parameter path, the host's bypass is the effect's Bypass, `reset()` forwarded, no FTZ/DAZ
      for the A-type effect, only changed parameters pushed, typed text in units, × for the timing, VST3
      Fx|Dynamics, no checkout path in the plugins or atype (`-ffile-prefix-map`).
    - A refused sample rate stays silent (operator). Plugin tests are local only (operator).
    - A ctest that matches no doctest case now fails; 53 test case names with ';' were renamed so they run.
    - Re-review, 2026-12-18:
      - presets leave Bypass alone (operator; `presetSetsParameter`);
      - one writer at a time across each parameter transaction;
      - no checkout path in clap_juce_extensions or DaisySP either (ctest `plugin_modules_hold_no_checkout_path`);
      - typed text that is not a number in the parameter's units is rejected, for every plugin, with SVF and
        Modulated Delay typed-text tests;
      - `invalidate()` in `prepareToPlay` is kept as defensive;
      - the plugin's programs follow the effect's `presetSetsParameter` hook (`forEachProgramValue`), not a
        bypass-id check of their own (Task 10 docs review);
      - the measured-flags check runs only under the Makefile and Ninja generators;
      - the FTZ/DAZ claim now says that a host's own DAZ changes only subnormal inputs.
    - **CLAP bypass (known limit):** clap-juce-extensions never marks a parameter `CLAP_PARAM_IS_BYPASS`, so CLAP
      hosts still show their own bypass besides the effect's Bypass. VST3 maps it correctly. JUCE's AU wrapper maps it in the
      same way as VST3, but AU is not built or tested here (macOS only). No upstream work.

### Task 10: Docs and hand-off

- [x] `core/effects/a-type-encoder/README.md`:
  - parameters and their reference positions;
  - the mapping, with FS for the defaults;
  - the ceilings table and the warning;
  - stereo cost;
  - the link law and its lag;
  - failure handling;
  - presets and classes;
  - known limits (192 kHz, scalar 96 kHz, unmeasured platforms);
  - the `atype` CLI's output files (Task 8 re-review minor 7, from `adapters/cli/atype-main.cpp`'s header): written to
    a temporary file and renamed, audio and metadata committed together; a writable file in a read-only directory
    is refused; the replaced file keeps the permission bits but not the owner, ACLs or extended attributes, and
    other hard links keep the old contents; symbolic links written through, a dangling one refused; SIGINT and
    SIGTERM remove the temporary files, SIGKILL leaves them; /dev/null may take both outputs; a FIFO is refused.
- [x] The design gets a §13 outcome; tick the plan.
- [x] A hand-off to the operator.
- [x] Commit and push.
- **Done 2026-12-18:** the README (`core/effects/a-type-encoder/README.md`), design §13, and the hand-off
  `docs/a-type-encoder/handoff-2026-12-18.md`. The effect's cost was re-run for the README (x86_64, 48 kHz, under
  load 9.6, indicative; recorded in `docs/a-type-encoder/research/data/effect-cost.txt`): overhead +0.21 % / +6.84 % (AVX2, blocks of 32 / 512) and +0.72 % / +0.65 % (scalar); the stereo
  instance's worst block 1.81× mono's (AVX2) and 0.89× (scalar).

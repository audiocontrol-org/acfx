# A-type encoder: the core effect, the CLI and the plugin target — design record

**Status:** approved by the operator, 2026-12-17, with the recommendation on every review point (§11).

**Requirements baseline:**
- the input spec, [`2026-12-08-dolby-a-encoder-design.md`](2026-12-08-dolby-a-encoder-design.md) (§n below);
- the acfx design record, [`2026-12-08-a-type-encoder-acfx-design.md`](2026-12-08-a-type-encoder-acfx-design.md)
  ("record §n" below), which amends it.

Everything there stands unless this record says otherwise.

## 1. Context

The real-time engine is finished (`2026-12-16-a-type-encoder-real-time-encoder-design.md`, §9 outcome):
- `RealtimeEncoder` in `core/labs/a-type-encoder/` reproduces the exact lab within ε 2.3e-8.
- Its C1–C6 verdicts equal the lab's.
- It allocates nothing.
- It meets the cost targets at 44.1, 48 and 96 kHz on the AVX2 path. 192 kHz is not real time on this CPU class.
- Its *real-time ceiling* (the loudest input level at which every block stays real time) is pinned per rate and path.

The engine's decision 7 left the core effect to this design: parameters, presets, the reference-level mapping, float
I/O and plugin hookup.

## 2. Operator decisions (2026-12-17)

1. **Scope: the effect, the CLI and the plugin target.**
   - In scope:
     - the `acfx::Effect` with the full parameter table (§7.1 primary controls and the record §6a advanced controls);
     - the §7.3 presets;
     - the record §6b atomic configuration changes;
     - the `atype` CLI (§8.2, record §6);
     - the plugin target through `acfx_add_effect_plugin`, using the host's parameter list.
   - Out of scope, left in Milestone 3: the metering handoff, the editor selection point and the dedicated UI (record
     §7, through `/frontend-design`).
2. **Above the real-time ceiling: run, warn, document.**
   - The effect always processes. The engine stays correct above its ceiling; it is just not guaranteed real time.
   - The effect reports a *real-time warning* status whenever the current mapping lets the input exceed the ceiling of
     the rate and path it runs at (§5).
   - The CLI prints this status in its metadata, and the docs state the limits.
   - Nothing is refused, and the calibration is not capped.
3. **Engine failure: mute, flag, auto-reset.**
   - If the engine records a decision-7 failure, that channel outputs silence for the rest of the block. NaN never
     reaches the host.
   - A sticky failure flag carries the recorded `SolveStatus`. It stays set until the user or host clears it, or
     `reset()` is called.
   - The channel's engine returns to its rest state at the next block boundary, and audio resumes.
   - Failures and resets are counted. No other processing is substituted.
4. **Sample rates: generate 88.2 and 176.4 kHz.**
   - The existing generator produces filter and summing tables for 88.2 and 176.4 kHz, under the same fit-band filter
     check as the other rates.
   - Any rate that exceeds its bound becomes a known limit pinned in a test, like 44.1 kHz band 1, and goes to the
     operator.
   - Supported rates: 44.1, 48, 64, 88.2, 96, 176.4 and 192 kHz.
   - Any other rate fails `prepare()` with a descriptive error that lists the supported rates.
   - The ceilings at 88.2 and 176.4 kHz are measured and pinned like the others.
5. **All 16 band combinations: generate the 9 missing summing tables.**
   - The rule for every combination is the band-off rule (`docs/a-type-encoder/research/block-model.md`, "The band-off
     rule", Estimated): the band's mixing resistor Rn09 is removed and the summing-node rise is kept.
   - The four band switches are then free.
   - Classes are kept apart (record §5a). All-on is the baseline. Studio trick is "Studio trick (estimated)", as the
     research fixes it. Every other combination is Estimated and validated for internal correctness only.
6. **Stereo link: a shared control voltage.**
   - In linked mode, each band's attenuator in both channels is driven by the larger of the two channels' control
     voltages for that band.
   - It is a modern, non-reference feature, labelled as such (§6.6).
   - Independent processing (two cards) is the reference mode and the default.
7. **Detector timing: one capacitor scale.**
   - A single factor scales the detector's smoothing capacitors in every band, so attack and release move together and
     the static curve stays where it is. The reference position is 1.0.
   - It is labelled Estimated, and fidelity is claimed only at 1.0.

## 3. Where the code lives

| Piece | Location |
|---|---|
| Engine | Promoted to `core/primitives/a-type-encoder/` (R1): the `realtime-*.h` headers, the tables they use, and what they share with the lab. The exact lab stays in `core/labs/a-type-encoder/` as the reference and includes the shared pieces from there. |
| The effect | `core/effects/a-type-encoder/`: `a-type-encoder-effect.h`, `-parameters.h`, `-presets.h`, `-configuration.h` (the latched configuration and its transition), `-calibration.h` (the level mapping) and `-status.h`. Each file stays under ~300–500 lines. |
| The CLI | New adapter `adapters/cli/`, building `atype` (record §6). The WAV library is pinned through CPM and GPL-3.0-compatible (record §11; dr_wav, public domain or MIT-0, is the builder's proposal). |
| The plugin | One more `acfx_add_effect_plugin` call in `adapters/plugin/CMakeLists.txt`: VST3, AU and CLAP. |
| Tests | `tests/core/a-type-encoder-effect-*.cpp`, and `tests/adapters/cli/` for the CLI. |

The effect satisfies `acfx::Effect` (`core/dsp/effect.h`):
- `prepare` and `reset` may throw or allocate;
- `process` is noexcept, with no allocation, locks or I/O;
- `setParameter` takes normalized values and only writes pending values.

## 4. Parameters

### 4.1 The table

One table drives the plugin and the CLI (record §6a). Every advanced control has a locked reference position.

| Parameter | Range | Default | Reference position | Notes |
|---|---|---|---|---|
| Input | −24 to +24 dB | 0 dB | 0 dB | Applied before the calibration (§6.4: independent of the reference). |
| Output | −24 to +24 dB | 0 dB | 0 dB | Applied after the inverse mapping. |
| Reference | −30 to −10 dBFS RMS | −18 dBFS RMS | −18 | The digital level of Dolby Level (P2, decided 2026-12-11). |
| Band 1–4 | off / on | studio trick: off, off, on, on | per preset | Four switches, all 16 combinations (decision 5). |
| Amount | 0–100% | 100% | 100% | Scales the combined correction (§7.1). See §4.2. |
| Stereo link | independent / linked | independent | independent | Decision 6. |
| Bypass | off / on | off | off | Click-free (§6). |
| Band 1–4 correction gain (advanced) | −12 to +6 dB | 0 dB | 0 dB | Scales one band's output into the summing line. See §4.2. |
| Detector timing (advanced) | 0.25× to 4× | 1× | 1× | Decision 7. Log skew. |

The ranges are decided (R2).

**Reference positions under float automation** (operator, 2026-12-17): a continuous value within 1e-5 of its range of
its reference position is taken as that position, since a host's normalized default, carried as a float, lands a
rounding away from it.

### 4.2 Where Amount and correction gain act

- **Amount** scales the correction's share of the output sum. The engine forms
  `pin4 = kOutputSumGain · (tp33 + kOutputSumRecordScale · tp61)`, and Amount multiplies the `tp61` term.
  - At 100% this is the engine unchanged, bit-identical.
  - At 0% pin 4 is the direct branch alone, which is not the card with every band off: the off rule keeps the line
    and its rise.
  - The detectors read the compressors' own outputs, before this point, so Amount never changes the gain law.
- **Band correction gain** scales that band's compressor output `y_n` as it enters the summing line, after the
  detector tap. It changes the correction sum, not the band's loop.
  - At 0 dB it is bit-identical to the engine.
  - Gain at its minimum is not "band off". Off is the switch, under the off rule.

### 4.3 Reference indicator

The effect computes a `reference` status: true only when the latched configuration has every control with a
reference position in §4.1's column at it (every advanced control, Input, Output, Reference at −18 dBFS RMS, Amount,
Stereo link independent and Bypass off), a band combination whose class is hardware-reference (§6b, record §5a), and
nothing ramping or crossfading. In mono the Stereo link setting is ignored (operator, 2026-12-17).
- Today only all-on is hardware-reference: the studio trick is Estimated.
- The CLI prints the status; the UI shows it in Milestone 3.

## 5. Level mapping and the real-time warning

**Mapping** (`calibration.md`, "The proposed plugin default"):
- A sine at L dBFS RMS (AES17: a full-scale sine is 0 dBFS RMS) stands for 0.300 × 10^((L − L_ref)/20) V RMS at pin 10.
  L_ref is the Reference parameter.
- The input sample is multiplied by the Input gain and by one volts-per-unit factor k(L_ref), then handed to the engine
  in double precision.
- The output is pin 4 divided by the same k(L_ref), multiplied by the Output gain, and converted to float.
- The card's own gain (for example +4.36 dB at 20 Hz on the direct path, `validation-method.md`) therefore shows as
  it is. Decided (R3).

**Full-scale level.** For Reference R (dBFS RMS) and Input gain G (dB), full scale stands for
FS = −10.46 − R + G dBV RMS at pin 10.
- At the defaults: +7.54 dBV.
- At the extremes of §4.1: −10.46 + 30 + 24 = +43.5 dBV. This is inside the engine's input range of at least +60 dBV
  (engine decision 5), so loudness alone never causes a failure.

**Real-time warning.**
- At `prepare` the effect knows the rate and the engine path (AVX2 or scalar), and so the pinned ceiling C for that
  pair.
- The warning is raised whenever FS > C − M, where M is a margin of 6 dB (R4).

| Rate and path | Ceiling | FS at the defaults | Status at the defaults |
|---|---|---|---|
| 44.1 kHz, AVX2 / scalar | +41 / +36 dBV | +7.54 | well within |
| 48 kHz, AVX2 / scalar | +38 / +32 dBV | +7.54 | well within |
| 96 kHz, AVX2 / scalar | +37 / −38 dBV | +7.54 | within / **warning** |
| 192 kHz, any path | −27 dBV | +7.54 | **warning** |

The Ceiling column above is the design-time estimate, superseded by the measured tables below (review M6); its
statuses at the defaults, one channel on x86_64, are what the ceilings test pins.

**Measured, 2026-12-17** (AMD Ryzen 3 3100, `a-type-encoder-ceilings.h`, every row under confirm-before-counting;
recorded for the operator, the table above unchanged). Ceilings in dBV, scalar / AVX2; "floor": −40 dBV itself fails.

Mono:

| Rate | x86_64 | x86_64_v3 |
|---|---|---|
| 44.1 kHz | +36† / +42 | +37 / +41 |
| 48 kHz | +32 / +38 | +33 / +38 |
| 64 kHz | −40 / +34 | −31\* / +34 |
| 88.2 kHz | −38 / +37 | −37 / +36 |
| 96 kHz | −38 / +38 | −36 / +37 |
| 176.4 kHz | floor / −28 | floor / −27\* |
| 192 kHz | floor / −28 | floor / −29 |

Stereo, measured as the effect runs it (per sample alternating channels; operator decision "re-measure both ways"),
unlinked and linked; every scalar stereo row, unlinked and linked, is at the floor on both builds, so only AVX2 is
shown:

| Rate | x86_64 unlinked | x86_64 linked | x86_64_v3 unlinked | x86_64_v3 linked |
|---|---|---|---|---|
| 44.1 kHz | +32 | +34 | +32 | −28‡\* |
| 48 kHz | +29 | +33 | +29 | +32 |
| 64 kHz | −37\* | −32\* | −35\* | −32\* |
| 88.2 kHz | −36 | −36 | −36 | −36 |
| 96 kHz | −36 | −36 | −36 | −36 |
| 176.4 kHz | floor | floor | floor | floor |
| 192 kHz | floor | floor | floor | floor |

**Linked rows, two materials (operator decision M-g, 2026-12-18).** Each linked AVX2 row is measured on the same
signal on both channels (2026-12-17) and on differing-level material (the scanned level on channel 0, the same sine
10 dB lower on channel 1, 2026-12-18), under the same rules; the row pins the lower and its comment records both. The
linked column above is the pinned figure. Same-signal / differing-level → pinned, dBV:

| Rate | x86_64 | x86_64_v3 |
|---|---|---|
| 44.1 kHz | +34 / +37 → +34 | −28‡\* / +37 → −28 |
| 48 kHz | +33 / +33 → +33 | +32 / +33 → +32 |
| 64 kHz | −32\* / −19\* → −32 | −32\* / −19\* → −32 |
| 88.2 kHz | −36 / −34 → −36 | −36 / −34 → −36 |
| 96 kHz | −36 / −35 → −36 | −36 / −35 → −36 |
| 176.4 kHz | floor / floor → floor | floor / floor → floor |
| 192 kHz | floor / floor → floor | floor / not measured§ → floor |

The differing-level material was nowhere worse than the same signal, so no pinned figure and no status at the
defaults changed. Two votes changed an outcome, both on x86_64_v3 differing-level: +37 at 44.1 kHz and −19 at 64 kHz
each failed 1 of 3 runs and so passed.

§ Not measured, operator decision 2026-12-18: the same-signal row is already at the floor, so the pinned figure (the
lower of the two) cannot change.

The earlier stereo rows (two engines each running its whole block, one after the other) were: scalar at the floor
everywhere; AVX2 44.1 kHz −20\*, 48 kHz +27 (v3 +28), 64 kHz −38, 88.2 kHz −36, 96 kHz −37, 176.4 and 192 kHz at
the floor. Linked rows are not below unlinked ones everywhere (AVX2 44.1, 48 and 64 kHz are higher linked); this is
reported, not assumed.

† Re-measured on 2026-12-17 by operator decision: the first run was disturbed by machine load (−31 to 0 dBV failed,
then everything up to +36 passed, pinned −32). The re-run, at load 0.38, is clean: every level up to +36 passed at
once, and +37 to +70 failed both their runs.

‡ Re-measured on 2026-12-17 by operator decision: the first run (−9, everything from −8 to +34 passing above it)
looked load-disturbed. The re-run, at load 1.31: every level from −40 to −28 passed at once; −27 failed 2 of 3;
−26 to −9 passed at once; −8 failed 2 of 3 (as in the first run); −7 to +34 passed at once; +35 to +70 failed both
their runs. Pinned as measured: −28, with 60 levels above it passing again.

\* Not monotonic: levels above the pinned ceiling passed again. Mono: x86_64_v3 scalar 64 kHz (3, up to +14),
x86_64_v3 AVX2 176.4 kHz (one, −25). Stereo AVX2: 64 kHz unlinked (3, up to −29, both builds), 64 kHz linked
(x86_64 15 up to +16; x86_64_v3 22 up to +25), x86_64_v3 44.1 kHz linked (60, up to +34; isolated failures at −27 and −8).
Linked differing-level, 64 kHz: x86_64 (2, up to −2; −5 and −4 failed 2 of 3), x86_64_v3 (4, up to +6; 0 and +5
failed 2 of 3); neither is the pinned figure. Pinned as the search found them; their treatment is the operator's call.

At the defaults (FS +7.54 dBV) every mono status of the table above holds. Stereo at the defaults is within at 44.1
and 48 kHz on AVX2, unlinked and linked, except x86_64_v3 44.1 kHz linked (−28‡\*, a warning); everywhere else it warns.

- **The ceilings are per channel count.** In stereo two channels run, so the worst block of a stereo instance can be
  about twice one channel's. Decided (R5) as the per-channel ceiling with the stereo cost documented; **operator
  amendment, 2026-12-17:** stereo limits are pinned too. The run measures a stereo instance (two channels, the same
  input on both) per rate and path for each build, and the table carries a channel-count column. **Operator decision
  "re-measure both ways", 2026-12-17:** the stereo instance is run as the effect runs it, per sample alternating
  channels (channel 0, then channel 1, inside each 32-sample block's timing window, each engine with its own taps),
  and measured both unlinked and linked (the other channel's committed control voltage of the previous sample on every
  band, then each commits its own: the effect's link fully on). Two bare engines do this work exactly as the effect
  does: their output equals the effect's bit for bit, unlinked and linked, so the bare engines are measured. The table
  carries a link column (mono rows are unlinked). The effect resolves, at `prepare`, the row for its channel count
  (and in stereo both link rows), and warns against the row for its channel count and its latched Stereo link setting;
  only FS is recomputed per block.
- **Confirm before counting (operator, 2026-12-17).** In the ceiling search a level counts as failing only if it
  fails again when re-measured: a failing level is measured twice more, and it fails only if at least 2 of the 3 runs
  fail (once 2 have failed the third is not taken: it cannot change the outcome). The ceiling's definition is otherwise
  unchanged: the highest level from which every lower level passes. Every vote is logged by the run.
- **Build identity: detect and use; only the measured flags (operator, 2026-12-17; re-review C1, I-A, I-B).** The
  identity is derived by the compiler, from its own predefined macros under the target's real flags, in
  `a-type-encoder-build-identity.h`; CMake only says whether the flags are the measured ones. A target gets an
  identity only when all of the following hold, and otherwise none ("real time unmeasured", never a broken build):
  - **The measured flags.** `acfx_set_a_type_encoder_build` (`cmake/acfx-a-type-encoder-build.cmake`), called once
    per target (a second call is a configure error: its check would miss the dependencies' interface options), defines
    `ACFX_A_TYPE_ENCODER_MEASURED_FLAGS` only when all of these hold:
    - GCC or Clang, not the Debug configuration, CMake 3.27 or later;
    - the target's effective compile options (its own, its dependencies' interface options and options added after
      the call, evaluated per configuration, multi-config generators included), reduced to the `-O` levels, the
      `-ffp-*` options and the refused options below, deduplicated, without `-march=x86-64`, `-march=x86-64-v3` and
      `-mtune=generic`, are exactly **`-O3 -ffp-contract=fast`**;
    - no refused option in the target directory's `CMAKE_CXX_FLAGS` (which carries `CMAKE_CXX_FLAGS_INIT`, a
      toolchain file's flags and `CXXFLAGS`) nor in its `CMAKE_CXX_FLAGS_<CONFIG>` for the configuration. Their `-O`
      level and `-ffp-contract` are allowed: they come before the target's options on the command line, so the
      target's `-O3 -ffp-contract=fast` are the ones in force (RelWithDebInfo's `-O2 -g` stays allowed);
    - no `COMPILE_FLAGS` string on the target, and no `COMPILE_OPTIONS` or `COMPILE_FLAGS` on any source file it
      compiles (they follow the target's options): its own, and its dependencies' `INTERFACE_SOURCES`, transitively.
      Interface sources (JUCE's modules add their `.cpp` files so) compile under the consuming target's own options,
      already checked, so they keep its identity unless one carries options of its own (Task 8 re-review I-1,
      2026-12-18; per-source properties are read in the target's directory, the one CMake applies);
    - no generator-expression source, the target's own or a dependency's interface source (its options cannot be
      checked; Task 7 final review, 2026-12-18);
    - no link-time optimisation: no `INTERPROCEDURAL_OPTIMIZATION` on the target, for any configuration (set on it or
      initialised from `CMAKE_INTERPROCEDURAL_OPTIMIZATION`), and `-flto*` is refused (the code is compiled again at
      link time, under flags this check never sees; Task 7 final review, 2026-12-18).

    Refused wherever checked: `-fsanitize*`, `-flto*`, `-fno-inline*`, `-fno-tree-vectorize`, `-pg`, `--coverage`,
    `-fprofile-*`, `-finstrument-functions*`, `-Ofast`, `-ffast-math`, `-funsafe-math-optimizations`,
    `-fassociative-math`, `-freciprocal-math`, `-f[no-]finite-math-only`, `-f[no-]math-errno`, `-f[no-]signed-zeros`,
    `-f[no-]trapping-math`, `-f[no-]rounding-math`, `-fno-fast-math`, `-fno-unsafe-math-optimizations`,
    `-ffp-model=*`, `-fexcess-precision=*`, `-mfpmath=*`, and any `-march` or `-mtune` other than `-march=x86-64`,
    `-march=x86-64-v3` and `-mtune=generic`. `acfx_use_a_type_encoder_measured_flags(<target>)` adds `-O3
    -ffp-contract=fast` and calls it: the measurement targets and the release CLI and plugin (Tasks 8 and 9) use it.
  - **The compiler agrees.** `__OPTIMIZE__`; not `__OPTIMIZE_SIZE__`, `__FAST_MATH__`, `__NO_INLINE__`,
    `__FINITE_MATH_ONLY__` 1, `__SANITIZE_ADDRESS__`, `__SANITIZE_THREAD__`, nor (where `__has_feature` exists)
    the address, thread, memory or undefined-behaviour sanitizer (GCC defines no macro for `-fsanitize=undefined`
    or for link-time optimisation: those are caught only by the CMake check above); Linux, GCC or Clang, `__x86_64__` with 64-bit
    pointers (no `-m32`, no `-mx32`), `__SSE2_MATH__`.
  - **`x86_64_v3`**: `__AVX2__`, `__FMA__`, `__BMI2__`, `__F16C__`, `__LZCNT__`, `__MOVBE__` and none of
    `__AVX512F__`, `__AES__`, `__PCLMUL__`, `__SHA__`, `__RDRND__`, `__RDSEED__`, `__ADX__`, `__XSAVEOPT__`,
    `__FSGSBASE__`, `__SSE4A__`, `__CLFLUSHOPT__`, `__PRFCHW__` (that is `-march=x86-64-v3`; not `-march=haswell` or
    `native`). **`x86_64`**: none of `__SSE3__`, `__SSSE3__`, `__SSE4_1__`, `__SSE4_2__`, `__POPCNT__`, `__AVX__`,
    `__AVX2__`, `__FMA__`, `__BMI__`, `__BMI2__`, `__F16C__`, `__LZCNT__`, `__MOVBE__`, `__AVX512F__`, `__AES__`,
    `__PCLMUL__`, `__SHA__`, `__SSE4A__` (the baseline, no `-march`).

  So the lab's tests and the scoring runner (RelWithDebInfo `-O2`, contraction off) read "unmeasured"; the tests name
  a build through the test-only seam. A hand-set `ACFX_A_TYPE_ENCODER_BUILD` is refused at compile time. The
  measurement targets (and the detection probe, ctest `a_type_encoder_build_identity_detection`, 81 cases in every
  configuration plus three double-call configures; registered with CMake 3.27 or later) exist only on a host that can be a measured build (Linux x86-64, GCC or Clang, 64-bit); elsewhere
  configure skips them with a message. The identity names the compiled build; the engine path (scalar or AVX2) is
  still chosen at run time. No caller can pick another build's rows (only the tests' friend can, under a test-only
  macro). Windows, if ever measured, needs `_M_X64` and its `/arch` option read instead.
- **Where the ceilings live.** They are a measured, per-build table, `a-type-encoder-ceilings.h`, written by the
  benchmark's ceiling run and pinned by its test. The effect reads that table; it never measures at run time.
- **Builds and platforms not measured** (macOS, Apple Silicon, Windows, ARM) get no pinned ceiling. On those the
  warning reads "real time unmeasured on this platform", not a pass.

## 6. Configuration changes (record §6b)

**Atomic configuration.**
- `setParameter` writes a pending value.
- At the start of `process`, if anything is pending, the effect builds a new `Configuration`: band mask, Amount, band
  gains, timing factor, link, Reference, Input and Output. It latches it whole.
- A partial mix is never processed.

**Transitions.**
- **Gains** (Input, Output, Amount, band gains) ramp linearly over 20 ms. The engine sees no step, and no state is
  touched.
- **Reference** ramps k(L_ref) the same way.
- **Band mask.** All four compressors always run, whether their band is on or off. This is the off rule, under which
  an off band's compressor keeps running, and it keeps every compressor's state continuous.
  - A mask change therefore changes only the summing line.
  - The old and the new line networks both run for 20 ms, and their outputs are crossfaded.
  - The cost of running four compressors is the stock configuration's cost, which is the cost the targets were
    measured on. Decided (R6).
- **Detector timing.** A new factor changes the detectors' trapezoidal companion constants. Capacitor voltages carry
  over, and the change latches at the block boundary. A click test covers it.
- **Stereo link on/off** crossfades over 20 ms (operator, 2026-12-17; first designed to latch at the block boundary,
  which stepped the quieter channel's control voltage, a click). See §7.
- **Bypass** crossfades from processed to dry over 20 ms. The engine keeps running, so returning is seamless.

**Tests** (record §6b):
- preset recall;
- automation sweeps across band toggles, timing and link;
- the reference indicator during transitions;
- a no-click bound on each transition. The bound is a test proposal for the operator, under the rule that an agent
  never sets acceptance criteria for its own artifact.

## 7. Stereo link (decision 6)

- **Linked law.** In each band, the attenuator of each channel takes Vc_eff = max(Vc_own, Vc_other).
- **The problem.** Inside one sample the engine solves the attenuator and the detector jointly, so the two channels
  would become one coupled solve.
- **Decided: a one-sample lag.**
  - Each channel solves with Vc_other taken from the other channel's committed control voltage at the previous sample.
  - Within the solve, max(Vc_own, constant) is a piecewise law with one corner, and the engine's corner snapping
    already handles corners of that kind.
  - The lag is one sample: 23 µs at 44.1 kHz, against detector time constants of milliseconds.
  - Linked mode is non-reference, so its fidelity is internal correctness only. Independent mode is untouched,
    bit-identical.
  - Decided (R7).
- **Switching the link** (operator, 2026-12-17). It crossfades over 20 ms. During the crossfade each band's linked input
  is Vc_own,prev + a·(Vc_other − Vc_own,prev), with a running linearly from 0 to 1 (on) or 1 to 0 (off). At a = 1 it is
  the linked law above exactly; once a reaches 0 the channels run alone.
- **The vector path.** The lanes are bands, not channels, so the max enters each lane's attenuator law per channel.
  The design gives no cost estimate; the plan measures it.

## 8. Failure handling (decision 3)

- The effect checks the engine's status once per block, and per sample only through the NaN the engine already
  returns.
- On failure:
  - the rest of the block for that channel has its wet part silenced: its output is (1 − wet)·x. Not bypassed, that is
    zero; with Bypass fully on it is the dry input exactly, whatever the engine does; during the bypass crossfade the
    dry part continues (operator, 2026-12-17). The failure is flagged, counted and restored in every case;
  - the `SolveStatus` is copied into a sticky flag;
  - the failure counter is incremented.
- At the next block the channel's engine is restored from a rest state computed at `prepare`: a copy, with no solve
  and no allocation.
- Linked mode resets both channels together.
- The flag's `SolveStatus.sampleIndex` counts from that channel's last restore (or `prepare`).
- A block whose channel count differs from the prepared one is a precondition failure: nothing runs, the block is
  written as silence, and the status records it (a sticky flag, cleared with the failure flag, and a counter).
- Tests force failures, through a test-only options hook as the engine's cap tests already do, and check:
  - silence;
  - the flag and the counter;
  - recovery at the next block;
  - that no NaN ever reaches an output.

## 9. Presets (§7.3, record §5a)

| Preset | Bands | Class | Notes |
|---|---|---|---|
| Original encoder | 1 2 3 4 | hardware-reference baseline | Every advanced control at reference. |
| Studio trick (estimated) | 3 4 | Estimated | **The default.** Every advanced control at reference. |
| Presence (estimated) | 3 | Estimated, non-reference | |
| Air (estimated) | 4 | Estimated, non-reference | |

- Every preset sets every parameter except Bypass, so a recall is one atomic configuration.
  - **Operator decision, 2026-12-18:** presets leave Bypass alone. The plugin's Bypass is the DAW's bypass, so a
    preset must never switch it. The rule lives in `presetSetsParameter` (`a-type-encoder-presets.h`), which the
    effect's `applyPreset`, the plugin's programs and the CLI's `--preset` all follow.
- The labels carry their class, so the hardware-reference preset and the others stay visibly apart.

## 10. The `atype` CLI (§8.2)

- **Command.**
  `atype encode in.wav out.wav [--preset original|studio-trick|presence|air] [--bands 3,4] [--input-gain dB]`
  `[--output-gain dB] [--reference dBFS] [--amount pct] [--band-gain n=dB] [--timing x] [--link] [--engine-path`
  `automatic|scalar] [--metadata out.json]`.
- **Formats.** Mono and stereo WAV, in and out: 16-, 24- and 32-bit integer and 32-bit float PCM. Output keeps the
  input's format unless `--format` says otherwise.
- **Engine.** It drives the same effect class as the plugin (§8.2), in blocks of 512.
- **Metadata** (JSON):
  - the configuration and the reference status;
  - the rate, path and ceiling, and the real-time warning;
  - failure and reset counts, and rescues;
  - the build's provenance stamps.
- **Errors.** Descriptive messages for unsupported rates, formats, channel counts (more than 2) and bad flags, with
  exit codes.

## 11. Review points (decided 2026-12-17: the recommendation on each)

- **R1 — engine location.** Keep the real-time engine in `core/labs/` and include it from the effect, or promote it to
  `core/primitives/a-type-encoder/`, with the exact lab staying in labs as its reference (constitution XI staging).
  *Decided: promote; the move only renames include paths.*
- **R2 — parameter ranges** (§4.1). *Decided: the table above.*
- **R3 — output mapping** (§5). Map pin 4 back with the same factor (the card's own gain shows), or
  normalise the output so that a Dolby-Level tone through the all-off card returns at the Reference level. *Decided: the same factor.*
- **R4 — warning margin** (§5). *Decided: 6 dB below the pinned ceiling.*
- **R5 — stereo cost** (§5). Warn against the per-channel ceiling and document the stereo cost, or pin and warn
  against stereo ceilings measured with two channels. *Decided: the per-channel ceiling, with the stereo cost documented.*
  *Amended by the operator, 2026-12-17: stereo ceilings are pinned as well, and the effect warns against the row for
  its channel count (§5).*
- **R6 — off bands keep running** (§6). Their compressors run, so band switches are click-free and the off rule holds.
  This costs the studio trick as much as stock. The alternative halves the studio trick's cost but needs each band
  switched on to start from rest, with a fade-in. *Decided: off bands keep running.*
- **R7 — stereo link solve** (§7). A one-sample lag, or a coupled two-channel solve. *Decided: the one-sample lag.*

## 12. Verification

- **Engine bit-identity.** At every reference position, with link off and gains held, the effect's output equals the
  `RealtimeEncoder`'s pin 4 under the §5 mapping, within float conversion. Each rate and path is tested on a C3 ramp,
  noise and a C6 step.
- **C1–C6 through the effect.** Engine mode of the scoring runner at the effect boundary, on the studio trick and
  stock at their reference positions: verdicts equal to the lab's. The run takes about 63 s.
  - The effect does not run at 320 kHz, so the C6 set at 64 samples per cycle is compared at 1 kHz only through the
    effect; the 5 kHz cells at 320 kHz are covered by the engine's own scoring run (operator, 2026-12-17).
- **New tables.** The 88.2 and 176.4 kHz filter fit check, and a spot score at each.
- **All 16 combinations.** Each one's summing table is checked against the TypeScript block model at those rates, and
  each runs, with its class reported.
- **Real-time safety.** No allocation on any path, including through transitions, failure and reset, for every rate and
  for mono and stereo (as engine Task 8).
- **Block-size independence** (`validation-method.md`): block sizes 1, 32, 512 and 4096 give identical output.
- **Cost.** The effect's overhead over the bare engine is measured; the spot target is under 5% of the engine's mean.
  The ceilings are re-pinned, with 88.2 and 176.4 kHz added.
- **CLI.** Round trips in every format, metadata contents, the error paths, and equality between CLI output and the
  effect's output.
- **Plugin.** The target builds on this Linux machine (VST3 and CLAP; AU is macOS-only). A host-free load test runs
  through the existing plugin tests, if there are any.

## 13. Outcome (2026-12-18)

**Built** (plan `docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md`, Tasks 0–10; the user's view is
`core/effects/a-type-encoder/README.md`):
- **The engine** was promoted to `core/primitives/a-type-encoder/` (R1).
- **New tables:** filter and summing tables at 88.2 and 176.4 kHz, and summing tables for all 16 band combinations
  under the band-off rule.
- **`acfx::ATypeEncoderEffect`** (`core/effects/a-type-encoder/`), with:
  - the §4.1 table and the reference indicator;
  - the §5 mapping and the real-time warning;
  - atomic configuration with 20 ms ramps and crossfades;
  - the linked law with its one-sample lag;
  - §8 failure handling;
  - the four presets.
- **The ceilings table** `a-type-encoder-ceilings.h`: two builds, 7 rates, both paths, mono and stereo, unlinked and
  linked. It comes with its writer, its pin test and the compile-time build identity.
- **The `atype` CLI** (`adapters/cli/`, dr_wav), with its own tests.
- **The plugin** "acfx A-Type Encoder" (`adapters/plugin/`, VST3 and CLAP built on Linux), with its own tests in
  `tests/adapters/plugin/` (desktop build, local only). It adds:
  - session state;
  - the presets as programs;
  - the host's bypass mapped to the effect's Bypass;
  - typed text read in each parameter's units;
  - no checkout path in its binaries.

**Operator decisions, 2026-12-17:**
- §2's scope and decisions 1–7.
- The recommendation on R1–R7.
- Reference positions are snapped within 1e-5 of the range.
- Stereo link is ignored in mono.
- The link crossfades over 20 ms.
- Failure silences only the wet part.
- The C6 set at 64 samples per cycle runs at 1 kHz only through the effect.
- The plan's no-click bound.
- The ceiling search confirms each failing level before counting it (2 of 3).
- Stereo ceilings are pinned (amending R5) and measured both ways, per sample alternating, unlinked and linked.
- Two rows were re-measured: x86_64 scalar mono 44.1 kHz and x86_64_v3 AVX2 stereo-linked 44.1 kHz.
- Build identity is detected and used.

**Operator decisions, 2026-12-18:**
- Only `-O3 -ffp-contract=fast` is the measured build (I-B).
- No `--bypass` in `atype`.
- An engine failure makes `atype` exit non-zero (6, with the output kept).
- `THIRD-PARTY-LICENSES.md` lists every dependency.
- The linked rows are measured on differing levels too (M-g), but x86_64_v3 192 kHz differing-level is not measured.
- JUCE 8's AGPL-3.0: proceed and record it. The plugin binaries carry AGPL-3.0 terms.
- acfx is GPL-3.0-or-later.
- The firmware targets' licence issues (libDaisy ST files, Teensy) are recorded as open issues for the firmware
  work in `THIRD-PARTY-LICENSES.md`, and are not pursued here.
- At a refused sample rate the plugin outputs silence.
- The presets are exposed as the plugin's programs.
- The plugin saves and restores its state.
- The plugin tests run locally only, not in CI.
- Presets leave Bypass alone (§9).
- The 3 test failures exposed by the test-name fix are investigated after this plan.

**Measured** (AMD Ryzen 3 3100):
- C1–C6 through the effect: every verdict equals the lab's (`docs/a-type-encoder/research/data/effect-scores.txt`).
- Bit-identity with the bare engine holds at every rate and path. Block-size independence holds. No allocation, no
  NaN.
- The ceilings and statuses at the defaults are in §5.
- The effect's overhead over the bare engine at 48 kHz, x86_64 (2026-12-18, under machine load 9.6, so indicative;
  `docs/a-type-encoder/research/data/effect-cost.txt`):

| Path | Blocks of 32 | Blocks of 512 | Stereo / mono worst 32-sample block |
|---|---|---|---|
| AVX2 | +0.21 % | +6.84 % | 1.81× |
| Scalar | +0.72 % | +0.65 % | 0.89× |

  The +6.84 % is over the 5 % target. It is reported, not a stop (plan Task 7), and was taken under load.

**Open items:**
- **Three newly running tests fail**, in other effects. The operator wants them investigated after this plan:
  - compressor sidechain high-pass, ctest 106 and 107 (`compressor-sidechain-test.cpp`:259, :277, :306);
  - saturation presets, ctest 743 (`program-dependent-saturation-presets-test.cpp`:229).
- **Non-monotonic ceiling rows** (§5, \*). They are pinned as the search found them, and their treatment is the
  operator's call.
- **CLAP bypass.** clap-juce-extensions never marks a parameter `CLAP_PARAM_IS_BYPASS`, so CLAP hosts show their own
  bypass as well. VST3 maps correctly. JUCE's AU wrapper maps it in the same way as VST3, but AU is not built or
  tested here (macOS only). No upstream work is planned.
- **M9.** `atype` writes integer WAV with the plain PCM header, not WAVE_FORMAT_EXTENSIBLE, because dr_wav 0.14.6's
  writer refuses it.
- **Milestone 3:** the dedicated UI, metering and the editor selection point (record §7, through `/frontend-design`).
- **Known Linux failures from before this work:**
  - ctest 335, "templated float default reproduces the pre-template golden bit-exactly";
  - ctest 459, "AR2+AR3: overflow and underflow in sequence";
  - ctest 499, "FR-046a/FR-046b: one full arrival-to-reply pass allocates nothing across all five named stages".
- **High rates are not real time on this machine.** 176.4 and 192 kHz, and the scalar path from 64 kHz up, warn at
  the defaults (§5).
- **Unmeasured platforms.** Apple Silicon (arm64 macOS), Intel macOS, Windows, and any build without the measured
  flags read "unmeasured" (§5).

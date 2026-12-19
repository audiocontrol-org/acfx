# A-Type Encoder Level Match Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a switchable Level match. With NR out, the dry signal plays at the encoded signal's K-weighted
short-term loudness. The encoded sound is never touched.

**Architecture:**
- **Two core primitives:** a BS.1770 K-weighting filter, and a short-term loudness meter built as a 100 ms-hop
  ring of 30 hops (3 s).
- **A pure level-match tracker** turns the two loudnesses into a slewed, gated, clamped gain.
- **The effect** feeds the tracker with the dry input and the encoded signal on every sample, and multiplies the
  dry term of its bypass crossfade by the tracker's gain.
- **A new discrete parameter**, `Level match`, is appended to the table. The meter feed carries the gain to a new
  panel toggle and readout.

**Tech Stack:** C++20, header-only core, doctest, JUCE 8 (plugin panel only), CMake presets `test` and `desktop`.

**Spec:** `docs/superpowers/specs/2026-12-19-a-type-encoder-level-match-design.md` (operator-approved
2026-12-19).

## Global Constraints

- **Choice A.** Only the dry (NR-out) term is scaled. With NR fully in (wet = 1), the output is bit-identical with
  Level match on or off.
- **Level match off.** The applied factor is exactly 1.0, and the effect then evaluates its existing expressions
  unchanged (branch on the factor being exactly 1.0, do not multiply by 1.0 inside a contracted expression). The
  output is bit-identical to before this plan.
- **Measure:**
  - BS.1770 K-weighting (pre-filter shelf, then RLB high-pass), with coefficients derived for the prepared rate at
    every rate in `ATypeEncoderEffect::kSupportedRatesHz` (44.1, 48, 64, 88.2, 96, 176.4, 192 kHz).
  - Loudness = −0.691 + 10·log10(Σ over channels of the channel's mean square), with a channel weight of 1.0.
  - Short-term window: 3 s, updated every 100 ms of samples.
- **Signals measured:** dry = the input sample x. Encoded = `processed = (t.pin4 / k) * gOut`, the wet path at the
  effect output including Output gain. Both are measured on every sample whenever process runs, NR in or out.
  The encoded signal is not measured for a channel while it is failed this block.
- **Target:** L_wet − L_dry in dB, clamped to ±12 dB.
- **Gate:** while either short-term loudness is below −70 LUFS, the target holds its last value.
- **Motion:**
  - While wet < 1, or while the wet ramp is running, g moves toward the target by at most 1 dB/s.
  - While wet == 1 and not ramping, g follows the target by a one-pole with τ = 20 ms (controller ruling R7;
    first written as 50 ms).
  - g is computed per sample, so it is independent of block size.
- **Start and reset:** `prepare` clears the filters and the history, and sets g to 0 dB. `reset()` keeps g, the
  history and the filter state.
- **Switch:** the applied factor ramps from 1 to 10^(g/20) and back over the effect's 20 ms (`kTransitionSeconds`).
  Off settles at exactly 1.0. Measurement runs while off.
- **Parameter:** `Level match`, discrete off/on, default on (1), appended after `Detector timing` as
  `kATypeLevelMatch`. It has no reference position, so `hasReferencePosition` is false and it does not enter the
  reference status. `presetSetsParameter` is false for it, as for Bypass.
- **Meter feed:** `MeterFrame` gains `float levelMatchDb` (the applied gain in dB: 0 while the factor is 1) and
  `bool levelMatchOn`.
- **Real-time:** no allocation or locks in `process()`. All storage is fixed-size (`std::array`) and sized for
  192 kHz.
- **Core knows nothing of JUCE.** Files stay within ~300–500 lines.
- **No fallbacks or mock data outside tests:** throw descriptive errors.
- **Project rules:**
  - Commit and push early (pre-authorised). No git hooks, never `--no-verify`.
  - No AI attribution in commit messages. Never write memory files.
  - No `#` inside a Bash heredoc or multi-line quoted argument: write the message to a file and use
    `git commit -F`. No `sed` writes.
  - All UI/UX through the `/frontend-design` skill.
  - Never cut scope: present and ask.
  - Don't call anything "production-ready".
- **Known pre-existing failures on the macOS machine:**
  - the two "WARM off ... bit for bit" core cases;
  - `plugin_modules_hold_no_checkout_path`;
  - the `atype cli` test that writes a non-UTF-8 file name.

## Review Focus

1. **Rapid NR toggling** (host automation flipping Bypass faster than the 20 ms crossfade): the output stays
   continuous and g never jumps. Task 3 adds a test.
2. **A failed channel while NR is out:** the output is (1 − wet)·g·x, with no NaN, and the tracker isn't poisoned
   by the silenced encoded signal. Task 3 adds a test.
3. **Mono:** one channel's loudness with no doubling, and the convergence still within 0.5 dB. Task 3 adds a test.
4. **DC or sub-sonic input,** or one stereo channel silent: K-weighting removes DC, so a DC-only input sits below
   the gate and g holds. Tasks 1 and 3 add tests.
5. **An old session or preset recall:** Level match restores at its default (on), and presets leave it alone.
   Tasks 3 and 4 add tests.

---

### Task 1: K-weighting filter and short-term loudness meter (core primitives)

**Files:**
- Create: `core/primitives/metering/k-weighting.h`
- Create: `core/primitives/metering/short-term-loudness.h`
- Test: `tests/core/metering-k-weighting-test.cpp` and `tests/core/metering-short-term-loudness-test.cpp`, added
  to `acfx_core_tests` the same way `metering-frame-ring-test.cpp` is.

**Interfaces:**
- Produces:
  - `namespace acfx::metering`:
    - `struct Biquad { double b0, b1, b2, a1, a2; }`
    - `struct KWeightingCoefficients { Biquad shelf; Biquad highPass; }`
  - `KWeightingCoefficients kWeightingFor(double sampleRate)`: throws `std::invalid_argument` for a rate ≤ 0.
  - `class KWeighting { void prepare(double sampleRate); void reset() noexcept; double process(double x) noexcept; }`:
    one channel, transposed direct form II.
  - `template <int MaxChannels> class ShortTermLoudness`:
    - `void prepare(double sampleRate, int channels)`: throws for channels outside 1..MaxChannels.
    - `void reset() noexcept`
    - `void push(int channel, double x) noexcept`: K-weights the sample and adds its square.
    - `void endSample() noexcept`: advances the hop counter after every channel of one sample.
    - `bool hasReading() const noexcept`: true once at least one full hop is in the window.
    - `double lufs() const noexcept`: −0.691 + 10·log10(Σ channel mean squares over the filled hops), or
      −infinity when the sum is 0.
    - `bool hopEnded() const noexcept`: true right after the sample that completed a hop.
  - Hop = `lround(0.1 * sampleRate)` samples. The window is a ring of 30 hop sums (`std::array<double, 30>` per
    channel). Until 30 hops are filled, the mean is over the filled hops.

- [ ] **Step 1: Write the failing tests**
  - `"K-weighting: the 48 kHz coefficients match BS.1770"`: shelf b0 1.53512485958697, b1 −2.69169618940638,
    b2 1.19839281085285, a1 −1.69065929318241, a2 0.73248077421585; high-pass b 1, −2, 1, a1 −1.99004745483398,
    a2 0.99007225036621; each within 1e-6.
  - `"K-weighting: the response at every supported rate matches 48 kHz within 0.1 dB"` at 100 Hz, 1 kHz and
    10 kHz, for rates {44100, 64000, 88200, 96000, 176400, 192000}. Measure the magnitude from the coefficients
    with a helper in the test.
  - `"K-weighting: DC is removed"`: a constant 0.5 input has |output| < 1e-6 after 2 s at 48 kHz.
  - `"short-term loudness: a 997 Hz sine at peak 0.1 in one channel reads -23.0 LUFS"`: 4 s at 48 kHz, mono, reads
    −23.01 ± 0.05.
  - `"short-term loudness: the same sine in both channels reads 3 dB louder"`: −20.0 ± 0.05.
  - `"short-term loudness: the reading covers the last 3 s only"`: 4 s of the sine, then 3.1 s of silence, then
    `lufs()` is −infinity.
  - `"short-term loudness: hop boundaries do not depend on how samples are grouped"`: two meters fed the same
    samples, one in blocks of 7 and one in blocks of 512, give an identical `lufs()` after every sample's
    `endSample()`.
  - `"short-term loudness: prepare rejects 0 and 3 channels"`, with MaxChannels 2.
- [ ] **Step 2: Run to verify they fail.** Run: `cmake --build build/test -j8 --target acfx_core_tests && build/test/tests/acfx_core_tests -tc="*K-weighting*,*short-term loudness*"`
  Expected: FAIL (headers missing).
- [ ] **Step 3: Implement both headers.** Derive the coefficients by the bilinear transform from the BS.1770
  analogue parameters: shelf f0 = 1681.974450955533 Hz, G = 3.999843853973347 dB, Q = 0.7071752369554196;
  high-pass f0 = 38.13547087602444 Hz, Q = 0.5003270373238773 (the libebur128 derivation). Give each header a
  header comment in the repo's style (what it models, what it omits).
- [ ] **Step 4: Run to verify they pass.** Same command. Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: `core: K-weighting and short-term loudness for metering`.

### Task 2: The level-match tracker

**Files:**
- Create: `core/effects/a-type-encoder/a-type-encoder-level-match.h`
- Test: `tests/core/a-type-encoder-level-match-test.cpp`, added to the A-type core test executable.

**Interfaces:**
- Consumes: `ShortTermLoudness<2>` from Task 1.
- Produces: `namespace acfx::a_type_encoder_effect`:
  - `class LevelMatch`:
    - `void prepare(double sampleRate, int channels)`: clears everything; g = 0 dB.
    - `void reset() noexcept`: keeps everything (spec §4 "reset() keeps g").
    - `void measure(int channel, double dry, double wet) noexcept`
    - `void measureDryOnly(int channel, double dry) noexcept`: for a failed channel this block; the encoded
      signal is not measured.
    - `void endSample(bool dryAudible) noexcept`: advances both meters. When a hop ends and both readings are at
      or above −70 LUFS, the target becomes clamp(L_wet − L_dry, −12, 12). Then g moves by 1 dB/s
      (`dryAudible`) or by the 20 ms one-pole (`!dryAudible`; R7).
    - `double gainDb() const noexcept`
    - `double gainLinear() const noexcept`: 10^(g/20), computed in `endSample`, one exp per sample.
    - `double targetDb() const noexcept`
  - Constants: `kLevelMatchLimitDb` = 12, `kLevelMatchGateLufs` = −70, `kLevelMatchSlewDbPerSecond` = 1,
    `kLevelMatchFollowSeconds` = 0.05.

- [ ] **Step 1: Write the failing tests** (48 kHz, synthetic sines: a dry sine and a wet sine at a chosen dB
  above it).
  - `"level match: the target is the loudness gap"`: wet 6 dB above dry; after 4 s the target is 6.0 ± 0.05.
  - `"level match: dry not audible follows within 100 ms"`: `endSample(false)` throughout; 100 ms after the
    target first reaches 6 dB, g is within 0.1 dB of it.
  - `"level match: dry audible moves at most 1 dB per second"`: `endSample(true)`; after the target is 6 dB,
    g rises by ≤ 1/48000 dB per sample (checked on every sample) and reaches 6 within 6.1 s.
  - `"level match: the gap is clamped to 12 dB"`: wet 18 dB above dry gives a target of 12.0; wet 18 dB below
    gives −12.0.
  - `"level match: silence holds the target"`: reach 6 dB, then 5 s of silence on both; the target and g stay
    6 dB (± 0.05).
  - `"level match: DC only holds the target"`: after reaching 6 dB, a DC input on both signals leaves the target
    at 6 dB.
  - `"level match: reset keeps g, prepare clears it"`
  - `"level match: a failed channel's dry-only samples do not move the target toward the dry level"`: stereo;
    channel 1 dry-only for one hop; the target stays within 0.5 dB of the two-channel gap.
- [ ] **Step 2: Run to verify they fail.** Run: `cmake --build build/test -j8 && ctest --test-dir build/test -R "level match"`
  Expected: FAIL.
- [ ] **Step 3: Implement `LevelMatch`.** Use one `ShortTermLoudness<2>` for dry and one for wet. In
  `measureDryOnly`, push 0 to the wet meter and skip that channel's dry push for the same sample, so the two
  sums stay comparable.
- [ ] **Step 4: Run to verify they pass.** Expected: PASS.
- [ ] **Step 5: Commit and push.** Message: `core: the A-type level-match tracker`.

### Task 3: The Level match parameter in the effect, and the meter feed

**Files:**
- Modify: `core/effects/a-type-encoder/a-type-encoder-parameters.h`: add `kATypeLevelMatch` after `kATypeTiming`,
  a row `"Level match"`, discrete, off/on, default 1, and a `kATypeReferencePositions` entry (1.0).
  `hasReferencePosition` excludes it.
- Modify: `core/effects/a-type-encoder/a-type-encoder-configuration.h`: `bool levelMatch`, set from
  `v[kATypeLevelMatch] >= 0.5f`. The reference-positions check ignores it.
- Modify: `core/effects/a-type-encoder/a-type-encoder-presets.h`: `presetSetsParameter(p)` is false for
  `kATypeBypass` and `kATypeLevelMatch`.
- Modify: `core/effects/a-type-encoder/a-type-encoder-effect.h`:
  - a `LevelMatch levelMatch_` and a `LinearRamp match_` (0 or 1);
  - prepare and reset per Global Constraints;
  - per sample, `measure` or `measureDryOnly` for each channel, then `endSample(wet < 1.0 || wet_.ramping())`;
  - the dry term becomes (1 − wet)·f·x and the wet == 0 term f·x, where f = 1 + m·(gainLinear − 1) and m comes
    from `match_`;
  - when f == 1.0 exactly, the existing expressions run unchanged;
  - `dryOnly` takes f the same way.
  - The header is about 464 lines. Keep it within ~500 by moving a coherent piece out to a new header, for
    example the ceiling and status helpers into `a-type-encoder-effect-status.h`.
- Modify: `core/effects/a-type-encoder/a-type-encoder-meters.h`: `MeterFrame` gets `float levelMatchDb` and
  `bool levelMatchOn`. The effect sets them at block end; `levelMatchDb` = 20·log10(f) at the last sample.
- Modify: `core/effects/a-type-encoder/README.md`:
  - a "Level match" section: the measure, the window, the gate, the motion, the clamp, the switch, reset and
    prepare, the values;
  - the parameter table row;
  - the Status bits and Metering additions;
  - a Known limits note on the CLAP host bypass (spec §3);
  - a note that the real-time ceilings were measured before Level match.
- Modify: the CLI only if its tests or metadata enumerate parameters (no new flag; spec §3). Update the metadata
  test's expected configuration if it lists every parameter.
- Test: `tests/core/a-type-encoder-effect-level-match-test.cpp`, added to the A-type core tests.

**Interfaces:**
- Consumes: `LevelMatch` (Task 2).
- Produces:
  - `kATypeLevelMatch`, `Configuration::levelMatch`, `MeterFrame::levelMatchDb` and `MeterFrame::levelMatchOn`;
  - `double ATypeEncoderEffect::levelMatchDb() const noexcept`, the applied gain in dB, for tests and the CLI's
    metadata.

- [ ] **Step 1: Write the failing tests** (stereo, 48 kHz, unless named). The input is a quiet program: a 1 kHz
  sine at −40 dBFS AES17 for 5 s, then a 7 kHz sine at −30 dBFS AES17 for 5 s.
  - `"level match: NR in, output identical with Level match on and off"`: bit for bit.
  - `"level match: NR out, Level match off, output equals the input bit for bit"`
  - `"level match: NR out, the output's loudness is within 0.5 dB of NR in"`: for each section, run NR in for
    its first 4 s, then switch Bypass on. Measure the output with Task 1's meter over the 3 s after the
    crossfade, and compare it to a separate NR-in run's output over the same 3 s. Each section gets its own run,
    so the switch comes after 4 s of that section's material.
  - `"level match: mono converges as stereo does"`: the same within-0.5 dB check, mono.
  - `"level match: the output is independent of block size"`: blocks of 1, 7, 64 and 512 give a bit-identical
    output with NR out after 4 s NR in.
  - `"level match: rapid NR toggling never jumps"`: Bypass toggled every 5 ms for 1 s on a steady sine. The
    sample-to-sample output change never exceeds the largest change of a run with Level match off, plus a 1e-6
    margin.
  - `"level match: switching it off with NR out ramps to exactly unity in 20 ms"`: after 20 ms plus one block,
    the output equals the input bit for bit.
  - `"level match: switching it on starts from the measured gap"`: off for 6 s with NR in, then on with NR out.
    Within 25 ms the applied gain is within 0.1 dB of `targetDb()`.
  - `"level match: a failed channel with NR out outputs (1 - wet)*f*x and no NaN"`: force a failure the way the
    meters test does.
  - `"level match: reset keeps the applied gain"`
  - `"level match: presets leave Level match alone"`: `applyPreset` with Level match off leaves it off.
    `matchesPreset` ignores it.
  - `"level match: the reference status ignores Level match"`: defaults with Level match off are still at
    reference.
  - `"level match: the meter frame carries levelMatchDb and levelMatchOn"`
  - `"level match: process allocates nothing"`: the existing allocation guard, NR out, Level match on.
- [ ] **Step 2: Run to verify they fail.** Run the A-type core test executable filtered to `*level match*`.
  Expected: FAIL.
- [ ] **Step 3: Implement** per Files and Global Constraints.
- [ ] **Step 4: Run to verify they pass,** then the whole A-type core test executable and `ctest --test-dir
  build/test`. Expected: only the known failures. Every other existing effect, preset, parameter and meters test
  passes. Update tests that pin the parameter count or table only where the new row is the reason, and name each
  in the report.
- [ ] **Step 5: Commit and push.** Message: `core: Level match in the A-type effect (dry side follows the encoded
  loudness)`.

### Task 4: The plugin, the panel toggle and the readout

**Files:**
- Modify: the plugin parameter-ID pin test (`tests/adapters/plugin/a-type-encoder-plugin-host-parameters-test.cpp`
  or wherever the IDs are pinned): add `"Level match"`.
- Modify: `adapters/plugin/a-type-encoder/` `PanelParameters`, so it validates the new row; the face or a new
  component; the look-and-feel painter.
- Modify: `docs/a-type-encoder/panel-visual-design.md`: placement, look, states, accessibility, Tab order, through
  `/frontend-design`.
- Modify: `adapters/plugin/a-type-encoder/meter-display.h/.cpp`: `MeterReading` carries the newest frame's
  `levelMatchDb` and `levelMatchOn`.
- Test: `tests/adapters/plugin/a-type-encoder-plugin-editor-test.cpp` (or the interaction test),
  `a-type-encoder-panel-logic-test.cpp`, `a-type-encoder-plugin-state-test.cpp`.

**Interfaces:**
- Consumes: `kATypeLevelMatch`, `MeterFrame::levelMatchDb` and `MeterFrame::levelMatchOn` (Task 3).

- [ ] **Step 1: Invoke `/frontend-design`.** Design the Level match toggle and the readout:
  - near NR in-out;
  - the panel's existing switch style;
  - the readout format "match +3.1 dB", one decimal, signed, dim while NR is in and bright while NR is out;
  - "match off" when off.

  Record it in the visual design doc. The panel's size changes only if the design needs it.
- [ ] **Step 2: Write the failing tests.**
  - `"plugin: Level match is a host parameter, default on"`
  - `"plugin: an old session without Level match restores it on"`: a state blob saved without the parameter.
  - `"plugin: a program change leaves Level match alone"`
  - `"panel: the Level match toggle follows the parameter and reports it to accessibility"`
  - `"panel: the readout shows the feed's gain"`: "match +3.1 dB" from a frame with 3.14; "match off" when
    `levelMatchOn` is false.
  - `"panel: the toggle and readout are in the Tab order right after NR in-out"`, as the design doc places them.
  - `combineFrames` keeps the newest frame's `levelMatchDb` and `levelMatchOn`.
- [ ] **Step 3: Run to verify they fail.** Run: `cmake --build build/desktop -j8` and the A-type plugin test
  binary. Expected: FAIL.
- [ ] **Step 4: Implement,** following the existing rules: editor state only via
  `editorProperty`/`setEditorProperty` and never from parameter callbacks; behaviour separate from painting;
  painting through the look-and-feel.
- [ ] **Step 5: Run to verify they pass,** then `ctest --test-dir build/desktop -E NOT_BUILT`. Expected: only the
  known failures. Regenerate the panel snapshots and look at them.
- [ ] **Step 6: Commit and push.** Message: `plugin: the A-type Level match toggle and readout`.

### Task 5: Prove the encoded output is unchanged, install, and hand over

**Files:**
- Modify: `docs/a-type-encoder/handoff-2026-12-18.md`: a Level match line under the plugin, and the CLAP limit.

- [ ] **Step 1: Run the same-machine comparison.** Build the `atype` CLI (preset `cli`) at the commit before
  Task 1 and at HEAD, each in a throwaway worktree under the session scratchpad, with `CPM_SOURCE_CACHE` set to
  the repo's `external/.cpm-cache`. Run identical inputs through both: a generated stereo 48 kHz float signal
  with silence, tones from −60 to −3 dB, noise, a near-full-scale burst and a sweep, plus the JUCE example
  `guitar_amp.wav`. Cover the default settings, `--input-gain 12 --output-gain -6`, `--amount 50 --timing 2`,
  `--bands 1,3 --band-gain 2=-3`, `--link` and `--engine-path scalar`, each with `--format float32`.
  Expected: every output is byte-identical (the CLI always runs NR in). Remove the worktrees afterwards.
- [ ] **Step 2: Build, install and sign.** Build the AU, VST3 and CLAP targets. Replace only the three
  `acfx A-Type Encoder` bundles in `~/Library/Audio/Plug-Ins/{Components,VST3,CLAP}`, re-sign each with
  `codesign --force --deep -s -`, and check `codesign --verify --deep --strict`.
- [ ] **Step 3: Update the handoff doc,** then commit and push. Message: `docs: Level match in the A-type
  handoff`.
- [ ] **Step 4: Report the operator checklist:**
  - NR in-out A/B on quiet and loud material sounds level-matched;
  - the readout moves slowly while NR is out and is ready on switching;
  - Level match off gives the plain dry signal;
  - the DAW's bypass in AU and VST3 is matched;
  - the CLAP host bypass is not.

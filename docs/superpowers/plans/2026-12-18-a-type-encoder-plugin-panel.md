# A-Type Encoder plugin panel Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Give the "acfx A-Type Encoder" plugin its own panel, drawn in code with JUCE, with lit band buttons, meters, status, a preset selector and a panel-only gain link, fed by a cheap real-time-safe metering feed from the effect.

**Architecture:** The effect writes one small meter frame per block into a lock-free single-producer/single-consumer ring in core (no JUCE). The plugin factory gains an editor selection point, so the A-Type plugin opens its own editor while the SVF and Modulated Delay plugins keep the harmonic readout. The editor's logic (gain link, meter ballistics, preset matching) is plain functions with unit tests; painting goes through a `LookAndFeel` so a later image-based skin replaces painting only.

**Tech Stack:** C++20, JUCE 8, clap-juce-extensions, CMake presets (`test`, `desktop`), doctest.

**Spec:** `docs/superpowers/specs/2026-12-18-a-type-encoder-plugin-panel-design.md` (approved by the operator, 2026-12-18). Read it before any task.

## Global Constraints

- No new effect parameters; no DSP change beyond the metering feed and one read-only engine accessor (operator, 2026-12-18).
- Real-time safety: nothing in `process()` or `processBlock()` allocates, locks or waits.
- Metering must not change the effect's output: bit-identical with metering present.
- Meters kept cheap: per sample at most a running level sum and peak; band activity read once per block. No re-measurement of the pinned ceilings (operator, 2026-12-18).
- Core knows nothing of JUCE; adapters depend only inward.
- All visual and layout decisions go through `/frontend-design`, invoked before any drawing or layout code (constitution IV).
- No Dolby name, logo or double-D mark on the panel.
- The SVF and Modulated Delay plugins' behaviour is unchanged.
- Files within about 300–500 lines; strict typing, no unchecked casts.
- No fallbacks or mock data outside test code: missing data raises a descriptive error.
- Commit and push after each task (pre-authorised). No git hooks. No AI attribution in commits.
- Never put `#` inside a Bash heredoc or multi-line quoted argument; write commit messages with markdown to a file and use `git commit -F`. Never use `sed` to write files.
- dBFS RMS follows `a-type-encoder-calibration.h`: AES17, a full-scale sine is 0 dBFS RMS, so level = 10·log10(2·meanSquare).

## Commands

- Core tests: `cmake --preset test && cmake --build build/test -j8 --target acfx_a_type_encoder_tests && ./build/test/tests/acfx_a_type_encoder_tests`
- Plugin tests: `cmake --preset desktop -DACFX_BUILD_TESTS=ON && cmake --build build/desktop -j8 --target acfx_a_type_encoder_plugin_tests acfx_plugin_tests acfx_plugin_delay_tests && ./build/desktop/tests/acfx_a_type_encoder_plugin_tests`
- Plugins: `cmake --build build/desktop -j8 --target acfx_plugin_a_type_encoder_AU acfx_plugin_a_type_encoder_VST3 acfx_plugin_a_type_encoder_CLAP` (AU on macOS only)
- Run one doctest case: append `-tc="<case name>"`.

## Review Focus

- **Host opens the editor before `prepareToPlay`, or at an unsupported rate:** the panel shows the reason (from `prepareError()`), meters idle, no crash. Test in Task 7.
- **The editor is closed and reopened while audio runs, or never opened:** the ring fills, frames are dropped and counted, nothing blocks; a reopened editor starts from fresh frames. Test in Task 1 (full ring) and Task 7 (reopen).
- **Mono layout:** stereo-link control is disabled, meters read the one channel, the frame's second channel is never read. Test in Task 2 and Task 7.
- **Gain link at the ±24 dB rails and with typed values:** typing a value into a linked knob moves the other by the same delta, clamped, and the mismatch shows. Test in Task 5.
- **A preset chosen from the host's own program list (not the panel), and a state restore:** the panel's selector and its "modified" mark follow. Test in Task 7.

---

### Task 1: Lock-free meter frame ring (core)

**Files:**
- Create: `core/primitives/metering/frame-ring.h`
- Test: `tests/core/metering-frame-ring-test.cpp` (add to the core test target that holds generic primitive tests; find it in `tests/CMakeLists.txt`)

**Interfaces:**
- Produces: `template <typename Frame, std::size_t Capacity> class acfx::FrameRing` with
  - `bool push(const Frame& f) noexcept` — audio thread; false (and `dropped()` incremented) when full; never blocks.
  - `template <typename Fn> std::size_t drain(Fn&& fn) noexcept` — reader thread; calls `fn(const Frame&)` oldest first; returns the count.
  - `std::uint64_t dropped() const noexcept`.
  - `static_assert(std::is_trivially_copyable_v<Frame>)`; `Capacity` a power of two.

- [ ] **Step 1: Write the failing tests** — `TEST_CASE("frame ring: frames come out in order")` pushes 3 frames `{1},{2},{3}` and asserts `drain` yields 1,2,3 and returns 3; `"frame ring: a full ring drops and counts"` pushes `Capacity + 5` into a ring of 8 and asserts 8 drained, `dropped() == 5`, and the drained frames are the first 8 pushed; `"frame ring: drain on empty returns 0"`; `"frame ring: a writer and a reader on two threads lose nothing below capacity"` (writer pushes 100000 sequenced frames, reader drains concurrently, asserts sequence is strictly increasing and drained + dropped == 100000).
- [ ] **Step 2: Run, expect FAIL** (header missing).
- [ ] **Step 3: Implement** — two `std::atomic<std::size_t>` indices (acquire/release), a `std::array<Frame, Capacity>` buffer, no allocation.
- [ ] **Step 4: Run, expect PASS.**
- [ ] **Step 5: Commit and push** — `metering: a lock-free single-producer frame ring for meter frames`.

### Task 2: The effect's metering feed (core)

**Files:**
- Create: `core/effects/a-type-encoder/a-type-encoder-meters.h`
- Modify: `core/effects/a-type-encoder/a-type-encoder-effect.h` (process loop, new members; keep the file within ~500 lines: move the frame accumulation into the new header)
- Modify: `core/primitives/a-type-encoder/realtime-encoder.h` (one read-only accessor) and whatever compressor/gain-stage accessor it needs to reach `attenuatorFactor`
- Modify: `core/effects/a-type-encoder/README.md` (Known limits: ceilings read slightly optimistic with metering; a "Metering" section)
- Test: `tests/core/a-type-encoder-effect-meters-test.cpp` (add to `tests/a-type-encoder-tests.cmake`), and extend `tests/core/a-type-encoder-no-allocation-test.cpp`

**Interfaces:**
- Consumes: `acfx::FrameRing` (Task 1).
- Produces, in namespace `acfx::a_type_encoder_effect`:
  ```cpp
  struct MeterFrame {
      int samples;                    // samples this block covers
      float inputPeak;                // max |x| over channels, before Input gain
      double inputSumSquares;         // sum of x^2, louder channel, before Input gain
      float outputPeak;               // after Output gain (what the block writes)
      double outputSumSquares;
      double cardSumSquares;          // (x * inputGain)^2, louder channel: the ref-level meter's input
      std::array<float, 4> bandActivity; // 0..1 per band, max over channels; 0 for a band that is off
      bool reference;                 // EffectStatus::reference after the block
      RealtimeWarning warning;
      bool failed;
      bool channelMismatch;
  };
  inline constexpr std::size_t kMeterRingCapacity = 1024;
  using MeterRing = FrameRing<MeterFrame, kMeterRingCapacity>;
  ```
- On `ATypeEncoderEffect`:
  - `MeterRing& meterRing() noexcept` — the reader side (message thread drains).
  - `void requestClearFailure() noexcept` — any thread; the audio thread calls `clearFailure()` at the start of its next `process()`.
- On `RealtimeEncoder`: `double bandAttenuatorFactor(int band) const noexcept` — the band's attenuator factor at its running control voltage (`attenuatorFactor(controlVolts)`), in (0, 1]; quiet NaN for a band outside 1–4.

Band activity is the attenuator factor of the band's running control voltage: near 1 when the band passes quiet material at full enhancement, falling towards 0 as its compressor clamps. A band that is off reads 0. Document this mapping in the README's Metering section.

- [ ] **Step 1: Write the failing tests** in `a-type-encoder-effect-meters-test.cpp`:
  - `"meters: output is bit-identical with metering"`: process 1 s of a −30 dBFS 1 kHz sine at 48 kHz in two effects, one never drained and one drained after each block; assert every output sample equal. (That the metering itself changed no output is proven by the existing effect goldens still passing, Step 4.)
  - `"meters: one frame per block with the block's sample count"`: 10 blocks of 64 → 10 frames, each `samples == 64`.
  - `"meters: input and output levels"`: a full-scale-relative −20 dBFS RMS sine, Input 0 dB, Bypass on and settled → `10*log10(2*inputSumSquares/samples)` within 0.05 dB of −20, `inputPeak` within 1e-4 of 0.1414, output equal to input within 0.05 dB.
  - `"meters: card level follows Input gain"`: Input +6 dB → card level 6 dB above input level, within 0.05 dB.
  - `"meters: a quiet band reads high activity and a loud one low"`: Band 4 on alone, a 10 kHz sine at Reference −40 dB and at Reference +10 dB, 0.5 s each to settle → the quiet tone's band 4 activity is more than twice the loud tone's, and the quiet one is at least 0.5. Record both measured values in the README.
  - `"meters: a band that is off reads 0"`: default preset (bands 3, 4) → bands 1 and 2 read exactly 0.
  - `"meters: stereo takes the louder channel"`: left −20 dBFS, right −40 dBFS → input level −20 within 0.05 dB.
  - `"meters: mono fills one channel only"`: prepared mono, frames valid, no read of a second channel (runs clean under the sanitizer build if available).
  - `"meters: status bits match EffectStatus"`: at the Original-encoder preset after settling, `reference == true` and equals `status().reference`; after a forced solve failure (the existing `setEngineOptions` test hook), `failed == true`; after `requestClearFailure()` and one block, `failed == false`.
  - `"meters: a full ring drops without blocking"`: 2000 blocks, never drained → `meterRing().dropped() == 2000 - kMeterRingCapacity`, output unchanged.
  - In `a-type-encoder-no-allocation-test.cpp`: the existing no-allocation check of `process()` also covers a block whose frame is pushed into a full ring.
- [ ] **Step 2: Run the core tests, expect FAIL** (no `meterRing`).
- [ ] **Step 3: Implement** — accumulate peak and sum of squares per channel inside the existing per-sample loop (inputs before `gIn`, `x * gIn` for the card level, the written output); after `updateStatus()` read `bandAttenuatorFactor` once per channel per band, fill one `MeterFrame`, `push` it. Check `clearRequested_.exchange(false)` at the top of `process()`. The channel-mismatch early return also pushes a frame (levels 0, `channelMismatch = true`).
- [ ] **Step 4: Run the core tests, expect PASS** — the whole `acfx_a_type_encoder_tests` binary, not just the new file (the effect's existing goldens prove nothing else moved). Note the three known unrelated failures listed in `docs/a-type-encoder/handoff-2026-12-18.md` and confirm no new ones.
- [ ] **Step 5: Commit and push** — `a-type encoder: a per-block meter feed (levels, band activity, status) and a clear-failure request`.

### Task 3: Preset matching (core)

**Files:**
- Modify: `core/effects/a-type-encoder/a-type-encoder-presets.h`
- Test: `tests/core/a-type-encoder-effect-presets-test.cpp`

**Interfaces:**
- Produces: `bool a_type_encoder_effect::matchesPreset(const PlainValues& values, std::size_t preset) noexcept` — true when every parameter the preset sets (`presetSetsParameter`) equals the preset's value within the reference tolerance already used for reference positions (1e-5 of the parameter's range); Bypass is ignored. False for a preset index out of range.

- [ ] **Step 1: Write the failing tests** — `"presets: each preset matches its own values"` (all four); `"presets: Bypass does not affect a match"`; `"presets: moving one band gain by 0.1 dB breaks the match"`; `"presets: a value within the tolerance still matches"`; `"presets: an out-of-range index matches nothing"`.
- [ ] **Step 2: Run, expect FAIL.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS.**
- [ ] **Step 5: Commit and push** — `a-type encoder presets: matchesPreset, for the panel's "modified" mark`.

### Task 4: Editor selection point and editor state (plugin adapter)

**Files:**
- Modify: `cmake/acfx-effect-targets.cmake` (`acfx_add_effect_plugin` gains optional `EDITOR_TYPE` and `EDITOR_HEADER`; injected as `ACFX_EDITOR_TYPE` / `ACFX_EDITOR_HEADER`, defaulting to `acfx::plugin::PluginEditor` / `plugin-editor.h`; both added to the re-export exclusion list)
- Modify: `adapters/plugin/plugin-processor.h`, `adapters/plugin/plugin-processor.cpp`
- Modify: `adapters/plugin/plugin-state.h`, `adapters/plugin/plugin-state.cpp`
- Modify: `adapters/plugin/CMakeLists.txt` (the A-Type call passes `EDITOR_TYPE acfx::plugin::ATypeEncoderEditor`, `EDITOR_HEADER a-type-encoder/a-type-encoder-editor.h`, and the new sources; until Task 7 exists, point it at a minimal `ATypeEncoderEditor` that is an empty `juce::AudioProcessorEditor` of a fixed size, created in this task)
- Create: `adapters/plugin/a-type-encoder/a-type-encoder-editor.h`, `.cpp` (the minimal editor; Task 7 fills it)
- Modify: `tests/adapters/plugin/a-type-encoder-plugin-tests.cmake` (inject the editor definitions on the test target, as the effect's are)
- Test: `tests/adapters/plugin/a-type-encoder-plugin-editor-test.cpp`, `tests/adapters/plugin/a-type-encoder-plugin-state-test.cpp`, and a small case in `plugin-typed-text-test.cpp`'s binaries for the SVF and delay plugins

**Interfaces:**
- Produces on `PluginProcessor`:
  - `AppEffect& effectForEditor() noexcept` — message thread only; for the meter ring's reader and `requestClearFailure()`, both thread-safe by construction.
  - `juce::ValueTree& editorState() noexcept` — message thread; saved and restored with the session as a child `<EDITOR_STATE .../>` of `ACFX_PLUGIN_STATE`. Empty for plugins whose editor stores nothing. State version stays 1 (the reader already ignores children other than `PARAMETER`).
  - `createEditor()` returns `new ACFX_EDITOR_TYPE(*this)`.
- `readPluginState` / `writePluginState` gain a `juce::ValueTree& editorState` parameter.

- [ ] **Step 1: Write the failing tests** — `"A-type plugin opens its own editor"` (`dynamic_cast<ATypeEncoderEditor*>(processor.createEditor())` non-null); in the SVF and delay test binaries, `"opens the harmonic readout editor"` (`dynamic_cast<PluginEditor*>` non-null); `"editor state round-trips with the session"` (set `editorState().setProperty("gainLink", true)`, save, restore into a fresh processor, read true); `"a session saved before editor state loads with empty editor state"` (a version-1 blob with no `EDITOR_STATE` child restores, parameters intact, `editorState()` has no `gainLink`).
- [ ] **Step 2: Run the plugin tests, expect FAIL.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run all three plugin test binaries and `ctest --test-dir build/desktop -E NOT_BUILT`, expect PASS** (including `plugin_modules_hold_no_checkout_path`, which needs all three plugins' VST3 and CLAP built: see the handoff's command).
- [ ] **Step 5: Commit and push** — `plugin: an editor selection point (EDITOR_TYPE/EDITOR_HEADER) and saved editor state`.

### Task 5: Panel logic as plain functions (plugin adapter)

**Files:**
- Create: `adapters/plugin/a-type-encoder/gain-link.h`
- Create: `adapters/plugin/a-type-encoder/meter-display.h`, `meter-display.cpp`
- Test: `tests/adapters/plugin/a-type-encoder-panel-logic-test.cpp`

No JUCE in these files.

**Interfaces:**
- `gain-link.h`:
  ```cpp
  enum class GainLinkLeader { input, output };
  struct GainLinkResult { double inputDb; double outputDb; bool clamped; };
  // The leader moves to `leaderTargetDb` (clamped to its range); the follower moves by the opposite
  // of the leader's actual change, clamped to [-24, +24]; clamped is true when the follower hit a rail.
  GainLinkResult applyGainLink(double inputDb, double outputDb, GainLinkLeader leader, double leaderTargetDb) noexcept;
  inline constexpr double kGainLimitDb = 24.0;
  ```
- `meter-display.h`:
  ```cpp
  struct MeterReading { double inputDbfs; double outputDbfs; double inputPeakDbfs; double outputPeakDbfs;
                        double cardDbfs; std::array<double, 4> bandActivity; bool reference;
                        a_type_encoder_effect::RealtimeWarning warning; bool failed; bool channelMismatch;
                        int frames; };
  // Combines every drained frame since the last tick: peaks by max, levels by sum of squares over
  // total samples (AES17 dBFS RMS), band activity by max, status from the newest frame.
  // frames == 0 means nothing arrived (the reading's levels are -infinity).
  MeterReading combineFrames(span<const a_type_encoder_effect::MeterFrame> frames);
  class VuBallistics { public: double step(double levelDb, double dtSeconds) noexcept; double value() const noexcept; };
  // 300 ms integration: 99% of a step reached in 300 ms, an overshoot no greater than 1.5%.
  double refMeterReading(double cardDbfs, double referenceDbfs) noexcept;  // VU: 0 at the Reference level
  ```

- [ ] **Step 1: Write the failing tests** — gain link: `"link: input +3 moves output -3"`, `"link: output -2 moves input +2"`, `"link: follower clamps at +24 and reports it"` (input −20 → −23 with output at +22: output 24, clamped), `"link: leader clamps at its own rail and the follower moves only by the actual change"`, `"link: a typed jump of 10 dB moves the follower by -10"`. Meters: `"combine: peaks by max, levels by energy"` (two frames 64 samples each at −20 and −40 dBFS RMS → −22.97 ± 0.01), `"combine: no frames gives -inf levels and frames == 0"`, `"combine: status comes from the newest frame"`, `"vu: a step reaches 99% in 300 ms ± 10%"`, `"vu: overshoot stays within 1.5%"`, `"ref meter: card at the Reference level reads 0"`.
- [ ] **Step 2: Run, expect FAIL.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run, expect PASS.**
- [ ] **Step 5: Commit and push** — `plugin: the A-type panel's gain link and meter logic, as tested plain functions`.

### Task 6: Visual design through `/frontend-design` (operator checkpoint)

**Files:**
- Create: `docs/a-type-encoder/panel-visual-design.md`

- [ ] **Step 1: Invoke `/frontend-design`** with spec §1, §4, §5 and §6.4 (the original unit's description and the rough arrangement). It decides: palette, typography (a font JUCE can embed, with its licence), window size and whether it resizes, spacing, the lit square button (off, on, and activity glow states), knobs, the ref-level meter, the input/output meters, the status lamps and text, the preset selector and its "modified" mark, the gain-link toggle and its mismatch state, how the advanced section opens, mono's disabled stereo-link control, keyboard focus rings.
- [ ] **Step 2: Write `panel-visual-design.md`** — every decision above as concrete values (colours as hex, sizes in logical pixels, font names and sizes), and one wireframe of the main face and one of the advanced section.
- [ ] **Step 3: Commit and push** — `docs: A-type panel visual design (from /frontend-design)`.
- [ ] **Step 4: Stop and show the operator** the visual design. Continue to Task 7 only on their approval; fold their changes into the document first.

### Task 7: The panel (plugin adapter)

**Files:**
- Modify: `adapters/plugin/a-type-encoder/a-type-encoder-editor.h`, `.cpp` (layout, timer, bindings, status, preset selector, gain link)
- Create: `adapters/plugin/a-type-encoder/panel-look-and-feel.h`, `.cpp` (all painting, from `panel-visual-design.md`)
- Create: `adapters/plugin/a-type-encoder/lit-button.h`, `.cpp`; `level-meter.h`, `.cpp`; `ref-meter.h`, `.cpp` (behaviour only; painting delegated to the look-and-feel)
- Create: `adapters/plugin/a-type-encoder/advanced-section.h`, `.cpp`
- Modify: `adapters/plugin/CMakeLists.txt` (the new sources on the A-Type target only)
- Test: `tests/adapters/plugin/a-type-encoder-plugin-editor-test.cpp`

**Interfaces:**
- Consumes: Task 2 (`meterRing()`, `requestClearFailure()`), Task 3 (`matchesPreset`), Task 4 (`effectForEditor()`, `editorState()`, `prepareError()`), Task 5 (all of it), Task 6 (every visual value).
- Controls bind to `PluginParameters`' JUCE parameters through `juce::SliderParameterAttachment` / `juce::ButtonParameterAttachment` (begin/end gestures, typed values in the parameter's own text conversion). The gain link wraps the Input and Output attachments: on a linked drag or typed value, it calls `applyGainLink` and sets the follower inside its own begin/end gesture.
- A ~30 Hz `juce::Timer` drains `meterRing()` into a `std::array<MeterFrame, kMeterRingCapacity>` member (no allocation per tick), calls `combineFrames`, steps the VU and the level meters, sets each band button's glow from `bandActivity`, and refreshes status, the preset "modified" mark (from the parameters' plain values through `matchesPreset`) and `prepareError()`.
- Each control: `setTitle`, `setDescription`, value text, focusable; double-click resets to the parameter's default.
- The preset selector lists `getProgramName(i)` for every program and calls the processor's `setCurrentProgram` (so Bypass is left alone, as from the host's list).

- [ ] **Step 1: Write the failing tests** in `a-type-encoder-plugin-editor-test.cpp`:
  - `"every parameter has a bound control"`: walk the editor's children for attachments' parameter IDs; the set equals the effect's 15 parameter names.
  - `"band button toggles its band"`: simulate a click on Band 2's button → the `Band 2` parameter is on.
  - `"linked input drag moves output"`: gain link on, set the Input slider to +6 → Output parameter −6.
  - `"the panel shows the refusal at an unsupported rate"`: `prepareToPlay(32000, 64)`, open the editor, run one timer tick → the status text contains the effect's message.
  - `"the editor opens before prepareToPlay"`: no crash, meters at −inf.
  - `"reopening the editor starts from fresh frames"`: process 2000 blocks with no editor, open one, tick → `frames <= kMeterRingCapacity` and the ring is empty after the tick.
  - `"mono disables the stereo-link control"`.
  - `"a program chosen by the host updates the selector"`: `setCurrentProgram(0)`, tick → the selector shows the Original encoder; move Band 1 Gain → it shows "modified".
  - `"clear failure from the panel"`: force a failure through the effect's test hook if reachable from this binary, otherwise assert the button calls `requestClearFailure()` (a flag observable on the effect).
  - `"snapshot"`: render the editor to a PNG at 1× and 2× with `createComponentSnapshot`, written to `build/desktop/tests/a-type-encoder-panel-*.png` (for review, not compared).
- [ ] **Step 2: Run, expect FAIL.**
- [ ] **Step 3: Implement**, painting strictly from `panel-visual-design.md`.
- [ ] **Step 4: Run all plugin test binaries and `ctest --test-dir build/desktop -E NOT_BUILT`, expect PASS.**
- [ ] **Step 5: Commit and push** — `plugin: the A-type encoder panel (lit band buttons, meters, status, presets, gain link)`.
- [ ] **Step 6: Show the operator the snapshots.**

### Task 8: Build, install and try it on macOS; documentation

**Files:**
- Modify: `core/effects/a-type-encoder/README.md` (the plugin's Editor bullet: the panel, the meters, the gain link and its known limits)
- Modify: `docs/a-type-encoder/handoff-2026-12-18.md` (macOS install: the `~/Library/Audio/Plug-Ins/{Components,VST3,CLAP}` folders, and that the installed bundles need an ad hoc signature: `codesign --force --deep -s - <bundle>`)

- [ ] **Step 1: Build the three formats** (Commands above) and confirm exit 0.
- [ ] **Step 2: Install** into `~/Library/Audio/Plug-Ins/{Components,VST3,CLAP}`, replacing the earlier copies, and ad hoc sign each installed bundle. Confirm `codesign --verify --deep` passes on each.
- [ ] **Step 3: Validate the AU** with `auval -v aufx Aate Acfx`; if the system has still not registered third-party AUs, record that, as before, and do not treat it as this plugin's failure.
- [ ] **Step 4: Update the two documents.**
- [ ] **Step 5: Commit and push** — `docs: the A-type panel in the plugin reference; macOS install steps`.
- [ ] **Step 6: Hand to the operator** to try in their DAW, with the list of what to check: band buttons and glow, meters moving, ref meter at 0 on a Reference-level tone, gain link and its rail behaviour, presets and "modified", advanced controls, mono vs stereo. The spec's by-hand check also names the Linux desktop (VST3, CLAP): list it for the operator as still to do there.

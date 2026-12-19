# A-Type Encoder band lamps Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The band buttons' light separates state from activity: lit at all = band on; inner light plus perimeter glow rising above a resting baseline = how hard the band compresses.

**Architecture:** The core meter feed reports per-band compression (1 − attenuator factor) instead of the factor; the panel's lit button paints the approved §7 look from that value through one ease-out curve, and holds bands at the baseline while NR is out. NR in-out is unchanged.

**Tech Stack:** C++20, JUCE 8 (plugin adapter only), doctest, CMake presets `test` and `desktop`.

**Spec:** `docs/superpowers/specs/2026-12-19-a-type-encoder-band-lamps-design.md` (approved by the operator 2026-12-19; mockup approved 2026-12-19; NR in-out keeps today's look, operator 2026-12-19).

## Global Constraints

- Visual values: exactly those in the approved §7 replacement, `.superpowers/sdd/2026-12-19-a-type-encoder-level-match/band-lamps-section7.md` (copied into `docs/a-type-encoder/panel-visual-design.md` §7 by Task 2). Any visual question goes through the `frontend-design` skill.
- Activity is compression: `1 − clamp(factor, 0, 1)`, the maximum over channels; 0 for a band that is off; a channel whose factor is not a number adds nothing.
- Curve: `e = 1 − (1 − a)²` on the smoothed activity; smoothing attack 30 ms, release 300 ms (unchanged).
- At `e = 0` no halo is painted.
- NR out (Bypass ≥ 0.5): an on band's target activity is 0; a band that is off stays unlit.
- NR in-out: unchanged (fixed look at a = 0.2).
- The encoded audio is untouched; core stays free of JUCE; no allocation in `process()` or per panel tick; painting through the look-and-feel; files within ~300–500 lines.
- Project rules: no git hooks, never `--no-verify`; commit and push early; no AI attribution in commits; no `#` inside Bash heredocs or multi-line quoted arguments; no `sed` writes; no memory files; no fallbacks outside tests.

## Review Focus

- A band at rest with audio below its threshold must read as baseline (no flicker from feed noise): the curve's finite slope plus smoothing; test that a = 0 paints no halo.
- Stereo with one channel loud and one quiet, unlinked: the lamp follows the more compressed channel.
- NR toggled out mid-signal: bands release to baseline over ~300 ms, not snap.
- A band switched off while compressing goes unlit at once, whatever the feed says.
- Old meter-feed consumers: nothing still reads the field as "boost".

---

### Task 1: The meter feed reports band compression

**Files:**
- Modify: `core/effects/a-type-encoder/a-type-encoder-meters.h` (field and accumulation, header comment)
- Modify: `adapters/plugin/a-type-encoder/meter-display.h`, `meter-display.cpp` (the reading's field)
- Modify: `adapters/plugin/a-type-encoder/panel-face.cpp` (reads the renamed field; behaviour unchanged in this task)
- Test: `tests/core/a-type-encoder-effect-meters-test.cpp`, `tests/adapters/plugin/a-type-encoder-panel-logic-test.cpp`

**Interfaces:**
- Produces: `MeterFrame::bandCompression` (`std::array<float, 4>`, 0..1) replacing `bandActivity`; `MeterReading::bandCompression` (`std::array<double, 4>`, max over frames). `MeterAccumulator::bandFactor(b, on, factor)` keeps its signature and accumulates `1 − clamped factor` with max.

- [ ] **Step 1: Rewrite the meter tests for compression (failing)**
  - "meters: a quiet band reads low compression and a loud one high" (replaces the quiet/loud test): Air preset, band 4, 10 kHz sine at Reference −40 dB and +10 dB; `CHECK(quiet <= 0.5f)`, `CHECK(loud > quiet + 0.3f)`; keep the MESSAGE lines. If the measured values make these thresholds wrong, report the measurements and choose thresholds that separate them by a clear margin.
  - "meters: linked, band compression is at the effective control voltage": `CHECK(compression == static_cast<float>(1.0 - std::min(factor0, factor1)))` where factorN is `e.engine(N).bandAttenuatorFactor(4)`; the loud channel's own compression ≈ the frame's (epsilon 0.01); the quiet channel's own compression < 0.5.
  - "meters: a band that is off reads 0": bands 1–2 `== 0.0f`; bands 3–4 `>= 0.0f` (a −18 dBFS 1 kHz sine may not compress bands 3–4; assert only that they are finite and in range).
  - New: "meters: unlinked stereo takes the more compressed channel": one channel loud, one quiet, band 4; the frame equals `1 − min(factor0, factor1)`.
  - Panel logic: the reading takes the max of `bandCompression` over frames (rename of the existing test).
- [ ] **Step 2: Run, confirm they fail** — `cmake --build build/test -j8 && ctest --test-dir build/test -R meters`.
- [ ] **Step 3: Implement** the rename and `1 − clamped` accumulation; update the header comment (what the field means: 0 at rest or quiet, rising as the band clamps; 1 clamped hard).
- [ ] **Step 4: Run** the core suite and the A-type plugin test binary; only the known pre-existing failures (two "WARM off ... bit for bit", `plugin_modules_hold_no_checkout_path`, the atype CLI non-UTF-8 file-name test).
- [ ] **Step 5: Commit and push** — "A-type meters: band feed reports compression, not boost".

### Task 2: The lamps paint state and activity apart

**Files:**
- Modify: `adapters/plugin/a-type-encoder/lit-button.h`, `lit-button.cpp` (target 0 while NR out; the eased value)
- Modify: the lit-button painting in `adapters/plugin/a-type-encoder/panel-look-and-feel.cpp` / `panel-painters.cpp`
- Modify: `adapters/plugin/a-type-encoder/panel-face.cpp` (pass NR-out state to the band buttons)
- Create (if it keeps painting files within size): a small pure helper for the lamp look, e.g. `adapters/plugin/a-type-encoder/band-lamp-look.h`
- Modify: `docs/a-type-encoder/panel-visual-design.md` §7 (replace with the approved text); add `docs/a-type-encoder/band-lamps-mockup.png` (copy of the approved mockup at `/private/tmp/claude-501/s/444344577567/scratchpad/band-lamps/band-lamps-mockup.png`)
- Test: a new `tests/adapters/plugin/a-type-encoder-plugin-band-lamps-test.cpp` (added to the plugin test target), and the snapshot test

**Interfaces:**
- Consumes: `MeterReading::bandCompression` (Task 1).
- Produces: `float easedActivity(float a)` = `1 − (1 − a)²`; a pure function computing the lamp's three gradient stops, ring alpha, halo opacity and radius from (band colours, e, on) — testable without painting; `LitButton::stepActivity(float target, double dt, bool nrOut)` or an equivalent setter.

- [ ] **Step 1: Failing tests**
  - `easedActivity`: 0→0, 0.1→0.19, 0.25→0.4375, 0.5→0.75, 1→1.
  - Lamp look at e = 0: halo not painted (opacity 0 and a flag the painter honours); band 1's stops equal `#D34528`, `#AB351F`, `#73271A` (±1 per channel); at e = 1: stops equal today's full lit stops, halo opacity 0.9, radius 22.
  - A band button with NR out: stepping with target 1 for 1 s leaves activity 0; going from 1 to NR out releases with the 300 ms time constant (activity after 300 ms ≈ e⁻¹ of the start, ±5 %).
  - A band switched off: activity 0 at once.
  - NR in-out's look unchanged: its painted values equal today's at a = 0.2.
  - Pressed: the veil (black 12 %) is applied and halo opacity is reduced by 0.1, clamped at 0.
- [ ] **Step 2: Run, confirm they fail.**
- [ ] **Step 3: Implement** to the approved §7; replace §7 in the visual design doc with the approved text, pointing at `docs/a-type-encoder/band-lamps-mockup.png`.
- [ ] **Step 4: Snapshots** — add snapshot renders of the panel with band compression injected at 0, 0.5 and 1 (e.g. `a-type-encoder-panel-bands-rest-2x.png`, `-bands-mid-2x.png`, `-bands-full-2x.png`) and one with NR out; view them against the mockup.
- [ ] **Step 5: Run** the desktop suite and the plugin binary; only the known failures.
- [ ] **Step 6: Commit and push** — "A-type panel: band lamps show on/off and compression apart".

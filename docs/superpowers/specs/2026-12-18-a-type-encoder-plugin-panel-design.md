# A-Type Encoder plugin panel: design

Status: draft for operator approval.
Milestone: 3 (functional plugin), first round of UI work.
Parent records: `2026-12-08-dolby-a-encoder-design.md` (§7.1–§7.5, the requirements),
`2026-12-08-a-type-encoder-acfx-design.md` (§7, the editor selection point and the metering handoff),
`2026-12-17-a-type-encoder-core-effect-design.md` (the effect this panel drives).

## 1. Intent

The "acfx A-Type Encoder" plugin works, but it opens the shared harmonic-readout window, so every
control is reached through the DAW's generic parameter list. The operator wants a real panel to play
the effect from: the bands visible and switchable at a glance, input and output in reach, and the
effect's activity visible while a track plays.

The original A-type rack unit is the visual inspiration for the controls it has that still mean
something here. Two commercial "A-type" plugins (seen by the operator) both repurpose the unit's
square illuminated push buttons as band switches. That idea comes from the 1970s hardware, and ours
uses it too. Nothing else is taken from those plugins.

## 2. Goals

- A dedicated editor for the A-Type Encoder plugin, drawn in code with JUCE.
- Every parameter of the effect reachable from the panel.
- Metering: input level, output level, per-band enhancement activity, and a reference-level meter.
- The status the effect already computes shown on the panel: the reference indicator, the real-time
  warning, and a solve failure.
- A panel-only gain link between Input and Output.
- The other acfx plugins (SVF, Modulated Delay) unchanged: they keep the harmonic-readout editor.

## 3. Non-goals (for this round)

- **An image-based skin.** Operator decision, 2026-12-18: this round is drawn in code so the UX can
  be worked out cheaply. An image-based skin is **definitely wanted afterwards**, once the UX is
  settled. Build this round so the drawing can later be replaced by a skin without reworking the
  controls' behaviour (see §6.5).
- **A gain link inside the effect.** Operator decision, 2026-12-18: a "Gain link" parameter in the
  effect (so automation and the CLI stay level-matched) comes later, after this round. This round's
  link lives only in the panel (§5.5).
- **DSP changes**, other than what the metering feed needs (operator, 2026-12-18: "I don't want to rip
  open the DSP yet, except to add the VU meter"). No new effect parameters.
- **Controls that have no meaning in an encode-only plugin:** the original unit's rec, play or
  remote, monitor normal / check, and the line-up tone switch (operator, 2026-12-18). No decoder.
- **A card slot.** Operator, 2026-12-18. The original unit's card slot is not reproduced (one of the
  commercial plugins uses one).

## 4. Anti-goals

- **A copy of either commercial plugin**, in layout, finish, naming or colour scheme.
- **Dolby trade dress.** No Dolby name, logo or double-D mark anywhere on the panel; labels say
  "NR in-out", "ref" and so on. (The product name already omits "Dolby": acfx design record §3.)
- **A panel that hides the hardware-reference state.** The reference indicator must stay honest
  (core effect design §4.3).
- **Anything that makes the audio thread allocate, lock or wait** (constitution: real-time safety).

## 5. What the panel holds

### 5.1 Controls and what each drives

| Panel control | Drives | Notes |
|---|---|---|
| NR in-out, lit square button | Bypass | Lit = encoder in (not bypassed), as on the original unit |
| Band 1, 2, 3, 4, lit square buttons | Band 1–4 | Lit when the band is switched in |
| Input | Input | −24 to +24 dB |
| Output | Output | −24 to +24 dB |
| Amount | Amount | 0–100 % |
| Gain link | panel state only | §5.5 |
| Preset selector | the host program | The four presets, labelled with their class (estimated / hardware reference) |
| Advanced: band 1–4 correction gain | Band n correction gain | −12 to +6 dB |
| Advanced: detector timing | Detector timing | 0.25× to 4× |
| Advanced: reference | Reference | −30 to −10 dBFS RMS |
| Advanced: stereo link | Stereo link | Disabled (shown, not operable) in mono |

- The preset selector is in because §7.5 of the requirements asks for "easy switching between original
  and modified configurations". Choosing a preset goes through the plugin's existing program path
  (`setCurrentProgram`), so it leaves Bypass alone exactly as the host's program list does.
- **After a control moves off a preset** (designer's call, builder check): the processor keeps its
  program index, so the selector would otherwise keep naming a preset the settings no longer match.
  The panel marks it "modified" whenever any parameter the preset sets (`presetSetsParameter`)
  differs from that preset's value. This is panel-only: the shared processor and state code, used by
  the SVF and Modulated Delay plugins too, do not change.
- The advanced controls sit in an "advanced" section, out of the main face (requirements §7.2). How it
  opens (a fold-out, a drawer, a second page) is a `/frontend-design` decision.
- Every control is bound to its host parameter through the plugin's existing parameter objects, with
  begin/end gestures, so host automation records and plays back from the panel.

### 5.2 Meters

- **Ref-level meter (VU-style).** Reads the input level against the Reference setting: the mark is a
  sine at the Reference level (dBFS RMS), after the Input gain, i.e. the level the card sees relative to
  its calibration point. VU ballistics (a 300 ms integration, standard VU rise and fall). This is the
  "reference-level indication" of requirements §7.4 and the descendant of the original unit's level
  meter.
- **Input and output level meters.** Peak-and-RMS style level meters in dBFS: input before the Input
  gain, output after the Output gain. Their exact ballistics and scale are the builder's call within
  `/frontend-design`.
- **Band activity.** Proposal adopted in conversation: each band's lit button glows in proportion to
  how much that band is enhancing right now, rather than four separate meters. A band switched off
  shows no activity. The measure is **enhancement**, not gain reduction (requirements §7.4): it is
  large when the band is lifting quiet material and falls to nothing as the band's compressor clamps
  on loud material. The builder picks the quantity from the engine's per-band state
  (`bandControlVolts`, the band's contribution to the summing line) and documents the mapping to dB,
  with a test that a quiet tone in a band reads high and a loud one reads low.
- **Stereo.** Meters show the louder channel (the maximum of the two). Mono shows its one channel.

### 5.3 Status

- **Reference indicator.** A lamp that lights when the effect's latched configuration is a hardware
  reference (core effect design §4.3). It reflects `EffectStatus::reference` as computed by the effect,
  never a panel-side guess.
- **Real-time warning.** Shown when `EffectStatus` reports `warning`; "unmeasured" is shown as such
  (this laptop, Apple Silicon, is an unmeasured platform). Quiet, not alarming: a small text or lamp.
- **Failure.** When a solve failure is flagged, the panel says so, and offers a way to clear it
  (the effect's `clearFailure()`, called safely: see §6.2).
- **Unsupported sample rate.** The plugin is silent at an unsupported rate today (operator,
  2026-12-18); the panel says why.

### 5.4 Accessibility and values

- Every control has a name and a readable value (JUCE accessibility handlers), keyboard focus, and
  shows its value while dragged or hovered.
- Values can be typed, in the units the plugin already accepts.
- Double-click (or the platform equivalent) returns a control to its reference position, which is also
  its default.

### 5.5 Gain link (panel-only)

- A small toggle by the Input and Output knobs.
- **When on:** turning Input by Δ dB moves Output by −Δ dB, and turning Output by Δ moves Input by −Δ,
  so the overall gain through the plugin stays the same. Both host parameters change, inside one
  gesture each, so the move is recorded in automation as two parameter lanes.
- **Clamping:** when the follower reaches its ±24 dB limit it stops; the knob being turned keeps
  moving. The link then no longer matches, and the panel shows that (for example the link toggle
  dims or marks the mismatch). The offset is kept as it now stands: the link does not try to
  recover the earlier offset.
- **Known limits, by decision:** host automation of one knob, a preset recall, or the CLI do not move
  the other. That is what the later in-effect gain link fixes.
- **What is matched:** the gain the operator adds or removes, not the encoder's enhancement. Driving
  the input harder changes how much the bands lift quiet detail; that tonal change is the point.
- **Saved:** the toggle's state is saved with the project in the plugin's state blob, as editor state
  (not a host parameter). Builder's call (see §9).

## 6. How it is built

### 6.1 Approach

Three ways were weighed (conversation, 2026-12-18):

| Approach | For | Against |
|---|---|---|
| **Drawn in code with JUCE (chosen)** | Sharp at any size and DPI; no image assets; one language, one build, the plugin's existing tests; same on macOS, Windows, Linux | A photoreal finish is harder (which also keeps it distinct from the commercial plugins) |
| Image-based skin | Can look photoreal | Art pipeline, image sets per resolution, every change re-rendered; pulls toward the commercial look |
| Web panel in JUCE 8's browser view | Quick to style | A web toolchain bundled into the plugin, platform browser differences (Linux weakest), a C++/JS bridge for meters |

The operator chose the drawn-in-code panel, with the image-based skin to follow once the UX is
settled.

### 6.2 The metering feed (core, no JUCE)

Per acfx design record §7 and its review:

- An **optional capability alongside `acfx::Effect`**; the `Effect` concept is not widened, and effects
  without it build exactly as before.
- **Real-time safe:** written from `process()` with no allocation, no locks and no waiting; bounded;
  read on the message thread.
- **Carries:** input level and output level (per channel or already reduced to the max, builder's call),
  the four band activity values, and the status the panel shows (reference, real-time warning,
  failure, channel mismatch). `EffectStatus` today is written in `process()` and read with no
  synchronisation; the panel must read it through this feed, never directly.
- **Clearing a failure** from the panel is a request the audio thread honours at the next block (a flag),
  not a direct call from the message thread.
- **Cost:** keep the meters cheap (operator, 2026-12-18). Per sample, at most a running level sum;
  band activity read once per block from state the engine already tracks. The pinned real-time
  ceilings are **not** re-measured this round, and the cost is not a pass/fail gate: "we can optimize
  later if it becomes an issue" (operator). The ceilings table may therefore read slightly optimistic
  with metering on; record that in the effect README's known limits.
- **Lives in** `core/` (for example `core/primitives/` or `core/effects/a-type-encoder/`); the exact
  placement is the builder's call.

### 6.3 The editor selection point (plugin adapter)

- `acfx_add_effect_plugin` and the processor gain a way for an effect's plugin to supply its own editor.
  The SVF and Modulated Delay plugins keep the harmonic-readout editor with no change in behaviour.
- The mechanism (a CMake argument injecting an editor type, as `EFFECT_TYPE` is injected today, or a
  trait in `plugin-effect-traits.h`) is the builder's call. It must not make core depend on JUCE.
- The A-Type Encoder's editor lives under `adapters/plugin/` (or a subfolder of it), never in core.

### 6.4 Visual design

- **All visual and layout decisions go through `/frontend-design`** (constitution IV), invoked before
  any drawing or layout code is written: palette, typography, sizes, spacing, the look of the lit
  buttons, knobs and meters, how the advanced section opens, window size and whether it resizes.
- The inputs to that step are §1, §4 and §5, the description of the original unit below, and the
  rough arrangement agreed in conversation.
- **The original unit's control section** (from the operator's reference photos, conversation
  2026-12-18; the photos are third-party and are not committed to this repository, by designer's
  call): a brushed, light-grey aluminium front panel divided into sections by thin black outlines;
  a row of square, illuminated push buttons with translucent coloured lenses (white, red, green,
  blue, amber) that show a fine concentric-ring texture when lit, set in black bezels and grouped
  under small lower-case sans-serif labels with short rules marking groups; a small edgewise level
  meter with a single calibration mark and a pointer arrow beneath; the input and output level
  trims as small recessed screwdriver controls. Only the lit square buttons are carried over as a
  motif (operator, 2026-12-18); the rest is context for `/frontend-design`, not a brief to copy.
- The rough arrangement:

```
 ┌──────────────────────────────────────────────────────────────┐
 │  ┌─────────┐    NR       1     2     3     4      ref ●      │
 │  │ ref ▼   │  in-out   [■]   [■]   [■]   [■]                 │
 │  └─────────┘   [■]     (glow = band activity)                │
 │   in ◯   amount ◯   out ◯   (link)     in ▮▮▮▮  out ▮▮▮▮     │
 │  ▸ advanced: band gains · timing · reference · link          │
 └──────────────────────────────────────────────────────────────┘
```

  The arrangement is intent, not a layout: `/frontend-design` may rearrange it.

### 6.5 Ready for a skin later

- Keep each control's behaviour (parameter binding, gestures, value text, accessibility, the gain link)
  separate from how it is painted, for example through a JUCE `LookAndFeel` or a small painter
  interface per control kind. A later image-based skin then replaces painting only.

## 7. Testing

- **Metering feed (core):** unit tests under the `test` preset: values reach the reader; nothing
  allocates on the write path; a quiet tone in a band reads high activity and a loud one low; a band
  that is off reads none; the status bits match `EffectStatus`.
- **Effect output unchanged:** with metering present, the effect's output is bit-identical to before
  (the existing golden and equivalence tests still pass).
- **Editor selection:** the existing plugin tests still pass; the SVF and delay plugins still open the
  harmonic readout; the A-Type plugin opens its own editor.
- **Panel logic:** the gain link's arithmetic and clamping, and the meter-to-display mapping, as plain
  functions with unit tests. Instantiating the editor headless in the plugin test binary, where JUCE
  allows it, checks every parameter has a bound control.
- **By hand:** the panel in a DAW on this laptop (macOS, AU/VST3/CLAP), and on the Linux desktop.

## 8. The rest of Milestone 3

Not part of this round's build, but still in the milestone (requirements §11, Milestone 3 exit
criteria): the plugin operates reliably in at least one target DAW; the plugin and CLI give
equivalent results for equivalent settings; real-time requirements are met; the studio trick is
usable in an ordinary workflow. Those checks follow this round.

## 9. Calls made by the designer (operator may override)

- Meters show the louder channel in stereo.
- The preset selector is on the main panel.
- Lit NR in-out button means "encoder in".
- The gain-link toggle state is saved with the project as editor state.
- When the gain link's follower clamps, the link keeps the new offset rather than recovering the old.
- Input/output level meters measure before the Input gain and after the Output gain.
- The preset selector marks "modified" when the settings leave the chosen preset (panel-only).
- The original unit is described in text; the third-party photos are not committed.

## 10. Left to the builder

- The exact metering quantities, their ballistics, and the band-activity mapping to dB (documented and
  tested).
- Where the metering feed lives in core and its exact shape.
- The editor selection mechanism.
- Every visual decision, through `/frontend-design`.

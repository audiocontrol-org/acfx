# A-Type Encoder in acfx — design record

**Status:** Draft for operator review (builder check done; operator answers folded in)
**Requirements baseline:** [`2026-12-08-dolby-a-encoder-design.md`](2026-12-08-dolby-a-encoder-design.md)
(the operator's input spec, kept verbatim). Everything in that spec stands unless this
record amends it. Section numbers below (§n) refer to it.

## 1. Intent

A free, open-source encoder plugin reproducing the Dolby A encoding stage, built mainly for
the "studio trick" (bands 1–2 off, bands 3–4 on): level-dependent brightness, presence and
air, especially on vocals. It also produces a reusable DSP implementation and an offline
CLI. **The measure of success is traceability**: the plugin's behaviour can be traced to the
original encoder circuit and validated against it (§13), not just that it sounds good.

The operator chose to build it inside acfx (C++/JUCE, GPL-3.0), not as the standalone Rust
project the input spec assumed. This record says what that decision changes and sets the
overall shape. Each milestone gets its own implementation plan.

## 2. Goals, non-goals, anti-goals

**Goals:** as §2. **Non-goals:** as §3.

**Anti-goals.** Any of these makes the project a failure even if it works:

- **An unsupported fidelity claim.** Calling something "faithful" or "hardware-accurate"
  without evidence that is classified per §5.3 and visible in the validation report.
- **An Estimated parameter quietly becoming a reference value** (§5.3).
- **A conventional crossover multiband compressor** dressed up as the additive
  correction-path topology (§6.1, §6.3).
- **A reference that checks itself.** The DSP model validated against a simulation built
  with acfx's own circuit solvers. The reference must be independent (§4 below).
- **Modelling "band off" as muting a correction signal** when the real modification acts
  through shared circuitry (§6.5).

## 3. Constraints

- **No reference hardware.** The operator has no Dolby A unit (361/360/CAT22). §9.5 does not
  apply. Validation is by simulation (§9.6), and the release says so.
- **No privileged access to a CAT22 schematic.** It has to be found or synthesized (§5 below).
- **acfx constitution**, especially:
  - the core is platform-independent with thin adapters;
  - real-time safety (no allocation or locks in `process()`);
  - no fallbacks or mock data outside tests;
  - files within ~300–500 lines;
  - Theory → Laboratory → Primitive → Effect staging (XI);
  - measurable engineering (XII);
  - all UI through `/frontend-design` (IV);
  - scope is the operator's call (V).
- **audio-circuits discipline** for the reference circuit:
  - for an existing design, the schematic is authoritative;
  - "transcription is evidence, not memory";
  - every SPICE model states its provenance and what can be concluded from it.
- **Licence: GPL-3.0** (acfx's licence). See §8.
- **Trademark:** no "Dolby" in the product name or branding (§10).

## 4. The two-repo split

| Repository | Owns |
|---|---|
| **audio-circuits** | `circuits/cat22/` (schematic, the electrical model derived from it, simulation); `docs/cat22/` (provenance, values, unresolved questions); the generated reference curves |
| **acfx** | research write-up; DSP model (labs → primitives → effect); CLI; plugin; validation against the reference curves |

**Why split.** audio-circuits already has the discipline for bringing in an outside schematic
and simulating it with ngspice. Keeping the reference there keeps it independent of acfx's
own MNA/Newton/WDF solvers (see anti-goals).

**How the curves cross over.** audio-circuits generates the reference curves as data files.
Each file records the audio-circuits commit, the schematic source and revision, the
simulation settings, and the §5.3 evidence class. acfx **vendors** these files into
`tests/fixtures/a-type-encoder/reference/`. Refreshing them is an explicit, committed step.
The build never fetches them. The exact file format is the builder's call, settled in the
first plan that produces curves.

**A gap in audio-circuits.** `lib/sim` supports AC and DC operating-point analysis only:

- **AC** covers the filter-network shapes.
- **Static gain curves** need level-swept large-signal simulation.
- **Detector attack and release** need transient simulation.
- **The gain-control element** needs a SPICE model with stated provenance. The research
  must confirm what that element is.

This capability is planned and built in audio-circuits under that repo's own rules, as a
prerequisite for the reference-curve work.

**Who plans what, and who approves what.**

- **Each repo plans its own share.** audio-circuits work (simulation capability, schematic
  search, transcription or synthesis, reference curves) is planned and run in audio-circuits
  under its own rules. acfx plans cover only acfx work.
- **audio-circuits' rule applies: an agent may never write the acceptance criteria for the
  artifact it produces.** So the operator approves:
  - the §9.7 fidelity tolerances;
  - the set of reference curves the DSP is tested against;
  - the CAT22 transcription drawing. That repo's rules make the operator the reviewer of
    drawings.

  Agents propose these; the operator decides.

**Publication is held until the operator clears it** (operator decision).

- audio-circuits is public and has no licence.
- A CAT22 transcription is a redrawing of copyrighted service schematics.

So the CAT22 work and the reference curves are kept out of every public repository until
the operator has cleared publication. That clearance goes alongside the "Dolby" naming
review (§8). The licence for the audio-circuits CAT22 material and the vendored curves is
decided at clearance. *Where they are held meanwhile (a local unpushed branch, or a private
repository) is pending an operator decision; see the review response.*

**Clearance gates publishing, not the prototype** (from the third-party review).

- **Before clearance:**
  - Operator-approved reference curves are available to acfx from a configured path
    outside the public tree.
  - acfx's reference-comparison tests carry their own test label.
  - **If the fixtures are missing, those tests fail loudly with a message saying what is
    missing.** They never skip silently, and they never fall back to a substitute.
  - Public CI does not run that label. Milestone 2 validates against the approved local
    fixtures.
- **After clearance:** the fixtures are vendored into
  `tests/fixtures/a-type-encoder/reference/`, and public CI runs the label.

**What each fixture records** (from the third-party review). The file format is still the
builder's call (§11). Every reference fixture records:

1. **Where it came from:** the audio-circuits commit, plus the schematic source and its
   revision.
2. **The simulation method:** analysis type, solver settings, stimulus.
3. **Model inputs:** the provenance and §5.3 evidence class of every model input that
   materially affects the result, such as the gain-element model and the detector parts.
   An Estimated input makes the fixture's own claim Estimated, even if the schematic is
   Documented.
4. **Its validation class.** One of:
   - **Circuit fidelity:** every material input is Documented, Derived, or from a
     simulation with provenance. Only these fixtures support fidelity claims.
   - **Reconstruction agreement:** shows the DSP matches a reconstructed or partly
     Estimated circuit. It supports no fidelity claim.
   - **Held-out published measurement:** published curves (for example, from the 1967 AES
     paper) kept out of any fitting, to check a reconstruction independently. Where the
     published data is too sparse to hold any out, the validation report says no
     independent check exists.

**Phase is an acceptance criterion** (from the third-party review). §6.2 requires the
phase relationships between the direct and correction paths to be correct. The dB and
timing targets in §9.7 do not test that. The research proposes a tolerance for
direct-path vs. correction-path relative phase over the characterised range, and the
operator approves it, alongside the other §9.7 targets.

## 5. Approaches to the reference circuit

| | Approach | Trade-off |
|---|---|---|
| **A** ✅ | **Search for the real CAT22 schematic first; synthesize only if the search fails.** Sources: Dolby patents (US 3,665,345; US 3,631,365), the 360/361/363 manuals, the 1967 AES paper, archive.org, repair forums. | Slower to a first prototype. But it is the only route that can model the studio-trick modification correctly, since that may act through shared circuitry (§6.5). Nothing done during the search is wasted: all of it feeds B. |
| B | Synthesis straight away: design a circuit that reproduces the published behaviour. | Faster start. But every part of it is Derived or Estimated, the effects of the modification become guesses, and no faithfulness claim is possible. |
| C | No circuit: fit a behavioural model to the published curves. | **Rejected.** Drops the traceability that is the central success measure (§13). |

**Chosen: A, with B as the defined fallback.**

**The search ends at a written decision, not at an open end.** A decision record in
`docs/cat22/` (audio-circuits) states what was found, its board revision and its
authority. It then says either:

- **Transcribe:** a usable schematic exists. It is transcribed into KiCad as a
  schematic-authoritative circuit, and its evidence class is Documented.
- **Synthesize:** no usable schematic. The circuit is reconstructed from everything the
  search produced, and each element is classified Derived or Estimated.

A partial result (for example, the patent figures plus a manual block diagram) can mix the
two, classified element by element.

**Go/no-go after a Synthesize outcome** (operator decision). If the decision record says
Synthesize, wholly or for the parts that matter to the studio trick, **the project stops
there** for an operator decision:

- **Go:** continue on the reconstruction. The release may then claim only that it matches
  published curves, not that it is faithful to the CAT22.
- **Keep searching.**

Nothing after Milestone 1 starts on a reconstruction without that decision.

**More than one revision** *(my call)*. If the search finds more than one CAT22 or
host-unit revision, the decision record lists each one and what differs. The operator picks
the reference revision. Supporting several revisions is a separate scope question for the
operator. **Copyright (§10):** service documentation is used as
evidence to transcribe from. Scanned pages are not committed unless the licence allows it.
Provenance records cite them.

## 5a. What "band off" means (amends §6.5, §7.3, §9.3)

Operator decision: a hybrid. Combinations fall into two kinds.

**Reference combinations.** A band combination with a documented historical modification
(the research establishes which ones) is modelled by the actual circuit change, traced
through any shared circuitry. Presets built on these are hardware-reference presets.

**Non-reference combinations.** All other combinations of the 16 (§9.3), including the
Presence and Air presets, use **one documented "off" rule**:

- The rule is defined in the research, labelled **Estimated**, and applied the same way
  everywhere.
- These combinations and presets are kept visibly separate from the hardware-reference
  ones (§7.3).
- They are validated for internal correctness, not for fidelity.

**The research defines the Classic Studio Trick.** If the evidence shows the historical
trick was not "bands 1–2 disabled", or that several variants existed, the research outcome
defines the preset. The input spec's preset table is not binding on this point. Variants
are reported to the operator.

**The all-on encoder is the baseline configuration.** "Original encoder" (all four bands
on) is the unmodified circuit and the anchor for every other configuration. Its validation
class follows the fixtures it is checked against (see §4).

**If the modification can't be verified** (from the third-party review). The research may
fail to establish the historical modification, for instance after a "go" on a
reconstruction. In that case:

- **The default is still the bands 1–2 off configuration**, realised with the Estimated
  "off" rule.
- **Its label says so:** "Studio trick (estimated)". It is not presented as a
  hardware-reference preset.
- **The §7.3 requirement that it use reference parameters is not met,** and the release
  says so.

The operator can change this default at the go/no-go decision.

## 6. How the input spec maps onto acfx (amends §8)

| §8 item | In acfx |
|---|---|
| `docs/research`, `architecture`, `validation` | `docs/a-type-encoder/{research,architecture,validation}/` |
| `dsp/` (§8.1) | New labs in `core/labs/a-type-encoder/`, one concept each (XIII): band filter network; detector and rectifier; gain element and static curve; correction-path summation. Primitives in `core/primitives/` where a concept is genuinely general (existing envelope follower, gain computer and filters are reused or extended). The effect in `core/effects/a-type-encoder/`, implementing `acfx::Effect`, with its parameter table driving every adapter. |
| `cli/` (§8.2) | **New adapter `adapters/cli/`** (my call: it is a thin target over `core/`, like the others), building an `atype` executable. Same DSP source as the plugin. The WAV I/O library is the builder's choice: pinned through CPM and GPL-3.0-compatible. |
| `plugin/` (§8.3) | One more `acfx_add_effect_plugin` call in `adapters/plugin/CMakeLists.txt`: VST3, AU and CLAP from the existing factory. |
| `tests/` | `tests/core/…` (doctest, host-side) plus `tests/fixtures/a-type-encoder/` (vendored reference curves and audio fixtures). |
| `scripts/` | Response-plot generation lives with the validation tooling. Its location is the builder's call. |

**§8.3, language and framework: settled.** C++ with JUCE (GPLv3 licence), via the
existing acfx adapter spine. The Rust and NIH-plug evaluation is dropped.

**§8.4, platforms.** macOS, Windows and Linux with CLAP/VST3/AU, as written. Today acfx CI
builds only on macOS and has no release job. **Windows and Linux CI builds and downloadable
release artifacts are new acfx-wide work**, planned within Milestone 5 and useful to every
acfx plugin. Microcontroller targets (Daisy/Teensy) are **not** required. The constitution
keeps the core portable, so they may come almost for free later, but nothing is promised.

**Oversampling vs. latency.** §6.7 makes zero intentional latency a requirement;
oversampling is only a "may". If measurements show oversampling is needed, it must be
realised without added latency. If accuracy can't be met without latency, that goes back to
the operator as a decision. The builder does not resolve it unilaterally.

## 6a. Advanced controls (§7.2)

**In scope, delivered in Milestone 3** (operator decision):

- per-band correction gain;
- detector-timing adjustment;
- reference calibration;
- stereo-link options.

Each control has a **locked reference position** that reproduces the modelled hardware
exactly. Hardware-reference presets always use those positions. The parameters go in the
effect's parameter table, so the plugin and the CLI expose them both; the CLI gets matching
flags. Tests cover the reference positions and the extremes.

## 6b. Real-time configuration changes (from the third-party review)

The plugin adapter applies host parameters one at a time at each block boundary. A preset
recall or automation can therefore land a partial configuration. Because band switching can
change shared circuitry, the effect must handle this:

- **Atomic configuration.** The band mask and every topology-affecting or
  reference-defining parameter take effect together, as one configuration latched at a
  block boundary. A partial mix of old and new is never processed.
- **No discontinuities.** A topology change has a defined transition. The filter and
  detector state are carried over, or crossfaded, so that ordinary preset changes and
  automation produce no clicks (§9.4).
- **An honest reference indicator.** It reports the configuration currently latched, and
  shows "reference" only when every parameter that defines it is at its reference position.
- **Tested.** Tests cover preset recall, automation sweeps across band toggles, and the
  indicator during transitions.

The mechanism (double-buffered configuration, crossfade length, state-mapping rules) is the
builder's call.

## 7. UI and plugin adapter (§7.4, §7.5)

**What the factory does today** (corrected after the third-party review):

- `acfx_add_effect_plugin` builds a processor that always opens the **harmonic-readout
  editor**, not a generic one.
- It captures only post-effect audio from channel 0.
- The `acfx::Effect` contract exposes no metering data.

**Changes needed in Milestone 3:**

- **An editor selection point in the plugin factory,** so an effect can supply its own
  editor while the existing plugins keep the harmonic readout.
- **A real-time-safe metering handoff, in core and with no JUCE dependency.** It carries
  input level, output level and per-band correction activity (enhancement, not gain
  reduction, §7.4) from `process()` to the editor. It is bounded and lock-free, with no
  allocation on the audio thread. It is an optional capability alongside `acfx::Effect`,
  so existing effects are unaffected.
- **The dedicated interface,** designed and built through `/frontend-design` per
  constitution IV: four-band layout, meters, reference indication, and the advanced panel
  (§6a). No hand-rolled UI.

**Up to Milestone 3:** development builds use the existing harmonic-readout editor. All
parameters are still reachable through the host's own parameter list.

## 8. Licensing (amends §10)

- **Licence:** GPL-3.0, acfx's licence. This replaces §10's preference for MIT/Apache.
- **The rest of §10 stands:**
  - public repository and public issue tracker (acfx is already public with issues enabled);
  - reproducible builds and CI;
  - free binaries, with no registration or telemetry;
  - documented third-party licences;
  - attribution of technical references;
  - independent development.
- **Legal review:** §10 asks for legal review of "Dolby" used descriptively. That is an
  operator action before public release. Agents do not do it.

## 9. Milestones and where each lives (amends §11)

The five milestones in §11 stand. What changes is where the work happens:

1. **Technical research.**
   - Mostly audio-circuits: the schematic search, the decision record, transcription or
     synthesis, the large-signal simulation capability, and the reference curves.
   - Plus the acfx research write-up: block diagram, maths, parameter provenance table,
     validation method.
   - The §11 "framework and licensing decision" is already settled by this record.
   - *Exit:* §11 M1 criteria, plus operator-approved reference curves available to acfx's
    reference tests (§4). They are vendored publicly only after clearance.
2. **DSP prototype** (acfx): labs → primitives → effect; the `atype` CLI; automated static
   and dynamic tests against the approved reference curves (local until clearance, §4);
   response plots.
3. **Functional plugin** (acfx): the plugin target, presets (§7.3, with Classic Studio
   Trick as the default), metering, and the `/frontend-design` UI.
4. **Fidelity validation:** simulation-referenced (§9.6). A validation report that states
   the simulation-only status and separates the evidence classes.
5. **Public release:** cross-platform CI and release artifacts (acfx-wide), user and
   architecture docs, licences and attribution.

Unresolved technical questions stay visible throughout, in `docs/cat22/unresolved.md`
(circuit) and `docs/a-type-encoder/research/` (DSP).

## 10. Calls made in this record (operator may override)

- The CLI is a new adapter at `adapters/cli/`.
- Reference curves are vendored with provenance, never fetched at build time.
- Up to Milestone 3, development builds use the existing harmonic-readout editor plus the
  host's parameter list.
- Metering is an optional capability alongside `acfx::Effect`. The contract itself is not
  widened.
- Microcontroller targets are not required.
- Cross-platform CI and release work is acfx-wide, not specific to this effect.
- Prototype calibration default is −18 dBFS RMS (§6.4). The final default is justified
  in the research.
- If several CAT22 or host-unit revisions are found, the decision record lists them and the
  operator picks the reference revision.

## 11. Left to the builder

- Reference-curve file format and plot tooling.
- WAV I/O library (pinned, GPL-compatible).
- Filter realisation technique (IIR, state-space, …). Must be justified per §6.2.
- Whether to oversample (only if measurements demand it, §6.7).
- Internal module boundaries, within the constitution's size and layering rules.

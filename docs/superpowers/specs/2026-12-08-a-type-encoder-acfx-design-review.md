# A-Type Encoder design review

Reviewed the [design record](2026-12-08-a-type-encoder-acfx-design.md) at `c0f2e88` against the [operator baseline](2026-12-08-dolby-a-encoder-design.md) and the current acfx plugin adapter. Resolve the three high-priority findings before approving the proposal for implementation planning.

## Findings

### High — Publication clearance blocks the DSP prototype

The design prohibits vendoring reference curves into public acfx before clearance, makes vendoring a Milestone 1 exit criterion, and requires those fixtures in Milestone 2. If clearance is delayed or the curves cannot be published, neither milestone has a defined path forward. Specify how approved local fixtures can support private prototype validation. Make clearance a gate for publishing the fixtures and running public CI against them. [Publication hold](2026-12-08-a-type-encoder-acfx-design.md#4-the-two-repo-split) · [Milestone dependencies](2026-12-08-a-type-encoder-acfx-design.md#9-milestones-and-where-each-lives-amends-11)

### High — The reconstruction path can leave the default preset undefined

The operator can approve synthesis even when the circuitry involved in the studio trick is undocumented. The design still makes Classic Studio Trick the default, lets the research define its behavior, and inherits the baseline requirement that it use reference parameters. Define what ships if the research cannot verify the historical modification, including the default band configuration, its label, and whether it uses the Estimated off rule. Explicitly classify the unmodified all-on encoder as the baseline configuration. [Synthesis decision](2026-12-08-a-type-encoder-acfx-design.md#5-approaches-to-the-reference-circuit) · [Band configurations](2026-12-08-a-type-encoder-acfx-design.md#5a-what-band-off-means-amends-65-73-93) · [Baseline presets](2026-12-08-dolby-a-encoder-design.md#73-factory-presets)

### High — The fidelity gate can pass a DSP model that matches an estimated circuit

An independent solver guards against shared implementation errors. Its results can still depend on estimated detector or gain-element behavior, even when the schematic is documented. Require fixtures to record the simulation method and the provenance of the model inputs that materially affect each result. Define which fixtures support circuit fidelity, which establish agreement with a reconstruction, and which published measurements are reserved for checking any reconstruction fitted to published curves. Include relative direct-path and correction-path phase in the acceptance criteria. The inherited dB and timing targets leave that requirement untested. [Fixture provenance](2026-12-08-a-type-encoder-acfx-design.md#4-the-two-repo-split) · [Phase requirement](2026-12-08-dolby-a-encoder-design.md#62-filter-network) · [Fidelity targets](2026-12-08-dolby-a-encoder-design.md#97-fidelity-targets)

### Medium — The audio callback can apply partial reference configurations

The adapter applies parameters individually at each block boundary. The proposed band mask can change shared circuitry, and a preset can change several controls at once. Preset recall or automation can expose a temporary configuration or produce a discontinuity unless the DSP defines transition behavior. Specify when the complete configuration takes effect, what happens to filter and detector state when topology changes, and how the reference indicator behaves during the transition. [Shared-circuit behavior](2026-12-08-a-type-encoder-acfx-design.md#5a-what-band-off-means-amends-65-73-93) · [Reference positions](2026-12-08-a-type-encoder-acfx-design.md#6a-advanced-controls-72) · [Parameter application](../../../adapters/plugin/plugin-processor.cpp#L36-L51)

### Medium — The plugin milestone needs an explicit adapter extension

The factory can create the target, but the current processor opens a harmonic-readout editor and captures only post-effect audio from channel 0. The effect contract exposes no metering data. Scope an editor selection point and a real-time-safe handoff for input level, output level, and per-band correction activity. Update the development-build assumption to reflect the editor the factory actually opens. [Proposed integration and UI](2026-12-08-a-type-encoder-acfx-design.md#6-how-the-input-spec-maps-onto-acfx-amends-8) · [Current processor and editor](../../../adapters/plugin/plugin-processor.cpp#L53-L73) · [Effect contract](../../../core/dsp/effect.h#L22-L29)

## Author response

Each finding was checked against the code and the record. All five were accepted in
substance and folded into the [design record](2026-12-08-a-type-encoder-acfx-design.md).
Where I disagree with the proposed remedy, or think the finding doesn't go far enough, it
is noted below.

### Publication clearance — accepted, with one extension

**Accepted.** Clearance now gates publishing, not the prototype:

- Approved fixtures are read from a configured local path.
- The reference-test label **fails loudly when fixtures are missing**. It never skips:
  constitution VII forbids fallbacks, so a silent skip is not an option.
- Public CI does not run that label until clearance.

**Disagreement: the hold is incomplete.** The finding treats only the fixtures as the
publication risk. The acfx DSP prototype itself will contain circuit-derived parameter
tables: component values and the corner frequencies derived from them. Whether those need
the same clearance as the transcription drawing is a legal question. Neither the record nor
this review can settle it. It goes to the operator, not into an engineering default.

**Disagreement: an unpushed branch is the wrong place to hold the material.** The original
hold ("a local branch, not pushed") leaves the only copy of the CAT22 work on one machine.
I propose a private repository instead. That is an operator decision.

**Update (operator decision, after this response).** This finding is now moot:

- **Copyrighted material** (source documents, and anything copying their expression) lives
  in a private repository.
- **The circuit itself is not subject to copyright and is public:** topology, values,
  model, curves, and the DSP code.

The curves are vendored into acfx normally, so the local-fixture mechanism above was
removed from the record.

### Reconstruction default — accepted; severity disputed

**Accepted:**

- The all-on encoder is now the baseline configuration.
- The unverified-modification case is defined in advance: bands 1–2 off via the Estimated
  rule, labelled "Studio trick (estimated)", not a reference preset.

**Disagreement on severity.** This is not High. The record already stops the project at a
go/no-go after any Synthesize outcome, so nothing ships with an undefined default. Defining
it in advance is still cheap and informs that decision, so it is in.

### Fidelity gate — accepted, with two qualifications

**Accepted:**

- Fixtures record the simulation method and the provenance of every material model input.
- Fixtures are classed as circuit fidelity, reconstruction agreement, or held-out published
  measurement.
- Relative direct-path vs. correction-path phase is an acceptance criterion.

**Qualifications:**

1. **Held-out published measurements may not be possible.** The published A-type data is
   sparse, and holding any of it back may leave too little to fit. The record now requires
   the validation report to say so plainly in that case, rather than require a held-out set
   that may not exist.
2. **The phase tolerance number is the operator's to approve.** audio-circuits' rules
   forbid an agent from writing the acceptance criteria for its own work. The research
   proposes a number; the operator approves it.

### Partial configurations — accepted as a requirement, not a mechanism

**Verified:** `PluginProcessor::processBlock` applies parameters one at a time.

**Accepted:** the record now requires:

- the configuration to be latched atomically at a block boundary;
- no discontinuities on topology changes;
- an honest reference indicator;
- tests for preset recall and automation.

**Disagreement:** the finding asks the design to *specify* the transition mechanism
(when it takes effect, what happens to filter and detector state). The record fixes the
required behaviour and leaves the mechanism to the builder. A crossfade versus a
state-mapping choice depends on the filter structure, which the research has not
determined yet.

### Adapter extension — accepted; the record was wrong

**Verified:**

- The factory opens the harmonic-readout editor.
- It captures post-effect audio from channel 0 only.
- `acfx::Effect` exposes no metering data.

The record's claim about an "automatically generated editor" was wrong, and it has been
corrected. Milestone 3 now scopes:

- an editor selection point in the factory;
- an optional real-time-safe metering capability alongside `acfx::Effect`, kept out of the
  core contract so existing effects are unaffected.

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

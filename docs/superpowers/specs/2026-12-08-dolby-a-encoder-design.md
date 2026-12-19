# Open-source Dolby A–inspired encoder plugin

> **Provenance:** operator-supplied input spec, recorded verbatim (markdown
> formatting only). It was written as a standalone-project spec; the decision
> to build it inside acfx (C++/JUCE, GPL-3.0) rather than a new Rust repo
> means §8 and §10 need amending when this is carried into the design record and
> plan via the superpowers workflow (brainstorming → writing-plans). Those
> amendments are not applied here.

**Status:** Proposed
**Project type:** Open-source audio DSP and plugin
**Working title:** A-Type Encoder

## 1. Overview

Develop a free, open-source audio plugin that faithfully reproduces the encoding stage of the original Dolby A professional noise-reduction system, including the hardware modifications historically used to achieve the studio effect commonly known as the “Dolby A trick.”

The plugin is intended primarily as a creative audio processing tool for recording, mixing, and production. It should reproduce the characteristic level-dependent high-frequency enhancement of the original hardware rather than approximate the effect using conventional multiband compression or dynamic equalization.

The project should also produce a documented, independently reusable DSP implementation of the original encoding algorithm.

## 2. Goals

- Reproduce the signal-processing behavior of the original Dolby A encoder.
- Reproduce the classic modified encoder configuration used as a studio enhancement effect.
- Support both original and modified encoder configurations within a single plugin.
- Provide a completely free, open-source implementation without proprietary runtime dependencies, licensing servers, or account requirements.
- Separate the DSP implementation from the audio plugin framework.
- Make the implementation technically transparent, reproducible, and independently verifiable.
- Support real-time processing in modern digital audio workstations.

## 3. Non-goals

The initial release will not include:

- Dolby A decoding.
- Dolby B, C, S, or SR noise-reduction algorithms.
- Tape saturation, hysteresis, wow, flutter, or other tape-machine effects.
- Generic analog console or transformer coloration.
- Component-level modeling of incidental analog distortion unless it proves essential to the characteristic encoder behavior.
- Certification for compatibility with commercial Dolby-encoded recordings.
- A photorealistic reproduction of the original hardware interface.

## 4. Background

Dolby A was introduced as a professional analog tape noise-reduction system. Its encoder uses four partially overlapping frequency-selective processing paths to increase the amplitude of low-level signals before recording. A complementary decoder reverses this process during playback.

The four nominal processing bands are:

| Band | Frequency range |
|---|---|
| 1 | Below 80 Hz |
| 2 | 80 Hz–3 kHz |
| 3 | Above 3 kHz |
| 4 | Above 9 kHz |

The upper two bands overlap intentionally.

Unlike a conventional multiband compressor, the encoder preserves a direct signal path and adds dynamically controlled, frequency-selective correction signals to it.

The nominal noise-reduction characteristic is approximately 10 dB across most of the audio spectrum, increasing to approximately 15 dB at high frequencies.

### 4.1 The Dolby A trick

Recording engineers discovered that using the encoding stage without subsequent decoding produced a desirable enhancement effect, particularly on vocals.

A common hardware modification disables the lower two processing bands while retaining the upper two. The resulting effect enhances low-level high-frequency information while applying progressively less enhancement to louder signals.

This produces a dynamic sense of brightness, presence, breath, and air that differs from static high-frequency equalization.

The modified encoder configuration is the primary creative use case for this project.

## 5. Technical research

Technical research is a required deliverable and must precede any claim of faithful hardware emulation.

### 5.1 Primary references

Investigate and document the following:

- Original Dolby CAT22 circuit schematics and service documentation.
- Dolby 360/361 and related hardware service manuals.
- Ray M. Dolby, *An Audio Noise Reduction System*, Journal of the Audio Engineering Society, October 1967.
- US5907623A — Audio noise reduction system implemented through digital signal processing.
- AudioThing — *The Dolby A Trick*, as a secondary reference for historical hardware modifications.

Additional historical patents, technical publications, measurements, and independently published research should be investigated as necessary.

### 5.2 Required research outputs

The research must establish, to the extent supported by available evidence:

- Original encoder signal topology.
- Filter transfer functions, including magnitude and phase.
- Filter orders, corner frequencies, and damping characteristics.
- How the middle-frequency band is derived.
- Detector topology and frequency weighting.
- Detector rectification and smoothing behavior.
- Static nonlinear gain-control characteristics.
- Attack and release behavior, including any level-dependent or multi-stage time constants.
- Reference-level calibration.
- Interaction between overlapping processing bands.
- The precise electrical effect of the historical CAT22 modifications.
- Any material differences between relevant hardware revisions.

### 5.3 Evidence classification

Every material DSP design decision must be classified as one of:

- **Documented:** Established by original technical documentation.
- **Derived:** Mathematically derived from documented circuitry.
- **Measured:** Established through physical hardware measurements.
- **Simulated:** Established through circuit simulation.
- **Estimated:** An engineering approximation pending further evidence.

Estimated parameters must be explicitly identified. They must not silently become authoritative reference values.

### 5.4 Research acceptance criteria

Research is complete when the team has produced:

- An annotated encoder block diagram.
- A mathematical description of each processing stage.
- A parameter table with supporting references.
- Reference static and dynamic response curves.
- A description of the original and modified configurations.
- A list of unresolved technical questions.
- A proposed validation methodology.

Unresolved questions do not necessarily block prototyping, but they must remain visible throughout development.

## 6. DSP architecture

### 6.1 Signal flow

The conceptual encoder architecture is:

```
                     +-- Band 1 -- Dynamic processing --+
                     |                                  |
                     +-- Band 2 -- Dynamic processing --+
                     |                                  |
Input ---------------+-- Band 3 -- Dynamic processing --+-- Sum --> Output
                     |                                  |     |
                     +-- Band 4 -- Dynamic processing --+     |
                     |                                        |
                     +---------- Direct signal ---------------+
```

This diagram describes the functional architecture, not a definitive implementation of the original circuit.

The implementation must preserve the additive correction-path topology rather than replace it with a conventional crossover-based multiband compressor.

Conceptually:

```
output = direct_signal
       + band_1_correction
       + band_2_correction
       + band_3_correction
       + band_4_correction
```

Each correction signal is produced by the corresponding frequency-selective nonlinear processing network.

The internal topology of each network must be established during research.

### 6.2 Filter network

The digital filter implementation must reproduce the original analog network’s relevant magnitude and phase characteristics.

Requirements:

- Preserve intentional overlap between the upper processing bands.
- Preserve any subtractive filter derivation used in the original hardware.
- Account for phase relationships between the direct and correction paths.
- Maintain stable operation across supported sample rates.
- Avoid substituting arbitrary crossover designs without demonstrating equivalence.

The implementation may use IIR filters, state-space models, or another suitable technique.

The choice must be justified by reference-response accuracy, computational efficiency, and numerical stability.

### 6.3 Nonlinear gain processing

Each processing band must implement the original encoder’s level-dependent correction behavior.

The gain-processing model must account for:

- Maximum low-level enhancement.
- Compression-region transfer characteristics.
- Transition regions.
- High-level behavior.
- Detector dynamics.
- Any documented nonlinear or level-dependent timing behavior.

The implementation must not assume that a conventional compressor with a fixed ratio, threshold, attack, and release is sufficient.

Lookup tables, analytical transfer functions, or circuit-derived models are acceptable when supported by the research.

### 6.4 Calibration

The original hardware operates relative to a defined analog reference level. The plugin must establish an explicit mapping between this reference and digital signal amplitude.

Requirements:

- Configurable digital reference level.
- Documented relationship between digital peak amplitude, RMS amplitude, and the modeled analog reference.
- Consistent behavior across sample rates.
- Input gain adjustment independent of reference calibration.
- Sufficient internal headroom to accommodate the maximum encoder enhancement.

A default calibration of −18 dBFS RMS for a reference sine wave may be used during prototyping, but the final default must be justified and documented.

### 6.5 Band configuration

Each correction path must be independently switchable.

Disabling a band must reproduce the intended electrical effect of the corresponding hardware modification as closely as practical.

If the original modification affects other processing paths through shared circuitry, those interactions must be modeled rather than assuming that simply muting a correction signal is equivalent.

### 6.6 Stereo processing

The DSP engine must support mono and stereo operation.

Stereo processing must support:

- Independent left and right processing, equivalent to two separate hardware encoder channels.
- Optional linked gain-control behavior to reduce stereo image movement.

Independent processing is the reference hardware mode. Linked processing is a modern convenience feature and must be identified as such.

### 6.7 Real-time requirements

The DSP implementation must:

- Operate without intentional processing latency.
- Avoid memory allocation in the audio processing callback.
- Avoid locks, blocking operations, and filesystem access in the audio processing callback.
- Handle denormal floating-point values.
- Remain stable during parameter changes.
- Support arbitrary host buffer sizes.
- Support sample rates from 44.1 kHz through 192 kHz.
- Avoid unintended clipping or limiting within the DSP engine.
- Produce deterministic output for identical inputs, settings, and initial state within a given build and platform.

Oversampling may be introduced if research or measurements demonstrate that it is necessary.

## 7. Plugin requirements

### 7.1 Primary controls

| Control | Function |
|---|---|
| Input | Adjusts signal level entering the encoder |
| Output | Adjusts final output level |
| Reference | Sets the digital equivalent of the hardware reference level |
| Band 1 | Enables or disables the first correction path |
| Band 2 | Enables or disables the second correction path |
| Band 3 | Enables or disables the third correction path |
| Band 4 | Enables or disables the fourth correction path |
| Amount | Scales the combined correction signal |
| Stereo link | Selects independent or linked stereo processing |
| Bypass | Bypasses the effect |

The Amount control is an extension to the original hardware behavior.

At 100%, it must reproduce the unscaled modeled correction signal. At 0%, the correction signal must be absent.

### 7.2 Advanced controls

The plugin may expose the following controls in an advanced panel:

- Individual band correction gain.
- Detector timing adjustment.
- Reference calibration.
- Stereo linking options.

These controls must not compromise the ability to reproduce the reference hardware configuration.

Filter frequencies and other circuit-defining parameters should remain fixed in the initial release unless research establishes a compelling reason to expose them.

### 7.3 Factory presets

The plugin must ship with at least the following presets:

| Preset | B1 | B2 | B3 | B4 |
|---|---|---|---|---|
| Original encoder | On | On | On | On |
| Classic studio trick | Off | Off | On | On |
| Presence | Off | Off | On | Off |
| Air | Off | Off | Off | On |

The Original Encoder and Classic Studio Trick presets must use the reference DSP parameters.

Additional creative presets may use non-reference settings but must be distinguishable from hardware-reference presets.

The Classic Studio Trick preset should be the default configuration.

### 7.4 Metering

Provide:

- Input level meter.
- Output level meter.
- Per-band correction activity indicators.
- Reference-level indication.

Per-band meters should represent the amount of enhancement being applied, rather than conventional compressor gain reduction.

### 7.5 User interface

The interface should be compact, functional, and visually communicate the four-band architecture.

Prioritize:

- Immediate access to input and output gain.
- Clear indication of enabled processing bands.
- Visible dynamic activity in each band.
- Easy switching between original and modified configurations.
- Accessible parameter labels and values.
- Host automation support.

The interface does not need to resemble vintage Dolby hardware.

## 8. Software architecture

The project must separate the DSP engine, offline processing tools, plugin integration, and user interface.

A proposed repository structure:

```
/
  docs/
    research/
    architecture/
    validation/
  dsp/
  cli/
  plugin/
  tests/
    reference/
    fixtures/
  scripts/
  LICENSE
  README.md
```

The exact structure may be adapted to the selected implementation language and build system.

### 8.1 DSP library

The DSP library must:

- Have no dependency on a plugin framework.
- Expose initialization, configuration, reset, and processing interfaces.
- Support single-channel and multichannel processing.
- Be independently testable.
- Be usable in offline applications.
- Document its parameter semantics and processing state.

### 8.2 Command-line application

Provide a standalone CLI for offline processing and validation.

Example usage:

```
atype encode input.wav output.wav --preset original
atype encode input.wav output.wav --preset studio-trick
atype encode input.wav output.wav \
  --bands 3,4 \
  --input-gain 3 \
  --reference -18
```

The CLI must support:

- Mono and stereo WAV files.
- Floating-point and common integer PCM formats.
- Explicit reference-level configuration.
- Preset selection.
- Individual band configuration.
- Input and output gain.
- Correction amount.
- Machine-readable configuration and processing metadata.

The CLI and plugin must use the same DSP implementation.

### 8.3 Implementation language and framework

Rust is the preferred implementation language, subject to an evaluation of available plugin frameworks and licensing constraints.

Candidate frameworks include:

- NIH-plug or a maintained compatible successor.
- iPlug2.
- JUCE under an appropriate open-source license.

The team must evaluate:

- Maintenance status.
- Supported plugin formats.
- Cross-platform build reliability.
- Dependency licensing.
- Real-time safety.
- Host compatibility.
- Long-term maintainability.

Framework selection is an explicit engineering decision, not a predetermined requirement.

### 8.4 Supported platforms and formats

Target platforms:

- macOS, including native Apple Silicon.
- Linux, x86-64.
- Windows, x86-64.

Target plugin formats:

- CLAP.
- VST3.
- Audio Unit on macOS.

The initial development milestone may target one platform and one plugin format. Cross-platform support is required for the first general release.

## 9. Testing and validation

Validation must establish both internal DSP correctness and fidelity to the reference encoder.

Subjective listening tests alone are insufficient.

### 9.1 Static response tests

Measure:

- Frequency response at multiple input amplitudes.
- Individual band responses.
- Combined encoder response.
- Input/output transfer curves.
- Maximum low-level enhancement.
- High-level convergence toward the direct signal.
- Interaction between overlapping bands.

Test frequencies must include points below, above, and around each nominal band boundary.

### 9.2 Dynamic response tests

Use:

- Stepped-amplitude sine waves.
- Tone bursts.
- Impulses.
- Amplitude-modulated signals.
- Multitone signals.
- Broadband noise.
- Signals containing loud low-frequency content and quiet high-frequency content.

Measure detector timing, transient response, recovery behavior, inter-band interaction, and any modulation artifacts.

### 9.3 Configuration tests

Verify:

- All sixteen possible band-switch combinations.
- Original encoder preset.
- Classic studio modification preset.
- Individual upper-band configurations.
- Correction amount at 0% and 100%.
- Input and output gain behavior.
- Reference-level changes.
- Stereo independent and linked processing.
- State serialization and restoration.

With all correction paths disabled, unity input and output gain, and no other processing enabled, the DSP output must match the input within floating-point precision.

### 9.4 Numerical and real-time tests

Verify:

- Silence handling.
- Very low-level signal handling.
- High-amplitude signal handling.
- Absence of NaN and infinity for valid finite audio inputs.
- Stability across supported sample rates.
- Consistency across different block sizes.
- Parameter automation behavior.
- Absence of unintended discontinuities during ordinary parameter changes.
- Real-time processing performance.
- Absence of allocations in the processing callback.

### 9.5 Hardware reference validation

The preferred validation reference is a functioning, calibrated Dolby A hardware encoder using an identified CAT22 revision.

Where possible, obtain measurements for:

- Original encoder configuration.
- Modified encoder configuration.
- Individual processing bands.
- Static frequency and amplitude response.
- Dynamic response.
- Reference-level behavior.

Document the hardware revision, calibration procedure, converter chain, measurement conditions, and measurement uncertainty.

Hardware measurements must be captured as reusable test fixtures where licensing and practical constraints permit.

### 9.6 Alternative validation

If physical hardware is unavailable, use:

- Circuit simulation derived from original schematics.
- Published technical response curves.
- Analytical circuit models.
- Independent comparisons against existing implementations as secondary evidence.

Commercial plugins must not be treated as authoritative substitutes for original hardware.

A simulation-validated implementation may be released, but its validation status must be explicitly stated.

### 9.7 Fidelity targets

The research phase must establish measurable fidelity tolerances before the DSP implementation is evaluated.

Provisional engineering targets are:

| Measurement | Proposed tolerance |
|---|---|
| Static gain response | ±0.5 dB |
| Frequency response | ±0.5 dB over the characterized range |
| Maximum enhancement | ±0.5 dB |
| Dynamic response timing | Within 10% of characterized reference |
| Direct-path unity response | Within floating-point precision |
| Block-size dependence | No material difference |

These are proposed development targets, not established specifications of original Dolby hardware.

They must be reviewed against reference measurement uncertainty, hardware variability, and the availability of authoritative data.

### 9.8 Listening evaluation

Evaluate the plugin on:

- Lead vocals.
- Background vocals.
- Acoustic guitar.
- Electric guitar.
- Drum overheads.
- Cymbals and percussion.
- Full mixes.

Listening tests should evaluate:

- High-frequency enhancement.
- Preservation of loud transients.
- Breath and low-level detail.
- Sibilance.
- Pumping and modulation artifacts.
- Stereo image stability.
- Differences from static high-frequency EQ.

Where hardware recordings are available, use level-matched comparisons.

## 10. Licensing and distribution

All original project source code must be released under an OSI-approved open-source license.

Prefer a permissive license such as MIT or Apache 2.0 where compatible with the selected dependencies and distribution requirements.

Requirements:

- Public source repository.
- Public issue tracker.
- Reproducible build instructions.
- Automated build and test workflows.
- Freely downloadable plugin binaries.
- No registration, activation, or telemetry requirements.
- No proprietary DSP runtime dependencies.
- Documented third-party dependency licenses.
- Appropriate attribution for technical references.

The implementation must be independently developed from publicly available technical information and authorized measurements.

Do not incorporate proprietary firmware, decompiled commercial plugin code, or copyrighted service documentation without appropriate authorization.

The product name and branding must avoid implying endorsement by or affiliation with Dolby Laboratories. Historical Dolby terminology may be used descriptively, subject to appropriate legal review.

## 11. Development milestones

### Milestone 1 — Technical research

Deliverables:

- Source bibliography.
- Annotated circuit analysis.
- DSP mathematical model.
- Parameter provenance table.
- Historical modification analysis.
- Reference validation methodology.
- Framework and licensing decision.

Exit criteria:

- The encoder architecture is sufficiently understood to implement a prototype.
- Known uncertainties are documented.
- Reference behavior and validation targets are defined.

### Milestone 2 — DSP prototype

Deliverables:

- Standalone four-band DSP engine.
- Original and modified configurations.
- Reference calibration.
- Offline WAV-processing CLI.
- Automated static and dynamic response tests.
- Generated response plots.

Exit criteria:

- The prototype demonstrates the expected level-dependent encoding behavior.
- The upper-band overlap is reproduced.
- The modified configuration produces the intended creative effect.
- All DSP approximations are documented.

### Milestone 3 — Functional audio plugin

Deliverables:

- Real-time plugin implementation.
- Basic user interface.
- Parameter automation.
- Preset management.
- Mono and stereo processing.
- Metering.
- Installable development builds.

Exit criteria:

- The plugin operates reliably in at least one target DAW.
- The plugin and CLI produce equivalent results for equivalent configurations.
- The real-time processing requirements are satisfied.
- The classic studio effect is usable in an ordinary recording and mixing workflow.

### Milestone 4 — Fidelity validation

Deliverables:

- Hardware or simulation reference measurements.
- Comparative response plots.
- Automated reference regression tests.
- Listening evaluation.
- Updated DSP model where required.
- Published validation report.

Exit criteria:

- The implementation meets the agreed fidelity targets, or deviations are explicitly documented and accepted.
- The validation report distinguishes measured, simulated, derived, and estimated behavior.
- No unsupported hardware-fidelity claims remain.

### Milestone 5 — Public release

Deliverables:

- Cross-platform plugin binaries.
- Public source repository.
- Build documentation.
- User documentation.
- Technical architecture documentation.
- Validation report.
- License and attribution information.

Exit criteria:

- Users can obtain, install, build, and use the plugin without payment or registration.
- Supported platforms and plugin formats have passed compatibility testing.
- All required automated tests pass.
- The project is independently maintainable.

## 12. Risks and open questions

| Risk | Mitigation |
|---|---|
| Incomplete original circuit documentation | Investigate multiple primary sources and hardware revisions |
| Unknown nonlinear gain characteristics | Derive from circuitry, simulate, and obtain hardware measurements |
| Inaccurate detector timing | Characterize static and dynamic behavior independently |
| Incorrect modeling of historical modifications | Trace the actual circuit modifications |
| Unavailable reference hardware | Establish simulation-based validation and disclose limitations |
| Phase errors between correction paths | Validate complex frequency response, not only magnitude |
| Plugin framework maintenance or licensing issues | Isolate the DSP engine and evaluate dependencies early |
| Excessive enhancement or output clipping | Preserve internal headroom and provide output trim |
| Trademark or intellectual property concerns | Use independent implementation, neutral branding, and legal review |

## 13. Definition of done

The project is complete when it provides a free, open-source, independently buildable audio plugin that:

1. Implements the four-band A-type encoder architecture.
2. Reproduces the original and classic modified encoder configurations.
3. Provides the characteristic level-dependent high-frequency enhancement associated with the Dolby A studio trick.
4. Operates reliably in supported DAWs.
5. Includes a reusable standalone DSP library and offline processing CLI.
6. Includes automated correctness and fidelity tests.
7. Documents its technical sources, implementation decisions, approximations, and validation results.
8. Can be maintained and extended without reliance on proprietary software.

The central measure of success is not merely whether the plugin sounds pleasing. It is whether its behavior can be traced to, and meaningfully validated against, the original encoder design.

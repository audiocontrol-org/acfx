# Vendored CAT22 detector-stages fixture and replay traces

These files are copied byte for byte from the audio-circuits repository (oletizi/audio-circuits, branch feature/cat22).

Source commit: `d751e113212453b7effe0f859d7a99626db6462b`

The fixture, its traces and the report were approved at `81ac05a8450f817b3251ce5e8ceda2404b8d4f2e`. The fixture and the traces are identical at `81ac05a8` and `d751e113`: the source commit only adds the operator's approval note to the report (`git diff --stat 81ac05a8 d751e113` in audio-circuits lists docs/cat22/detector-stages.md alone). The fixture and the traces also carry their own measurement and writer commits in their `provenance` blocks: measurementCommit `00ac417dd82513263828cc92c5b0cfe1d54ef9ea`, writerCommit `e563f9dc1cce73f6ceb17900cc759cfa319ee36a`. Each trace entry's `launchCommit` is the measurement commit.

## Files and sha256

Each sha256 equals `git show d751e113212453b7effe0f859d7a99626db6462b:<source path> | shasum -a 256` in audio-circuits (`sha256sum` on Linux gives the same value).

| File | Source path | Content | sha256 |
| --- | --- | --- | --- |
| detector-stages.json | circuits/cat22/reference/fixtures/detector-stages.json | 4 series, one per band, coordinates `{ band, frequencyHz: 1000 }`, variant `stock`; one row per run: the zero-signal run first, then driven runs at -45, -40 and -30 dBV | bed4aea63c2c2652b816fba7a9401558b448d207841f3b7f8df5751f82bfb5b5 |
| detector-stages-traces.json | circuits/cat22/reference/fixtures/detector-stages-traces.json | Replay traces: 16 entries, one per band and run, 9 nodes each, 1280 samples (the last 20 cycles before the run's stop at 64 points per cycle) | 5332d97cc6f91e3057a33ebc4e2955fba808b5b84437962fadeadffddc9ab3f5 |
| detector-stages.md | docs/cat22/detector-stages.md | Report with the operator's approval and the approved Rn30 departure | 206f6360109c1c9b45ea18fbf372a987b431c539213ccb822b91b0c2d138d61a |

## Refresh policy

Refreshing these files is an explicit, committed step. The build never fetches them. A refresh replaces the files, the source commit and the sha256 values above in one commit.

## Validation class

Diagnostic (not fitting data, not an acceptance curve) (`validationClass`: "diagnostic (not fitting data, not an acceptance curve)", in the fixture's and the traces' provenance). The fixture carries no tolerances (empty `tolerances` array), and nothing here is a pass or fail target. Nothing is fitted to it, and no variant is adopted from it.

## Operator approval

The operator approved the fixture, its traces and the report's acceptance results (a), (b) and (c) on 2026-12-13, at audio-circuits commit `81ac05a8450f817b3251ce5e8ceda2404b8d4f2e`, as diagnostic data in acfx.

The operator also approved the collector-balance departure: `collectorBalanceResidualAmps` has five branches, with Rn30 (the splitter's bias resistor, the node's fifth branch) included beside Rn29, Rn28 and Qn08's base. The fixture's own notes still call this departure pending, because they were written (at writerCommit `e563f9dc`) before the approval; the approval is recorded in detector-stages.md, and the fixture is not rewritten for it.

## Format notes

### detector-stages.json

- Same format as C1-C6 (`format`: "cat22-reference-curve"), with curve id `detector-stages`, series coordinates `{ band, frequencyHz }` and variant `stock`.
- Columns: run, inputDbv, controlMeanVolts, controlMinVolts, controlMaxVolts, controlRiseVolts, riseValid, controlChangeVolts, compressorInputRms, compressorOutputRms, compressorGainDb, pin4GainDb, c3RuleGainDb, c3PublishedGainDb, settled, relativeChange, stopSeconds, c3StopSeconds, mixRms, ampCollectorMeanVolts, ampCollectorRiseVolts, ampLoadCurrentAmps, ampCollectorCurrentAmps, collectorBalanceResidualAmps, splitterCollectorRms, splitterCollectorMeanVolts, splitterEmitterRms, splitterEmitterMeanVolts, ampGainCollectorDb, ampGainEmitterDb, rectifierMeanVolts, rectifierMinVolts, rectifierMaxVolts, rectifierRiseVolts, preIntegratorMeanVolts, preIntegratorMinVolts, preIntegratorMaxVolts, preIntegratorRiseVolts, followerMeanVolts, followerMinVolts, followerMaxVolts, followerRiseVolts, ampCollectorChangeVolts, ampCollectorZeroSignalChangeVolts, splitterCollectorChangeVolts, splitterCollectorZeroSignalChangeVolts, splitterEmitterChangeVolts, splitterEmitterZeroSignalChangeVolts, rectifierChangeVolts, rectifierZeroSignalChangeVolts, preIntegratorChangeVolts, preIntegratorZeroSignalChangeVolts, followerChangeVolts, followerZeroSignalChangeVolts.
- The control-voltage columns (run through c3StopSeconds) are named and computed as in the vendored control-voltage fixture (`../control-voltage/`).
- Null cells: the zero-signal row has null in three groups: the control-voltage columns that control-voltage.json leaves null there (inputDbv, controlRiseVolts, riseValid, compressorInputRms, compressorOutputRms, compressorGainDb, pin4GainDb, c3RuleGainDb, c3PublishedGainDb, relativeChange, c3StopSeconds); mixRms, splitterCollectorRms, splitterEmitterRms, ampGainCollectorDb and ampGainEmitterDb (no drive); and the stage rises ampCollectorRiseVolts, rectifierRiseVolts, preIntegratorRiseVolts and followerRiseVolts (a rise is defined against the zero-signal run). Driven rows carry values there. Readers must keep null cells as null.
- Non-numeric cells: `run` is a string ("zero-signal" or "driven"); `riseValid` and `settled` are booleans (`riseValid` is null on the zero-signal row).
- `mixRms` is the AC RMS at Cn07's + plate, not the Thevenin mix of the compressor input and output; `ampGainCollectorDb` and `ampGainEmitterDb` are taken against it.
- Levels (`inputDbv`) are dBV RMS at pin 10. Per band, the nets each column reads are listed in the fixture's notes ("Nets, band n").

### detector-stages-traces.json

- Its own format (`format`: "cat22-detector-stages-traces", `curve`: "detector-stages"), not a curve fixture. Top level: `format`, `curve`, `provenance` (the fixture's), `notes`, `traces`.
- `traces` holds one entry per band and run (16 entries: bands 1-4, each with the zero-signal run and the -45, -40 and -30 dBV runs). Each entry: `band`, `run` ("zero-signal" or "driven"), `inputDbv` (null at zero signal), `stopSeconds`, `settled`, `launchCommit`, `timebaseSeconds`, `nodeMap` and `volts`.
- `timebaseSeconds` is one uniform timebase of 64 points per cycle at 1000 Hz (step 1/64000 s), 1280 samples (the last 20 cycles), whose last sample is the run's stop. The traces were resampled onto it by linear interpolation.
- `volts` holds one array per trace name, on `timebaseSeconds`; `nodeMap` gives each trace name's net, read from the sheet. The trace names are the same in every band: compressorInput, compressorOutput, mix, splitterCollector, splitterEmitter, rectifier, preIntegrator, follower, control.
- Nets per band:

| Trace name | Band 1 | Band 2 | Band 3 | Band 4 |
| --- | --- | --- | --- | --- |
| compressorInput | tp78 | tp51 | tp32 | tp14 |
| compressorOutput | pin_b | pin_h | pin_l | pin_r |
| mix | compressor_band1_detector_sum | compressor_band2_detector_sum | compressor_band3_detector_sum | compressor_band4_detector_sum |
| splitterCollector | tp69 | tp42 | tp23 | tp5 |
| splitterEmitter | tp68 | tp41 | tp22 | tp4 |
| rectifier | tp67 | tp40 | tp21 | tp3 |
| preIntegrator | tp66 | tp39 | tp20 | tp1 |
| follower | tp65 | tp38 | tp19 | tp2 |
| control | tp75 | tp48 | tp29 | tp11 |

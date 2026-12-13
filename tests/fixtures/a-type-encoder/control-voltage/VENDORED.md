# Vendored CAT22 control-voltage fixture

These files are copied byte for byte from the audio-circuits repository (oletizi/audio-circuits, branch feature/cat22).

Source commit: `dc68c49d10bc104565968b3238c6208c885b3afe`

That commit only adds the operator's approval note to the report. The fixture itself was approved at `089ef63309509c0ad0ee041cbd9e7f191230b1c9`. The fixture also carries its own measurement and writer commits in its `provenance` block: measurementCommit `d16cd3d2d64d2488fa3bcd2860ccd51ac9e3a014`, writerCommit `643b294aa64079a26a36c1ef2adb7bb96cd8f776`.

## Files and sha256

Each sha256 equals `git show dc68c49d10bc104565968b3238c6208c885b3afe:<source path> | shasum -a 256` in audio-circuits.

| File | Source path | Content | sha256 |
| --- | --- | --- | --- |
| control-voltage.json | circuits/cat22/reference/fixtures/control-voltage.json | 4 series, one per band, coordinates `{ band, frequencyHz: 1000 }`, variant `stock`; one row per run: the zero-signal run first, then driven runs at -45, -40 and -30 dBV | 09ba1ae07dbd968674bf1f331c4f9266961eca3dde709d6f440d8bf8d6b58afe |
| control-voltage.md | docs/cat22/control-voltage.md | Report with the operator's approval | c6e6d0bfed146d1ddc035c9585b7a522bbbc805eca8cdd16a6e84cd908824727 |

## Refresh policy

Refreshing these files is an explicit, committed step. The build never fetches them. A refresh replaces the files, the source commit and the sha256 values above in one commit.

## Validation class

Diagnostic (not fitting data, not an acceptance curve) (`validationClass`: "diagnostic (not fitting data, not an acceptance curve)"). The fixture carries no tolerances (empty `tolerances` array), and nothing here is a pass or fail target. Nothing is fitted to it, and no variant is adopted from it.

## Operator approval

The operator approved the fixture on 2026-12-13, at audio-circuits commit `089ef63309509c0ad0ee041cbd9e7f191230b1c9`, as a diagnostic in acfx.

## Format notes

- Same format as C1-C6 (`format`: "cat22-reference-curve"), with curve id `control-voltage`, series coordinates `{ band, frequencyHz }` and variant `stock`.
- Columns: run, inputDbv, controlMeanVolts, controlMinVolts, controlMaxVolts, controlRiseVolts, riseValid, controlChangeVolts, compressorInputRms, compressorOutputRms, compressorGainDb, pin4GainDb, c3RuleGainDb, c3PublishedGainDb, settled, relativeChange, stopSeconds, c3StopSeconds.
- Null cells: the zero-signal row has null for inputDbv, controlRiseVolts, riseValid, compressorInputRms, compressorOutputRms, compressorGainDb, pin4GainDb (the pin-4 field), c3RuleGainDb, c3PublishedGainDb, relativeChange and c3StopSeconds (the C3 fields). Driven rows carry values there. Readers must keep null cells as null.
- Non-numeric cells: `run` is a string ("zero-signal" or "driven"); `riseValid` and `settled` are booleans (`riseValid` is null on the zero-signal row).
- Levels (`inputDbv`) are dBV RMS at pin 10. The compressor input and output RMS are at each band's stimulus node and compressor output: test points 78/51/32/14 (input, bands 1-4) and 57/56/54/55 (output, bands 1-4). The control line is test point 75/48/29/11 (bands 1-4).

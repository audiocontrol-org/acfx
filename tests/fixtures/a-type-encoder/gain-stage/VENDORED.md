# Vendored CAT22 gain-stage sweep fixtures

These files are copied byte for byte from the audio-circuits repository (oletizi/audio-circuits, branch feature/cat22).

Source commit: `2848952edb07809e540f6d26083f8ea7a6ec9987`

That commit only adds the operator's approval note to the acceptance report. The fixtures themselves were approved at `98d5423a1ce92606e3a393d813c2c4dc72734bf0`. Each fixture also carries its own measurement and writer commits in its `provenance` block.

## Files and sha256

Each sha256 equals `git show 2848952edb07809e540f6d26083f8ea7a6ec9987:<source path> | shasum -a 256` in audio-circuits.

| File | Source path | Content | sha256 |
| --- | --- | --- | --- |
| gain-stage.json | circuits/cat22/reference/fixtures/gain-stage.json | Sweep: 7 series, one per band and frequency; gain against forced control voltage and level | de4a97e0f4e469bd771acf106725deb315d22f587cd3a8274ace7dc1c841a2a5 |
| gain-stage-range.json | circuits/cat22/reference/fixtures/gain-stage-range.json | Range: 4 series, one per band; small-signal gain at 1 kHz and shunt FET Vgs against forced control voltage | d35c9d9cb5376a97a8846d2a5e896aa06273f64b1ad89e6d4b2494a5dd6a50dd |
| gain-stage-sweep.md | docs/cat22/gain-stage-sweep.md | Acceptance report with the operator's approval (this directory's README) | ecea51d4eeec473df798ba37b6b9c93cf47488c3dee5d42c1356be547e7b0e21 |

There are two fixture files because the fixture format forbids two series with the same variant and coordinates in one fixture.

## Refresh policy

Refreshing these files is an explicit, committed step. The build never fetches them. A refresh replaces the files, the source commit and the sha256 values above in one commit.

## Validation class

Fitting data, not an acceptance curve (`validationClass`: "fitting data (not an acceptance curve)"). The fixtures carry no tolerances (empty `tolerances` array), and nothing here is a pass or fail target. They are Simulated, from models that include Estimated devices. Per the research constraints, the gain law is fitted to this sweep and to nothing else; no DSP parameter is fitted to C1-C6.

## Operator approval

The operator approved both fixtures, the report's acceptance results and the departures it lists on 2026-12-12, at audio-circuits commit `98d5423a1ce92606e3a393d813c2c4dc72734bf0`, for use as fitting data in acfx.

## Format notes

- Same format as C1-C6 (`format`: "cat22-reference-curve"), with curve id `gain-stage`, series coordinates `{ band, frequencyHz }` and variant `stock`.
- Some columns are not numeric. The range series' `stopReason` is a string on the last row and null elsewhere; `settled`, `limiterActive` and `limiterAbsoluteActive` are booleans. Readers must keep null and boolean cells as they are.
- Levels (`inputDbv`) are dBV RMS at each band's stimulus node, not at pin 10. See the report for the departures.

# Request to audio-circuits: open-loop gain-stage sweep

From: the acfx A-type encoder research write-up (branch feature/dolby-a-encoder).
To: audio-circuits (oletizi/audio-circuits, `circuits/cat22`, public circuit pinned at auditCommit a53fdee55c0750528b93aba15ee6fc7ce9d9c344).

**Planned in audio-circuits:** `docs/superpowers/plans/2026-12-11-cat22-gain-stage-sweep.md` (commit e819848a), awaiting operator approval. Its "Operator decisions" refine this request where the review found it open:
- the sine rides on the stimulus node's own baseline DC, and Rn26 (the detector pick-off on that node) stays connected;
- gain is measured output RMS over measured stimulus-node RMS;
- attenuation is defined against the baseline control voltage, so the baseline is 0 dB attenuation by definition;
- the settling rule includes C3's stop schedule (0.5, 1, 2, 4 s) and 64 points per cycle;
- the control voltage steps upward, and the range finder throws if attenuation does not rise.

It also caps each level sweep at the limiter knee. Where the plan and this request differ, the plan governs.

This is a request. audio-circuits plans and runs the sweep under its own rules. The grid and the acceptance criteria below are proposals for the operator to approve in audio-circuits; nothing here is decided.

## Why

The acfx block model of the CAT22 card needs a gain law for the compressor's FET gain stage. The operator decided (design record, section 5b) that the law comes from a new audio-circuits simulation of the gain stage alone, driven open-loop, and is fitted to that sweep and to nothing else.

- The anti-goal: no DSP parameter may be fitted to the C1-C6 fixtures it is later tested against. With the gain law fitted to this sweep, C3-C6 test what the fit did not touch (the detector and rectifier loop, the integrator timing, the band filters, the limiter and the summing). They stay agreement checks and are not fit residuals.
- The sweep's 0 dB-attenuation end (the zero-signal operating point, from the baseline run) is where the compressor's low-level gain G0 is read. The detector write-up (`docs/a-type-encoder/research/detector.md`) leaves G0 open, and its loop bound depends on G0 and on the slope of the gain law.
- The sweep is fitting data. It is not an acceptance curve.

## What

For each band n = 1-4, the "gain element" vocabulary block (`docs/cat22/transcription.md`, "Vocabulary blocks"), with the refit's fitted AOT values and the SPF321 model. That block holds Cn00, Cn01; Rn00, Rn01 AOT, Rn02 AOT, Qn00, Rn03, Rn05; Rn06, Rn07, Qn01, Rn04, Rn08, Qn02, Rn13, Rn10, Rn11 AOT, Rn12 AOT; Qn03, Rn14, Qn04, Rn15, Cn03 (bands 2-4), Cn02, Rn16, Rn17 AOT, Rn18, Rn20, Qn05, Rn21; Rn22, Rn23, Rn24, Qn06.

## Bias and load contract

The sweep runs inside the whole refit card (stock), so every bias network and load is the card's own.

- The compressor input keeps its DC bias from the Qn00 reference network (Rn00 from the 9.1 V rail, Rn01 AOT and Rn02 AOT to ground, Qn00 as follower, Rn03, and Rn05 returning the attenuator input to the Qn00 emitter). The sine is AC-coupled through Cn00 and Cn01, which are in series as drawn.
- The output keeps its in-card load. On the sheet the output node (the Qn05 emitter, test point 57/56/54/55 and the edge pin) carries Rn09 into the summing common line, Rn22 and Rn24 (FET compensation) and Rn25 (detector pick-off). The limiter (Cn05, Cn04, Rn19, Dn00, Dn01) sits on Qn05's base.
- Pin 4 is read at 1e12 ohm, as for C1-C6.

Only band n's control line (test point 75/48/29/11 for bands 1/2/3/4) is forced, by an ideal DC source, which opens that band's loop. The other bands run normally with no signal.

## Baseline run

First, an unforced run with no signal gives each band's zero-signal control-line operating point. The forced sweep starts there. This baseline is recorded in the fixture.

## Stimulus

A sine from an ideal source drives band n's compressor input node, which is the band filter output (test point 78/51/32/14 for bands 1/2/3/4), with the band filter's output stage left connected.

## Measured

- The AC RMS at the compressor output (test point 57/56/54/55), reported as gain in dB relative to the input.
- The attenuation reached.
- The settling flag, by C3's settling rule: 20-cycle windows; a point is settled when the AC RMS of the window ending at the stop and of the window 20 cycles earlier agree within 0.2%. A point that does not settle is recorded with settled false and its relative change, never dropped.

## Grid (proposed; the operator approves it in audio-circuits)

- Control voltage: from the zero-signal operating point toward the voltage giving 30 dB attenuation, in 0.05 V steps. If 30 dB is unreachable before the FET gates leave their valid range (gate-channel forward bias, or a rail), the sweep stops there and the fixture records the maximum attenuation reached and the reason. The fit then covers only that range, and `gain-law.md` says so.
- Input level: -60 to -10 dBV in 5 dB steps.
- Frequency per band: band 1 100 Hz, band 2 1 kHz, band 3 5 kHz, band 4 15 kHz, plus 1 kHz for every band.

## Format

The same provenance fields as C1-C6: `provenance.{measurementCommit, writerCommit, schematic, method, modelInputs, validationClass, cardState, levelReference, runtime}`, with the field shapes of `tests/fixtures/a-type-encoder/reference/C1.json` and its siblings.

- `validationClass` is "fitting data (not an acceptance curve)".
- The fixture states the settling rule, the baseline operating points, the forced node, the stimulus node and its coupling, the measured node and the termination, so the fitted gain law stays tied to its conditions.

## Who decides

audio-circuits plans and runs the sweep under its own rules; the operator approves its acceptance criteria there. acfx vendors the fixture to `tests/fixtures/a-type-encoder/gain-stage/`.

Tasks that wait on the vendored sweep: the gain-law section and the C3-C6 plausibility check. The rest of the write-up does not wait.

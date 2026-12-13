# Request to audio-circuits: the detector control voltage in the running card

From: the acfx A-type encoder research write-up (branch feature/dolby-a-encoder).
To: audio-circuits (oletizi/audio-circuits, `circuits/cat22`), at C3's measurementCommit 98fa6eba2085f4224e50449ffa2fef5b3e5276f0.

This is a request. audio-circuits plans and runs it under its own rules. The runs, the settling rule and the format below are proposals for the operator to approve in audio-circuits; nothing here is decided.

## Why

The block model compresses too early: its C3 stock gain sits about 3 dB lower in level than the fixture's. That offset is not placed (A1, [`open-questions.md`](open-questions.md)).

- The in-acfx sensitivities (P8 option (c), [`plausibility.md`](plausibility.md), "Sensitivities") left a gap: "With gain-corrected-exponential-all, 30 of 497 stock C3 cells within the band limit still fail, and C6 at 48 kHz has only 7 of 18 judged cells within ±10%."
- Under P8 ([`README.md`](README.md)), the next step is this request.
- The data is diagnostic. It is not fitting data and not an acceptance curve. No parameter is fitted to it, and no variant is adopted from it. It bears on A1, on A2 (the Qn07 detector gain) and on A3 (the control-voltage offset).

**Expectations.** The loop is closed, and the detector reads the compressor output. So a wrong gain law also shifts the control voltage. The data can support or weaken the detector and gain-law hypotheses, but it cannot by itself isolate the cause. Isolation is left to the later comparison plan.

## What

The stock card exactly as for C3, with nothing forced. The loop runs closed.

- Composition, card state and model inputs as C3's `provenance` gives them (`tests/fixtures/a-type-encoder/reference/C3.json`). Its cardState: "All four bands are inside the Cat. 35 ranges. Refitted card, encoder composition, record mode: Law 1 for bands 1, 3 and 4 sits near the 65 mV edge, outside p. 68's 55-63 mV (docs/cat22/refit.md)."
- Its levelReference: "Levels are volts RMS of a sine at pin 10 (the card input), driven by an ideal source (series 0 ohm), also given in dBV (dB re 1 V RMS). Pin 4 is read at 1e12 ohm. The relation to Dolby Level is open (U37, docs/cat22/unresolved-card-model.md); no level here is dB re Dolby Level."

## Stimulus

A sine at pin 10, 1000 Hz, from an ideal source (0 ohm, 0 V offset), at −45, −40 and −30 dBV RMS. Pin 4 is read at 1e12 ohm. This is C3's stimulus ("Sine at pin 10 (ideal source, 0 ohm, 0 V offset) ... pin 4 read at 1e12 ohm"), at three of its cells.

The zero-signal run uses the same circuit with the source at 0 V.

## Measured

For all four bands in every run, over one window: the last 100 cycles (100 ms at 1 kHz) at the settled stop. That is the window of the acfx probe.

- V(control) at the control line, test point 75/48/29/11 for bands 1/2/3/4, as the mean, the minimum and the maximum.
- The rise of that mean above the band's zero-signal mean. It is reported separately from the absolute value.
- The AC RMS at the compressor input (test point 78/51/32/14 for bands 1/2/3/4) and at the compressor output (test point 57/56/54/55). Their ratio is the band's compressor gain at that control voltage. That lets the gain law be read against the circuit directly.
- The pin-4 gain in dB, by C3's method (pin 4 AC RMS against pin 10 RMS), read over the same window.

The zero-signal run reports V(control) only. The pin-4 gain and the RMS ratios are marked not applicable there.

## Settling (proposed; the operator approves it in audio-circuits)

- **Driven runs.** C3's stop schedule: 0.5, 1, 2 and 4 s, at 64 points per cycle. A run is settled at the first stop where both hold:
  - C3's AC RMS rule ("20-cycle windows; a point is settled when the AC RMS of the window ending at the stop and of the window 20 cycles earlier agree within 0.2%");
  - each band's mean V(control) over the last 100 cycles agrees, within 1 mV, with its mean over the 100 cycles before.
- Every measured quantity is read at that one stop, so they share one window.
- If that stop is later than C3's own stop for the cell, record both stops. Record the pin-4 gain at the later stop beside C3's published value, as data, without judging it. (C3.json gives `settled` and `relativeChange` per row but not the stop, so C3's stop is found by C3's rule.)
- **The zero-signal run.** A transient at zero drive, with the same stop schedule. Proposed: it uses the driven runs' time step (64 points per 1 kHz cycle, a maximum step of 15.625 µs). It is settled when each band's mean V(control) over the last 100 ms agrees, within 1 mV, with the 100 ms before. This is a DC stability check.
- A run that does not settle by 4 s is recorded with settled false and its last change, never dropped.

## Runs (proposed)

The three driven cells (stock, 1000 Hz, −45, −40 and −30 dBV) and the zero-signal run, and nothing else.

## Format

The same provenance fields as C1-C6: `provenance.{measurementCommit, writerCommit, schematic, method, modelInputs, validationClass, cardState, levelReference, runtime}`, with the field shapes of `tests/fixtures/a-type-encoder/reference/C1.json` and its siblings, as in the gain-stage request's "Format" ([`gain-stage-sweep-request.md`](gain-stage-sweep-request.md)).

- `validationClass` is "diagnostic (not fitting data, not an acceptance curve)".
- The fixture states the forced node (none), the stimulus node (pin 10), the measured nodes (the test points above and pin 4), the window and the settling rule.

## How acfx uses it

acfx sets each band's absolute value and rise beside the model's at the same cell. The model's control voltages are in [`data/detector-sensitivity-report.txt`](data/detector-sensitivity-report.txt), "Control voltage at stock, 1 kHz, after 2 s", for every variant, at −45, −40 and −30 dBV, per band. For example, at −40 dBV the block model gives 2.985860, 3.477723, 3.054281 and 2.962354 V in bands 1-4.

- How the model's value is formed: the gain law's baseline control voltage, from the gain-stage sweep's zero-signal run (the "Baseline, band n" notes of `tests/fixtures/a-type-encoder/gain-stage/gain-stage-range.json`), plus the model's control line minus its rest. That is Vc = Vc0 + (c − c_rest) ([`gain-law.md`](gain-law.md), "Composition: how the block model uses the law"; `controlVolts()` in `tools/a-type-encoder-research/src/compressor-sim.ts`). The report itself carries no note on this.
- So the zero-signal run checks the baseline, and the rise checks the detector apart from it.
- The compressor RMS ratio sets the gain law beside the circuit at the circuit's own control voltage.
- When the two "agree", and what each outcome supports, is not set here. A later acfx plan proposes that to the operator.

## Who decides

audio-circuits plans and runs the request under its own rules, and the operator approves its criteria there. acfx vendors the fixture to `tests/fixtures/a-type-encoder/control-voltage/`.

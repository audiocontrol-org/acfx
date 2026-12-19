# Request to audio-circuits: the detector's stages in the running card

From: the acfx A-type encoder research write-up (branch feature/dolby-a-encoder).
To: audio-circuits (oletizi/audio-circuits, `circuits/cat22`). It extends the control-voltage fixture (`circuits/cat22/reference/fixtures/control-voltage.json`, approved at 089ef633, vendored in acfx at [`tests/fixtures/a-type-encoder/control-voltage/`](../../../tests/fixtures/a-type-encoder/control-voltage/VENDORED.md)).

This is a request. audio-circuits plans and runs it under its own rules. The nodes, runs and format below are proposals for the operator to approve in audio-circuits; nothing here is decided.

## Why

The control-voltage comparison ([`data/control-voltage-comparison.txt`](data/control-voltage-comparison.txt); [`open-questions.md`](open-questions.md), A1 "Since compared") placed most of A1 in the detector, under screening thresholds, and left a remainder it cannot place.

- In every cell of every variant, the model's control voltage rises more than the card's.
- Band 2 is the only band where that excess changes the gain at 1 kHz. There it costs +2.8430, +2.7774 and +2.3354 dB under the block model (−45, −40 and −30 dBV), beside A1's offset of about 2-3 dB. Under gain-corrected-exponential-rectifier it costs +0.4738, +0.6255 and +0.5747 dB.
- So the detector variants account for most of band 2's excess, and a remainder is left. Band 3's rise does not agree under any variant (ratio 1.1119 to 3.6442).
- The level reaching each compressor agrees in every cell (model minus card +0.0680 to +0.1638 dB). The excess therefore arises inside the detector: between the compressor's input and output and the control line.

The detector has three Estimated stages that the variants replaced only as a whole:
- the amplifier Qn07's finite gain (A2: −0.90 to −1.44 dB over BF 100-800, with −0.97 dB used);
- the rectifier's diode law (A3);
- the pre-integrator, follower and integrator.

The control line alone cannot say which stage the remainder sits in. The voltage at each stage's output can.

Choosing among the variants, or adjusting a correction to close the remainder, would be fitting. This request asks for measurements instead. The data is diagnostic: not fitting data and not an acceptance curve. No parameter is fitted to it, and no variant is adopted from it.

**Expectations.** The loop is closed, so every stage sees the compressor output that the whole loop sets. A stage-by-stage reading can still be compared stage by stage. Feed the card's own input to each model stage, and see which stage's output departs first. That comparison is left to a later acfx plan.

## What

The same circuit, stimulus, runs, stop schedule, settling rule and window as the control-voltage fixture: the stock card exactly as for C3, with nothing forced and the loop closed. The zero-signal run and the sine at pin 10 at 1000 Hz, −45, −40 and −30 dBV RMS, use the same ideal source and the same 1e12 ohm read at pin 4.

Proposed: the same transients are re-run with more nodes saved, and every existing column is kept. The re-run should reproduce the control-voltage fixture's columns. Any difference is reported, not hidden.

## Measured (proposed)

Per band, in every run, over the same last-100-cycle window at the same settled stop. The node names below are band 1's designators (acfx [`detector.md`](detector.md), "Topology", from audio-circuits `docs/cat22/transcription.md`). Bands 2-4 use their equivalents, named the way audio-circuits names them.

- **The amplifier's input.** The detector mix at Cn07's + plate (R125 from the compressor output, R126 from the compressor input): its AC RMS.
- **The amplifier's output.** The phase splitter's two outputs, tp69 (collector) and tp68 (emitter): their AC RMS, and their means.
  - The ratio of the splitter-output AC RMS to the mix AC RMS is the amplifier's running gain, the quantity A2 asks about.
  - Qn07's collector DC voltage and collector current at the window are its operating point, which A2's "Would close it" names.
- **The rectifier's output.** tp67 (the joined cathodes): its mean, minimum and maximum.
- **The pre-integrator's output.** tp66 (Qn09's base): its mean, minimum and maximum.
- **The follower's output.** tp65 (Qn09's emitter): its mean, minimum and maximum.
- **The control line.** Exactly as the control-voltage fixture already has it.

In the zero-signal run, every mean is reported and the AC RMS columns are marked not applicable. As before, each driven-run mean is also reported as a rise above the band's zero-signal mean.

## Format

The control-voltage fixture's provenance fields and layout, with the new columns added and their units stated: volts, and amperes for the collector current. `validationClass` is "diagnostic (not fitting data, not an acceptance curve)". The fixture states the forced node (none), the stimulus node (pin 10), every measured node, the window and the settling rule.

## How acfx uses it

acfx sets each stage's reading beside the block model's state at the same point, under each detector variant:
- the amplifier's running gain beside the ideal and corrected gains;
- tp67 beside the rectifier's output;
- tp66 and tp65 beside the pre-integrator's and follower's outputs;
- the control line, as now.

A later acfx plan proposes to the operator when two readings "agree" and what each outcome supports. It may also propose driving the model's detector open-loop with the card's own stage inputs, so the stages can be read one at a time.

## Who decides

audio-circuits plans and runs the request under its own rules, and the operator approves its criteria there. acfx vendors the result beside the control-voltage fixture.

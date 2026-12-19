# Calibration: the plugin's default reference level

The plugin must map digital amplitude to the analog reference the card works at (input spec §6.4). This section gives the working relation for that reference, the plugin default that follows from it, and the decision it needs from the operator.

- This is the **plugin calibration**. It is separate from the **test level scale** in [`validation-method.md`](validation-method.md), which drives the C1-C6 checks at a fixed declared scale and does not wait on this decision (write-up design §5a).
- The design record's −18 dBFS RMS is the prototype default only. The final default must be justified (design record §10; input spec §6.4).
- Everything here is a **proposal**. The operator approves the relation or keeps it open. An agent does not write the acceptance criteria for its own artifact (design record §4).

## The working relation (audio-circuits U37)

The source is audio-circuits `docs/cat22/unresolved-card-model.md`, entry **U37, "The level reference: volts RMS at pin 10 against Dolby Level"**, at the audit commit `a53fdee55c0750528b93aba15ee6fc7ce9d9c344`. Its status there is **open**.

**Relation.** At 850 Hz, Dolby Level (185 nWb/m) is about **300 mV RMS at pin 10, −10.46 dBV**.

It rests on three links, each with its own class:

| Link | What U37 records | Class |
|---|---|---|
| Dolby Level at tp33 (the filter driver output, Output 1) | 300 mV; maximum input sensitivity 300 mV for Dolby Level (`src-360-manual` pp. 39, 41 [ed-360-manual]; `manuals.md`; `transcription.md`, "R583 (U7)", as U37 cites them). The Cat. 35 check feeds the module oscillator's 850 Hz sine at 290-310 mV a.c. into pin 10, and Output 1 then reads 290-310 mV (pp. 57, 68). | **Documented** at tp33 |
| pin 10 → tp33 | tp33 / pin 10 is +0.025 dB at 1 kHz. Over 20 Hz-20 kHz it runs from −0.11 dB to +1.47 dB (`transcription-simulated.md`, "Why the card-input figures differ"; the phase record in `reference-curve-proposal.md`). | **Simulated** |
| "mV a.c." read as RMS | The manual's "mV a.c." is not stated as RMS (audio-circuits U4). The RMS reading is that repo's Estimated assumption (`CAT35_MEASUREMENT_ASSUMPTION`). For a sine, the open point is the meter's scale, not the waveform. | **Estimated** |

**Limits U37 states.**

- R502, on the pin 10 → tp33 path, has only a working value (Estimated, audio-circuits U6). Its effect on the 850 Hz ratio is not recorded separately.
- The ratio depends on frequency, so the relation holds at 850 Hz, the oscillator frequency, and not across the band.
- The host's input stages, which set the line level that reaches pin 10, are outside the card model.

**What would close U37** (any one, per U37): the operator approves the relation with its classes as stated above; documentation of the Cat. 35 test set's meter law; or a measured unit.

## The proposed plugin default

The relation fixes the **analog** side of the mapping: the plugin's reference level is the digital level that stands for 300 mV RMS at pin 10. The **digital** side, which dBFS value that is, is an alignment convention. The card cannot set it.

**Proposed default: an 850 Hz sine at −18 dBFS RMS reaches pin 10 at 300 mV RMS (−10.46 dBV), Dolby Level by the U37 relation.**

- **The mapping.** A sine at L dBFS RMS stands for 0.300 × 10^((L − L_ref)/20) V RMS at pin 10, with L_ref the reference-level parameter (default −18 dBFS RMS). dBFS RMS is read as AES17 reads it: a full-scale sine is 0 dBFS RMS.
- **What follows.** At the default, a full-scale sine (0 dBFS RMS) stands for −10.46 + 18 = **+7.54 dBV, 2.38 V RMS** at pin 10.
- **Why −18 dBFS RMS.** It is the design record's prototype default, and it is the alignment level of EBU R68 (alignment level at −18 dBFS). Keeping it means an alignment-level tone lands on Dolby Level with no user action.
- **The trade-off.** The reference curves characterise the card up to +9.5 dBV at pin 10 (C3). At the −18 default that is +1.96 dBFS RMS, above a full-scale sine. A digital input cannot reach the top 2 dB of the characterised range without the input gain, which the spec keeps independent of calibration (§6.4).
- **An alternative for the operator.** −20 dBFS RMS (the SMPTE RP155 alignment level) puts full scale at +9.54 dBV, just above C3's top level. The relation is the same; only L_ref differs.
- **Class of the default.** The digital value is a chosen convention, not a card property. Its analog meaning inherits the relation's classes: Documented at tp33, Simulated pin 10 → tp33, **Estimated** for the RMS reading. Since one link is Estimated, the default as a whole is labelled Estimated until U37 closes, whichever option is chosen below.

Input spec §6.4's other requirements are untouched by this choice: the reference level is configurable, the relation of peak and RMS is stated above (AES17), the mapping is in volts and so independent of sample rate, and input gain stays separate from calibration. Internal headroom for the maximum enhancement is a Milestone 2 design question, not a calibration one.

## Proposal for the operator

**Operator decision (2026-12-11): (A).** The operator approved the U37 working relation, with its classes as stated, and the −18 dBFS RMS default that follows from it. audio-circuits owns U37 and records the approval there under its own rules; until that closing commit exists, acfx cites this decision and keeps U37 marked open in audio-circuits.

**(A) Approve the U37 working relation.**

- Dolby Level = 300 mV RMS at pin 10 at 850 Hz (−10.46 dBV), with its classes: Documented at tp33, Simulated pin 10 → tp33, Estimated for RMS.
- The plugin default is then −18 dBFS RMS = Dolby Level through that relation, labelled with those classes.
- The approval is recorded in audio-circuits, which owns U37 and closes it under its own rules. acfx cites the closing commit.
- Reference curves may then also be stated in dB re Dolby Level, which U37 currently blocks.

**(B) Keep U37 open.**

- The plugin default stays −18 dBFS RMS, labelled **Estimated**.
- The plugin still needs a volts mapping to drive the model. It uses the same 300 mV working value, labelled Estimated and marked as resting on open question U37.
- §9.3's "Reference-level changes" behaviour then rests on an Estimated relation, and the Milestone 4 report says so.

In both cases the test level scale ([`validation-method.md`](validation-method.md)) is unchanged, so the C1-C6 checks do not depend on this decision.

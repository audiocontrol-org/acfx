# A-type encoder: adopting the working model — design

Status: **draft for operator approval** (2026-12-16).

## 1. Intent

On 2026-12-16 the operator ruled that a residual of a few tenths of a dB in band 2 is close
enough. They adopted `gain-corrected-exponential-all-with-elements` as the working model for
the encoder, recorded under A1 in `docs/a-type-encoder/research/open-questions.md` (3de7032).

Until now every variant has been a sensitivity: not scored, not adopted, not used to tune.
This note sets out what adoption changes, what is checked against the card, and what stays
the operator's decision. Nothing changes in the code until the operator approves this note.

## 2. What the adopted model is

- **Filters, summing and the gain law (FET stage).** Unchanged from the block model.
  - The filters are as in `filters.md` and `block-model.md`.
  - The gain law is the adopted form approved under P1 (`gain-law.md`).
- **The detector.** A circuit model in place of the block model's detector:
  - **Amplifier.** Qn07's finite-gain correction (A2), −0.97 dB, which R1 of the
    detector-stages comparison supports.
  - **Diodes.** Every detector diode exponential: the rectifier, the pre-integrator pair and
    the integrator diodes.
  - **The four elements.** The control-line leak (Rn10, Rn11∥Rn12), Qn09 as a transistor
    with its base current (the BC169 stand-in), and the anode-bias path (Rn33/Rn34 through
    Cn08/Cn09). The rectifier is configuration 3.
  - **Rest.** The detector's own rest, solved per band, mapped onto `baselineControlV` as
    before (A3).
- **Remaining omissions.** These are known limits, not defects to fix in this step:
  - Qn09's collector side: Early effect, unsized because card-values has no collector node.
  - Cn06's return through Qn06's emitter.
  - The stand-in device models: BC169, and the SFD108 for Dn07.

## 3. What adoption changes

### 3.1 The research tool (`tools/a-type-encoder-research`)

1. **Name the adopted model.** A single exported constant names it, e.g.
   `ADOPTED_VARIANT = "gain-corrected-exponential-all-with-elements"`, with the operator's
   decision cited in its header.
   - Every script that scores against the card reads this constant. No script repeats the
     id.
   - The other eleven variants and the six rest-only controls stay as sensitivities, with
     their labels unchanged.
2. **Score C1–C6 under the adopted model.**
   - The plausibility check, which today scores the block model, scores the adopted model as
     well. Each criterion uses its existing approved tolerance, coverage rule and
     missing-result rule (`validation-method.md`).
   - The block model's scored results stay in the report, beside the adopted model's, as the
     historical baseline.
   - The adopted model's results are labelled scored, not sensitivity.
3. **Nothing is tuned.** No parameter is fitted to C1–C6 or to the card's control voltage.
   The adopted model is exactly the variant already reported, at the fingerprint it is run
   at.
4. **Run time: under about 15 minutes (operator, 2026-12-16: "A multi-hour test suite is not
   useful").**
   - Only the adopted model is run. The block model's results are already cached at this
     fingerprint.
   - The independent cells (each C3 and C4 cell, each C6 record) run in parallel across the
     machine's cores. Results are bit-identical to a serial run, and a test checks this.
   - The run is benchmarked first. If the projection exceeds about 15 minutes, nothing long
     is run; the projection and its cause go to the operator.

### 3.2 The write-up (`docs/a-type-encoder/research/`)

- **`detector.md` and `block-model.md`.** They describe the adopted detector as the working
  model, citing the modules that implement it. The classic detector is kept as the block
  model's description.
- **`provenance.md`.** Every parameter the adopted detector uses that the block model did not
  is already listed there (93 rows after the BC169 vendoring). This is checked, and a
  missing row is added.
- **`README.md`.**
  - P8 is recorded as decided: option (c) was run, and on 2026-12-16 the operator adopted
    the circuit-model detector. This is in effect the detector half of the hybrid (a).
    The FET stage stays the block gain law.
  - The Milestone 1 exit table is re-judged on the adopted model's scored results (§4).
- **`plausibility.md`.** A new section gives the scored results. The sensitivity sections
  stay as they are.

### 3.3 What does not change

- **No product code.** The C++ core, the adapters and the plugin are untouched in this step.
  Implementing the adopted detector in real time is Milestone 2 and needs its own design
  (§6).
- **The gain law, the filters and the reference fixtures.** No change.
- **Each comparison's own reading rules.** The control-voltage and detector-stages
  comparisons keep their rules. Their reports already include the adopted variant.

## 4. What is checked against the card, and what it is expected to show

| Criterion | Block model (scored today) | Adopted model (sensitivity runs so far) |
|---|---|---|
| C1 | passes (93 of 93) | not yet run as scored |
| C2 | fails for the studio trick (45 of 51) | not yet run; C2 is a phase check of the filters, which adoption does not change |
| C3 | fails (stock: 232 of 568 failing) | stock: 73 of 568 failing, 2 of 497 within the band limit, mean error still negative |
| C4 | fails (201 of 310) | not yet run as scored |
| C5 | passes (62 of 62) | not yet run as scored |
| C6 | fails (2 of 18 at 48 kHz) | fails under every variant |

C3 and C6 are expected to fail under the adopted model, with fewer failures than the block
model. C2 is expected to fail as before, because adoption does not touch the filters. C4 has
not been run under any variant. The scored run settles all six.

## 5. Milestone 1: the operator's decision, after the scored run

The Milestone 1 exit criterion "the encoder architecture is sufficiently understood to
implement a prototype" closes, as written, only when C2–C4 and C6 agree. Adoption alone
will not meet it. Once the scored run is in, the operator chooses:

- **(a) Keep Milestone 1 open.** Work continues on the failing criteria first:
  - C6, through the integrator diodes (A4) and the SFD108 stand-in;
  - C3, C4 and C2 as the scored run shows them.
- **(b) Close Milestone 1 with stated exceptions.** The operator amends the criterion to
  accept the adopted model's residuals as documented gaps. Milestone 2 (the DSP prototype)
  starts on the adopted model, and the gaps are carried as open questions into the
  Milestone 4 fidelity report.
- **(c) Close it for the detector only.** The detector is accepted as understood. C2's
  filter phase error and any other failures outside the control path are handled under
  their own questions, without blocking the prototype.

**Recommendation:** decide after the scored run, with its numbers in front of you.
- If C3 and C4 fail only by small amounts near their limits, (b) gets to a working prototype
  soonest and loses nothing: the gaps stay visible and tested.
- If any criterion fails widely, (a).

## 6. Later, not in this step: the real-time detector

The research tool solves the adopted detector as one Newton system per sample. It costs
about 17 µs per sample in TypeScript at 48 kHz, so a single core runs it at about 1.2× real
time per band.

The C++ prototype must:
- run four bands within the real-time budget;
- do no heap allocation or locking in `process()` (constitution, real-time safety);
- match the research model's output within a stated tolerance.

A separate design will settle the technique: a direct port of the Newton solve, a tabulated
or reduced detector, or a wave-digital formulation. It belongs to Milestone 2.

## 7. Questions for the operator in this note

1. **Approve §3's changes.** The adopted-model constant; scored C1–C6 under it, beside the
   block model; the write-up updates.
2. **The run-time gate.** Decided, 2026-12-16: under about 15 minutes, as in §3.1 item 4.
3. **P8's record.** Record the decision as "the circuit-model detector adopted: the
   detector half of the hybrid", or word it otherwise?
4. **Milestone 1.** Is the decision taken after the scored run, as §5 proposes?

## 8. Done when

- `ADOPTED_VARIANT` exists, and every scoring script reads it.
- C1–C6 are scored under the adopted model, beside the block model, and committed with
  their fingerprint.
- The write-up's documents are updated as in §3.2, with every figure checked by script
  against the committed reports.
- The Milestone 1 exit table is re-judged, and the §5 decision is put to the operator.

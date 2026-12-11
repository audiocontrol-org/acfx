# A-type encoder: the acfx research write-up — design

Status: approved by the operator (2026-12-11).
Parent: `2026-12-08-a-type-encoder-acfx-design.md` (the design record), §9 Milestone 1.

## 1. Intent

Finish Milestone 1 on the acfx side. The circuit research is done in audio-circuits
(sources, decision record, P1 transcription, refit, approved curves C1-C6, vendored at
`tests/fixtures/a-type-encoder/reference/`). What is still missing is the write-up that
says **how acfx turns that circuit into DSP**, so Milestone 2 can be built from a written
basis instead of making the structural choices inside the code.

The design record names its content (§9, item 1): block diagram, maths, parameter
provenance table, validation method. Several other sections defer decisions to "the
research"; this write-up is where the DSP-side ones are made or proposed.

**Who it is for.** The Milestone 2 builder (an engineer who has not read audio-circuits),
the operator who approves proposals in it, and later the Milestone 4 validation report,
which cites it.

## 2. Goals, non-goals, anti-goals

**Goals**

- A builder can plan Milestone 2 from the write-up alone plus the vendored fixtures.
- Every DSP parameter is traced to a circuit part or a fitted value, with its §5.3
  evidence class.
- Every C1-C6 check is specified so acfx measures exactly what the fixture measured.
- The §11 Milestone 1 exit criteria are met: the architecture is understood well enough to
  prototype; known uncertainties are documented; reference behaviour and validation
  targets are defined.

**Non-goals**

- No code. Labs, primitives, effect, CLI and tests are Milestone 2.
- No re-doing of audio-circuits research. Bibliography, circuit analysis, historical
  modification analysis and the decision record are cited from audio-circuits by commit,
  not copied.

**Anti-goals**

- A reference that checks itself: no DSP parameter may be fitted to the C1-C6 fixtures it
  is later tested against. Fitting targets must be independent of the acceptance curves,
  or the write-up must say plainly which checks become reconstruction agreement only.
- Silent promotion of Estimated values (§5.3).
- Reproducing copyrighted material. Citations only (title, revision, page), as in
  audio-circuits.

## 3. Approaches (operator chose: block model)

| | Approach | Trade-off |
|---|---|---|
| **Chosen** | **Block model.** Per band: a band filter derived from the card's component values, a detector/rectifier with the circuit's attack and release, a gain law matched to the card's simulated behaviour, summed into the direct path. | Cheap, real-time safe, zero latency, maps one-to-one onto the four labs §6 names. The FET gain element is matched, not simulated, so its behaviour is only as good as the matching. |
| Rejected | Circuit-level model (WDF/MNA of the card with acfx's own solvers). | Closest to the circuit, but heavy, hard to keep at zero latency, and largely re-runs what ngspice already does in audio-circuits. |
| Rejected | Hybrid: block filters and summing, circuit model only for detector and FET stage. | Puts the non-linear part in a solver, with most of the circuit-level cost for the hardest part. Kept as the fallback if the block gain law cannot meet C3-C6. |

## 4. What the write-up contains

Location: `docs/a-type-encoder/research/`, several files, each within the 300-500 line
rule. A `README.md` indexes them and states the audio-circuits commit everything cites.

1. **Block diagram.** Input, the direct path, the four band paths (filter → gain element
   → limiter → mixing resistor), the detector and rectifier loop of each band, the common
   summing node, output. Drawn as a diagram in the document (Mermaid or ASCII), with each
   block labelled by the CAT22 vocabulary blocks (`docs/cat22/transcription.md`,
   "Vocabulary blocks") and the acfx lab that will implement it.
2. **Maths.** For each block, the continuous-time model and its discretisation:
   - band filters: transfer functions derived from the transcribed values, and the
     realisation (§11 leaves the technique to the builder; it must preserve phase well
     enough for C2's ±3 deg / ±2 deg);
   - detector and rectifier: the CAT22 detector senses a mix of the compressor's input
     (Rn26) and output (Rn25), so the band is a loop, not a plain feed-forward compressor.
     The maths must state how that loop is resolved at zero latency;
   - the non-linear integrator (Rn40 with Dn06-Dn08, Cn06) that sets attack and release,
     per band (Cn06 differs by band);
   - the gain law: the static curve and how it is obtained;
   - the limiter (Dn00-Dn01) and the summation, including the summing-node rise the §5a
     off rule keeps;
   - the band-off rule and the studio trick, as decided in the decision record (operator
     decisions 4 and 5).
3. **Parameter provenance table.** One row per DSP parameter: name, value, unit, circuit
   source (designators), evidence class, and how obtained (Documented, Derived by formula,
   Simulated from the refit card, Fitted, Estimated).
4. **Validation method.** For each of C1-C6, the acfx measurement that matches the
   fixture's definition: stimulus, level reference, which configuration (stock, studio
   trick, other band combinations), the measured quantity, and the approved tolerance.
   C6 replicates the per-cycle envelope (one AC RMS value per whole cycle, cycles aligned
   to the step, t10/t90 from the first whole cycle after the step to the mean of the last
   20 cycles, the partner rule). The write-up locks the same stimulus boundary (step on
   a cycle boundary), the cycle-midpoint convention and the linear interpolation of
   crossings. Two rules from the third-party re-review of the reference-curves plan
   (audio-circuits `ec05f2e0`) are part of the C6 method:
   - **Missing-result rule.** Every non-null nominal afterDrive cell in C6 is an
     eligible target and must get an acfx result. An acfx run that yields no comparable
     crossing (overshoot, no measurable final change, unresolved partner) is reported as
     a mismatch, never dropped. Nominal cells that are null in the fixture are reported
     separately as excluded, with their reason. The Milestone 2 plan includes a test of
     this case on the reading side.
   - **Coverage and errors in cycles.** The C6 report gives eligible-cell counts by step
     direction (away, back) and each error both in percent and in cycles of the test
     frequency. A sparse pass, or a pass on a crossing under one cycle (where ±10% is a
     fraction of a cycle), is visible as such; the ±10% tolerance itself is unchanged.

   Also: the §9.7 targets the curves do not cover (direct
   path unity, block-size independence) and how each is tested.
5. **Calibration.** The default reference level, justified (§6.4 of the input spec; the
   design record's −18 dBFS RMS is the prototype default only). This depends on U37 (pin
   10 volts against Dolby Level), so the write-up proposes a relation and the operator
   approves it or keeps U37 open with the default labelled Estimated.
6. **Open questions (DSP side).** Listed with ids, each with what it blocks and what would
   close it, in the same form as `docs/cat22/unresolved*.md`. Circuit questions stay in
   audio-circuits and are cited by id.

## 5. Proposals the write-up makes for the operator

The write-up proposes; the operator approves (audio-circuits rule, design record §4):

- the gain-law derivation and which data it is fitted to (anti-goal above);
- the calibration relation (U37);
- any validation-class downgrade (a check that can only be reconstruction agreement);
- the direct/correction-path relative phase tolerance, if C2 does not already cover what
  §4 asks for. The write-up says whether it does.

## 5b. Where the gain law comes from (operator decision, 2026-12-11)

**From a new audio-circuits simulation of the gain stage alone.** A static sweep of each
band's FET gain stage (the "gain element" vocabulary block, with the refit's fitted AOT
values and SPF321 model), driven open-loop: control-line voltage against attenuation, at
the levels and frequencies the block model needs. The block model's gain law is fitted to
that sweep and to nothing else.

- **Why independent.** C3-C6 then test what the fit did not touch: the detector and
  rectifier loop, the integrator timing, the band filters, the limiter and the summing.
  They stay agreement checks, not fit residuals.
- **Who does what.** audio-circuits plans and runs the sweep under its own rules
  (operator approves its acceptance criteria there) and generates it as a fixture with
  the same provenance fields as C1-C6. acfx vendors it beside them, marked as fitting
  data, never as an acceptance curve.
- **Order.** The write-up's other sections do not wait. The gain-law section and the
  C3-C6 plausibility check wait on the vendored sweep.

Rejected: a hand-derived formula (independent, but error-prone for a non-linear stage
inside a capacitor network); fitting to C3 (C3-C5 become fit residuals).

## 5a. Calls made after the builder check (operator may override)

- **Computation is allowed.** "No code" means no product code. The write-up may rest on
  analysis scripts (filter derivation, phase check against C2, gain-law derivation, a
  plausibility check of the block gain law against C3-C6). They are TypeScript in strict
  mode (acfx rule for JS-runtime code), committed under `tools/a-type-encoder-research/`,
  and each result the write-up quotes names the script and commit that produced it. If
  the plausibility check shows the block gain law cannot meet C3-C6, the write-up says
  so and the hybrid fallback goes to the operator now, not after Milestone 2.
- **A check against data the DSP was fitted to is a "fit residual".** All fixtures are
  already Reconstruction agreement (§4 of the design record), so a downgrade within that
  class needs its own name. A fit residual is reported, but it counts toward no
  agreement claim in the Milestone 4 report and does not satisfy a §9.7 target by
  itself.
- **Test level scale is separate from plugin calibration.** The tests drive the DSP at a
  fixed, declared scale (one stated full-scale value in volts at pin 10), so C1-C6 can be
  checked whether or not U37 closes. The plugin's default reference level in dBFS is the
  calibration question (§4 item 5), and only it waits on U37.

## 6. Left to the builder of the write-up

- File split inside `docs/a-type-encoder/research/` and diagram format.
- Which acfx primitives are reused (`core/primitives/dynamics/{envelope-follower,
  gain-computer}.h`, `core/primitives/filters/svf-primitive.h`) and which are new.
- Filter realisation technique, justified against C2.
- The concrete loop-resolution technique for the detector.

## 7. Done when

- The write-up is committed on `feature/dolby-a-encoder`.
- A fresh reviewer, given only the write-up and the fixtures, can say how they would
  build each lab and measure each curve.
- The operator approves its proposals (§5) or records them as open.

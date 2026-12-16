# A-type encoder: adopting the working model and building it in C++ — design

Status: **approved by the operator, 2026-12-16, with the recommendations**:
- §5 question 1: the scope in §3 is approved.
- §5 question 2: Milestone 1 closes now with the gaps stated as known exceptions (option (b)), and the C++ lab starts Milestone 2.
- §5 question 3: P8 is recorded as "the circuit-model detector adopted (the detector half of the hybrid); the FET stage stays the block gain law".

**Correction, approved by the operator 2026-12-16 (after the plan review).** §3.1 assumed `core/primitives/circuit/` provides the diode and BJT models and needs only small extensions. It does not: core has no BJT, its `Diode` lacks the recombination term, series resistance and reverse limiting, its Newton solver and integrator have no trial/undo step, and it has no controlled source. The operator chose:
- the lab carries its own detector solver (the reference's 13-unknown dense system, with scaled partial pivoting), as `core/labs/component-abstractions`, `diode-clippers` and `opamp-stages` already do; only the diode and transistor laws (and junction limiting) go into the shared primitives;
- the linear, time-invariant summing networks use generated discrete coefficients;
- the work is split into two plans: A (reference data, the C++ lab, equivalence with the TypeScript model, with the speed check first) and B (the C1–C6 scoring runner, the scored run, the write-up).

## 1. Intent

On 2026-12-16 the operator ruled that a residual of a few tenths of a dB in band 2 is close
enough. They adopted `gain-corrected-exponential-all-with-elements` as the working model for
the encoder, recorded under A1 in `docs/a-type-encoder/research/open-questions.md` (3de7032).

The same day the operator decided three more things:

- **Language.** The encoder's DSP code is C++, in acfx's platform-independent core.
- **The TypeScript tool.** `tools/a-type-encoder-research` becomes the reference only. It is
  not extended further. The C++ code is built from it and checked against it, and its
  reports stay as the research record.
- **Run time.** A scoring run takes under about 15 minutes. In the operator's words: "A
  multi-hour test suite is not useful."

This note sets out what is built, how it is checked against the reference and against the
card, and what stays the operator's decision. Nothing is built until the operator approves
this note.

## 2. What the adopted model is

- **Filters, summing and the gain law (FET stage).** These are the block model's: the
  filters as in `filters.md` and `block-model.md`, and the gain law in the adopted form
  approved under P1 (`gain-law.md`).
- **The detector.** A circuit model in place of the block model's detector. It has:
  - Qn07's finite-gain correction (A2), −0.97 dB, which R1 of the detector-stages
    comparison supports;
  - every detector diode exponential: the rectifier, the pre-integrator pair and the
    integrator diodes;
  - the four elements:
    - the control-line leak (Rn10, Rn11∥Rn12);
    - Qn09 as a transistor with its base current (the BC169 stand-in);
    - the anode-bias path (Rn33/Rn34 through Cn08/Cn09), with the rectifier in
      configuration 3.
  - the detector's own rest, solved per band and mapped onto `baselineControlV` as before
    (A3).
- **Known limits.** These remain omissions. They are not defects to fix in this step:
  - Qn09's collector side. The Early effect is unsized, because card-values has no collector
    node.
  - Cn06's return through Qn06's emitter.
  - The stand-in device models: BC169, and the SFD108 for Dn07.

## 3. What is built

The encoder follows acfx's usual path: lab, then primitives, then effect (design record §9,
Milestone 2). This note covers the **lab** and the **checks**. The effect, the plugin target
and the UI follow in their own plans.

### 3.1 The C++ lab (`core/labs/a-type-encoder/`)

- **One implementation, the adopted model.** It covers the filters, summing, the gain law
  and the circuit-model detector, as in §2. The other eleven variants stay in TypeScript as
  sensitivities. None is ported.
- **Reuse before writing.** The detector is built on `core/primitives/circuit/`, which
  provides:
  - the MNA stamps, the Newton solver and the trapezoidal integration;
  - the diode and BJT models, extended where the adopted model needs them: Gummel–Poon
    forward DC with the ISE/NE base term, and the junction limiting.

  The filters use the existing filter primitives where they fit. Anything new lands as a
  primitive in the category it belongs to, following the primitives README's "inhabit
  before creating" rule.
- **Parameters.** These come from the same vendored sources the TypeScript uses: card-values
  and the gain-stage fit. Nothing is copied by hand. If generated tables are needed, they
  are produced by script from the vendored data, and a test checks them.
- **Real-time rules from the start.** `process()` does no heap allocation and takes no
  locks. The Newton work buffers are sized at prepare time. An allocation test is included,
  like `compressor-no-allocation-test`.
- **Platform independence.** The lab knows nothing of JUCE or the boards.

### 3.2 Checked against the reference (the TypeScript model)

- **Equivalence tests.** The C++ lab and the TypeScript adopted model are driven with the
  same inputs:
  - sine bursts per band at the C3 levels;
  - the detector-stages replay inputs;
  - a step.

  Their outputs must agree within a stated tolerance. The tolerance is proposed in the
  plan, with its reason, and goes to the operator for approval. Bit-identity is not
  expected across languages and libm versions (see the memory note on platform ulps).
- **Reference data.** This is generated once by a TypeScript script and committed as a
  fixture, with the model fingerprint it came from. The C++ tests read the fixture. They
  never run TypeScript.

### 3.3 Scored against the card (C1–C6) in C++

- **A C++ scoring runner.** It applies each criterion's approved tolerance, coverage rule and
  missing-result rule (`validation-method.md`) to the vendored C1–C6 fixtures. It is a test
  target or a small tool under `tests/` or `tools/`; the plan settles which.
- **Under about 15 minutes.** The independent cells (each C3 and C4 cell, each C6 record) run
  across the machine's cores.
  - The run is benchmarked on a sample first.
  - If the projection is over 15 minutes, nothing long is run: the projection and its cause
    go to the operator.
- **The record.** The scores are committed as a report beside the TypeScript block model's
  scored results, which stay as the historical baseline. **Nothing is tuned:** no parameter
  is fitted to C1–C6 or to the card's control voltage.

### 3.4 The TypeScript tool and the write-up

- **The tool is frozen as the reference.** Its README says so. Its existing reports and
  tests stay. The fixture script of §3.2 is the only addition.
- **The write-up** (`docs/a-type-encoder/research/`):
  - `detector.md` and `block-model.md` name the adopted detector as the working model;
  - `README.md` records P8 as decided (§5, question 3);
  - `plausibility.md` points to the C++ scores;
  - every figure is checked by script against the committed reports.

## 4. What the scores are expected to show

| Criterion | Block model (scored, TypeScript) | Adopted model (TypeScript sensitivity runs so far) |
|---|---|---|
| C1 | passes (93 of 93) | not yet run as scored |
| C2 | fails for the studio trick (45 of 51) | not yet run; adoption does not change the filters, so expected as before |
| C3 | fails (stock: 232 of 568 failing) | stock: 73 of 568 failing; 2 of 497 within the band limit; mean error still negative |
| C4 | fails (201 of 310) | never run under any variant |
| C5 | passes (62 of 62) | not yet run as scored |
| C6 | fails (2 of 18 at 48 kHz) | fails under every variant |

C3 and C6 are expected to fail with fewer failures than the block model. C2 is expected to
fail as before. The C++ scored run settles all six.

## 5. Questions for the operator

1. **Approve the scope in §3.** That is the C++ lab of the adopted model on the existing
   circuit primitives, the equivalence tests against the TypeScript reference, and the C++
   C1–C6 scoring runner under 15 minutes. The effect, the plugin and the UI are left to
   later plans.
2. **Milestone 1.** As written, it closes only when C2–C4 and C6 agree. The options:
   - **(a)** Keep it open, and work on the failing criteria after the C++ scores are in.
   - **(b)** Close it now with the gaps stated as known exceptions. Building the C++ lab is
     then the start of Milestone 2.
   - **(c)** Decide after the C++ scores are in.

   **Recommendation: (b).** You've accepted the band 2 residual, and the C++ work is needed
   whichever way the scores fall. The scores then decide what Milestone 2's fidelity work
   targets, not whether the lab is built.
3. **P8's record.** Record it as "the circuit-model detector adopted (the detector half of
   the hybrid); the FET stage stays the block gain law", or word it otherwise?

## 6. Done when

- `core/labs/a-type-encoder/` implements the adopted model, real-time safe, with its
  allocation test.
- The equivalence tests pass against the committed TypeScript reference fixture, within the
  operator-approved tolerance.
- The C++ C1–C6 scores are committed as a report from a run under about 15 minutes.
- The TypeScript tool is marked as the reference, and the write-up is updated as in §3.4.

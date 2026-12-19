# Real-time feasibility prototypes (2026-12-16)

These are the prototypes of the real-time feasibility investigation recorded in
`docs/superpowers/specs/2026-12-16-a-type-encoder-real-time-encoder-design.md` §3. They are kept as the
input to `docs/superpowers/plans/2026-12-16-a-type-encoder-real-time-engine.md`.

They are **not built and not maintained**. They are a starting point, not a specification: the engine in
`core/labs/a-type-encoder/` is the deliverable, and the plan and design govern it.

- `r6x.h`: the R6x formulation. Six node unknowns with the loop's line joined in; d1, d2 and vbe kept as
  limited junction state; a trust region on the line; strings from tables.
- `r6.h`: the string tables (`StringTable`, `StringTables`) that `r6x.h` includes, and the R6 candidate
  (globally damped), which cycled on loud transients.
- `joint.h`: the joint 13×13 candidate (the lab's system plus the loop column); `enc.cpp` includes it.
- `enc.cpp`: the whole-encoder comparison against `lab::Encoder` at 48, 64 and 320 kHz.
- `bench.h`: the inputs (the fixture bursts, the stress set) and per-sample timing.
- `ranges.cpp`: the lab's junction and string voltage extents over the burst and stress sets.

They were compiled by hand against `core/` and `tests/` with
`g++ -O2 -std=c++20 -ffp-contract=off -I core -I tests -isystem <nlohmann include>`
and `-DFIXTURE="<path to the adopted-model reference fixture>"`.

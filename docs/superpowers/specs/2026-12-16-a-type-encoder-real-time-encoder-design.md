# A-type encoder: the real-time encoder — design record

**Status:** in progress — decisions recorded, feasibility investigation running; the design follows its findings.

## Context

Plan A (`docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md`) built the adopted model as an exact C++ lab (`core/labs/a-type-encoder/`): bit-identical to the TypeScript reference with WARM off, within the measured-floor tolerances with WARM on, allocation-free. It costs 9.64 µs per band-sample, about 185% of one core for the four-band encoder at 48 kHz (3.66 loop evaluations per sample on average, each a 13-unknown Newton solve). Plan B scored it (`docs/a-type-encoder/research/data/adopted-model-scores.txt`): C1, C3, C4, C5 pass under P9; C2 and C6 fail. The speed-up investigation (plan A notes before Task 10) found tuning buys under 2× and real time needs a 5–10× reformulation.

## Operator decisions (2026-12-16)

1. **Real-time target:** the whole four-band encoder at ≤ 50% of one core at 44.1 and 48 kHz, including every loop trial, with a worst-case single-sample check. At 96 and 192 kHz the encoder must stay real time (< 100% of one core), with its cost reported. 44.1 kHz support requires generating its tables.
2. **Fidelity against the exact lab (the reference):** a fixed small bound far below what any card test can see — of the order of 0.01 dB in level and 0.05° in phase on every recorded run — and the C1–C6 scores must come out unchanged. Approximations (for example tabulated diode laws) are admissible within that bound. The exact figures are set in this design.
3. **Approach:** measure first — prototype the candidate formulations in scratch, measuring speed and difference from the lab, then write the design around what works.

## Candidates under investigation

- Joint solve of the compressor loop and the detector (one Newton solve per sample instead of ~3.7 nested ones).
- Reduced formulation: closed-form (Lambert-W / Wright omega) or tabulated diode-string laws, Newton on the 6 node voltages only.
- Vectorising the four bands (same structure) with SIMD.
- Combinations, and anything the investigation finds.

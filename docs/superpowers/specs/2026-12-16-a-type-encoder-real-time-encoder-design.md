# A-type encoder: the real-time encoder engine — design record

**Status:** approved by the operator, 2026-12-16.

## 1. Context

Plan A (`docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md`) built the adopted model as an exact C++ lab
(`core/labs/a-type-encoder/`). With WARM off it is bit-identical to the TypeScript reference; with WARM on it is within
the measured-floor tolerances. It allocates nothing. It costs 9.64 µs per band-sample, about 160–185% of one core for
the four-band encoder at 48 kHz: 3.66 loop evaluations per sample on average, each a 13-unknown Newton solve.

Plan B scored it (`docs/a-type-encoder/research/data/adopted-model-scores.txt`): C1, C3, C4 and C5 pass under P9, and
C2 and C6 fail. Plan A's speed-up investigation found that tuning buys under 2× and that real time needs a 5–10×
reformulation. This design is that reformulation. The lab stays unchanged as its exact reference.

## 2. Operator decisions (2026-12-16)

1. **Real-time target.**
   - At 44.1 and 48 kHz: the whole four-band encoder at ≤ 50% of one core, including every solver iteration.
   - At 96 and 192 kHz: real time (< 100% of one core), with the cost reported.
   - Worst case: see 6.
2. **Fidelity against the exact lab:**
   - a fixed bound far below anything a card test can see, of the order of 0.01 dB in level and 0.05° in phase, on
     every recorded run;
   - C1–C6 must come out unchanged;
   - approximations such as tabulated laws are admissible within that bound.
3. **Approach:** measure first. The feasibility investigation (§3) came before this design.
4. **192 kHz:** scalar code first, then measure at true 96 and 192 kHz, on Apple Silicon too if the operator can run
   it. An AVX2 path is added only if 192 kHz still misses.
5. **Table range:** each diode-string table is sized from the circuit's supply rails. Beyond the range the exact law is
   evaluated by a small solve: a documented and tested part of the method, never a silent extrapolation. The encoder
   never fails because an input is loud, within the stated input range (amended by the operator, 2026-12-16; §5a).
   - Amended by the operator (2026-12-16, after Task 7's re-gate): two resolutions. The fine table is 5 mV over ±40 V
     (the rail sizing rule). A coarse table on each side runs from ±40 V out to ±700 V, at a spacing chosen so the
     measured interpolation error stays within plan Task 2's target (1e-6 relative, with the stated absolute floor).
   - The outer spacing is 0.5 V; its measured error is about 1e-12 relative (plan Task 2).
   - Beyond ±700 V the exact law runs, counted.
6. **Worst case:** the worst block of 32 samples must fit within 50% of its time budget at 44.1 and 48 kHz, and within
   100% at 96 and 192 kHz. The guaranteed worst single sample is reported. The iteration cap fails with a stated
   reason, under decision 7 of plan A, and never runs on.
   - Amended by the operator (2026-12-16, after Task 7's re-gate): this worst-block budget applies to material up to
     +15 dBV, which is the card's top characterised level plus 5.5 dB.
   - From above +15 dBV to the input range's edge, the engine must stay real time at every rate: every block ≤ 100%
     of its budget.
   - The mean and loudest-case targets keep their shares. "Loudest case" means the loudest material up to +15 dBV.
   - Above-+15 dBV extremes are reported separately against the 100% rule.
   - Amended again by the operator (2026-12-16, after the second re-gate): a **real-time ceiling** replaces the
     above-+15 dBV rule. For each rate and build, the benchmark measures the highest input level at which every
     32-sample block stays ≤ 100% of its budget (median of 5).
     - The inputs are sines at the octave points and the edge frequencies, each an onset from silence, in 1 dB
       steps.
     - The ceiling is reported and pinned by a skip-by-default test. The test checks that the measured ceiling is
       not lower than the recorded figure minus 1 dB.
     - Above the ceiling the engine stays correct (Task 6's robustness), just not real time.
     - The core effect must map digital full scale below the ceiling, with margin.
     - The ≤ +15 dBV targets stand unchanged.
7. **Scope:** the engine only, in the lab. The core effect (parameters, presets, reference-level mapping, plugin
   hookup) is its own design next, with this engine as its input.

## 3. The feasibility investigation (scratch, 2026-12-16)

These were measured on a Ryzen 3 3100 against the lab: the 24 fixture bursts, a stress set (+9.5 dBV bursts at 5 kHz
and 15 kHz per band, and a −50 → +9.5 dBV step), and whole-encoder tone bursts (100 Hz–15 kHz, −50 to +9.5 dBV) plus
the fixture step. The fidelity measure ε is max|Δy| / peak(y_lab).

| Candidate | µs per band-sample | Robustness | Fidelity |
|---|---|---|---|
| Lab (reference) | ~10 | all ok | — |
| Joint solve: the lab's 13×13 plus the loop column | 5.2–6.6 | all ok at tol 1e-10 | ε 6e-12 |
| R6: 6 node unknowns, tabulated strings, global damping | 1.41 | **2 failures** (cycling on loud transients) | — |
| R9: 9×9, junction unknowns limited | 2.12 | all ok | ε 1.4e-10 |
| **R6x** (§4) | 1.0–1.5 | **all ok** | ε 1.4e-10–2.6e-10 |
| SIMD (AVX2, micro-kernel only) | ×1.7 net, lane occupancy 0.62 | — | — |

- **SIMD:** 2-wide vectors (SSE2; NEON is the same width) ran slower than scalar.
- **Whole encoder with R6x, scalar:**
  - 48 kHz: 20% of a core on average, 39% on the loudest 15 kHz case;
  - 64 kHz: 26% on average, 53% on the loudest case;
  - 320 kHz: 98% on average, 147% on the loudest case;
  - every run ok, with pin 4 within 2.3e-9 dB and 1.5e-8° of the lab.
- **Projected, interpolated from 64 and 320 kHz:** 96 kHz about 72% and 192 kHz about 110% on loud high-frequency
  material. Hence decision 4.
- **Range finding:** the attack string reached 23.3 V in the encoder (48 kHz, 15 kHz, +9.5 dBV), past the 15.3 V seen
  in the lab's own tests. Hence decision 5.

The scratch prototypes are in `/tmp/claude-1000/s/999805154660/scratchpad/realtime/` (`r6x.h`, `enc.cpp`). They are
input to the plan, not a deliverable.

## 4. The formulation (R6x)

- **The same circuit and the same equations as the lab.** These are the rows of design §2 of the working-model design,
  including every element of the adopted detector. It is the same trapezoidal step, at the same capacitors and the same
  sample rate as the encoder, with no oversampling.
- **Strings as tabulated one-port laws.** The pre-string, attack string and release string are each a diode string with
  Rs, whose current is an implicit function of its terminal voltage.
  - Each law is tabulated once per process, read-only and shared, like plan A's `LimiterTables`.
  - The tables use cubic Hermite interpolation (value and derivative), at a spacing chosen so that the tabulation error
    is under 1% of the fidelity bound. The investigation measured ε 2.6e-10 at 2 mV, about 390 KB for all three.
  - Each range comes from the supply rails, with the derivation recorded.
  - Beyond the range the exact law is evaluated by the existing inner solve (`seriesCurrent`) (decision 5). Every such
    evaluation is counted in the stats.
- **A reduced Newton system.** The unknowns are the six node voltages, with the loop's line as a joint unknown instead
  of an outer bracket. The junction voltages are kept as state and limited one by one (pnjlim, as in the lab). Each
  iteration is a 6×6 solve in a fixed pivot order, with that order's conditioning checked over the stress set.
- **A trust region on the line.** The allowed step halves whenever the step reverses: on a reversal larger than 1 mV
  the allowed line step becomes ½·|proposed step|, otherwise the allowance doubles (review, 2026-12-16). Without it the
  investigation's prototypes cycled (R6 above); the implemented engine converges on the fixture bursts without it, so
  plan Task 6 runs every case with and without it, and keeping it is the operator's call on that data.
  - **Kept (operator, 2026-12-16)**, as implemented: allowed = ½·|proposed step| on a reversal. Task 6's first run
    found 47 failures without it, including a fixture burst.
- **Corner snapping (operator, 2026-12-16, after the robustness investigation).** The loop law's slope jumps where
  an attenuator FET pinches off: 1 − Vgs/Vp = 0, at Vc = (Vp + sourceVolts)/gateScale per FET. For bands 3 and 4 the
  slope jumps from 0 to about −3.5 /V at the first corner, and to about −22 /V at the second. Newton cycled across
  these corners, and the trust region damps such a cycle without contracting it.
  - The corners are computed once at prepare from the band's constants, as absolute lines, ascending.
  - A line step (after the trust region) that would cross a corner is scaled whole to land on it. Of two crossed
    corners it lands on the lower, Qn01's in every band. That is the rule the investigation measured; landing on the
    nearer instead leaves one case at the cap (44.1 kHz band 4, −30 dBV 20.48 kHz, measured). A start on a corner
    (within 1e-12 V) may leave it. A snapped step counts as limited, so it is never the converging step.
  - The investigation, over Task 6's whole set at four rates with the extension of §5a: 0 failures, against 3 for the
    trust region alone, with fidelity unchanged (ε 2.31e-8, control ratio 1.85e-4) and mean iterations 3.39. The
    candidates it rejected: the guard halving the allowance (20 failures), Armijo backtracking on a scaled residual
    merit (48), Levenberg–Marquardt (184), a line predictor (20 to 841), and step-splitting, which removed the
    failures but broke decision 2 (ε 0.22 to 0.42), since a sub-stepped trapezoidal step is a different
    discretisation. The scratch record is in `/tmp/claude-1000/s/999805154660/scratchpad/robust/`.
- **Convergence:** a step tolerance of 1e-7 V. The investigation found the fidelity unchanged between 1e-7 and 1e-10,
  at 3.76 against 4.47 iterations. The cap is 100 iterations, against an observed maximum of 25.
  - Hitting the cap is a failure under plan A's decision 7: recorded by value, with quiet NaN on every output.
  - There is no second solver method. **Amended (operator, 2026-12-16, after Task 9's stop): one documented rescue,
    §4b.**
- **Real-time rules:** no allocation, locks or throws on the per-sample path. Block processing takes any length of
  host buffer.

## 4a. The AVX2 four-band path (operator, 2026-12-16)

The lanes are the four bands, solved in lockstep per sample.
- Each lane has its own convergence mask: a converged or failed lane stops changing.
- Each lane has its own corner snapping, trust region, junction limiting and decision-7 failure record, kept by
  value.
- The scalar path stays the reference, and it is the path on every other machine.
- The engine has its own vector exp; glibc's libmvec is Linux-only.
  - Its accuracy is tested over the full argument range used, against std::exp.
  - Its bound is justified against decision 2.
  - The log appears only in the junction limiter's rare large-step branch, which is evaluated per lane by
    std::log, so no vector log is needed.
- Dispatch runs at prepare on the CPU's features (AVX2 and FMA), never per sample.
- Platform independence:
  - The vector code is compiled only for x86 with GCC or Clang. It sits in a header region under
    `#pragma GCC target("avx2,fma")` (Clang: `#pragma clang attribute`), so only the functions defined there use
    AVX2, and inline functions shared with the scalar path are never compiled for AVX2.
  - On MSVC and on ARM the region is absent. The availability query returns false, the scalar path runs, and a
    request for the vector path is refused at prepare with a stated reason.
  - The lab's -ffp-contract=off targets are unaffected: the vector code uses explicit FMA.
- Verification:
  - vector against scalar within decision 2's bound on Task 6's default set, and against the lab as Task 6 does;
  - decision 7 per lane;
  - no allocation, checked by Task 8's sentinel;
  - on machines without AVX2 the vector tests skip, saying so.

- The default path is automatic (operator, 2026-12-16): AVX2 where available, scalar otherwise. Tests can force
  either.

### The measured limits (operator, 2026-12-16; plan Task 7's re-gate)

These were measured on one CPU, an AMD Ryzen 3 3100 (Zen 2), with load 1.3–1.8 from other tenants.
- **192 kHz is not real time on this CPU class, even with AVX2.** The worst block is 129% of its budget, and the
  real-time ceiling is −27 dBV.
- **With AVX2 at 44.1, 48 and 96 kHz,** every ≤ +15 dBV target is met. Worst blocks are 44.9%, 43.7% and 79.9%.
- **The scalar path** is the path on machines without AVX2, including ARM and Apple Silicon, where it has not been
  measured. On this CPU it is real time at 44.1 and 48 kHz only.
  - Even there it misses the 50% worst-block budget: 76.9–87.1%.
  - At 96 and 192 kHz its worst blocks exceed their budgets.
- **The real-time ceilings,** in dBV at 44.1 / 48 / 96 / 192 kHz. They are pinned by the benchmark's ceiling test;
  "below −40" is under the search floor and is not pinned.
  - x86-64 scalar: +36 / +32 / −38 / below −40 (not pinned).
  - x86-64-v3 scalar: +37 / +33 / −36 / below −40 (not pinned).
  - x86-64 with AVX2 dispatch: +41 / +38 / +37 / −27.
  - These recorded figures come from the re-measurement after the review (2026-12-16): a whole-range scan on a quieter
    machine (load 1.1–1.6), before the rescue (§4b).
  - After the rescue (2026-12-16, load 1.2–1.4) both scalar builds read the same. The AVX2 dispatch read
    +42 / +39 / +38 / −28 on the pin test and +41 / +38 / +37 / −29 on the cost run's own scan, both within the
    pin's 1 dB. The recorded figures are kept.
- The core effect must map digital full scale below the ceiling of the path and rate it runs at, with margin.
- High-rate speed is a later step, informed by an Apple Silicon measurement when the operator can run one.

## 4b. The start rule and the one rescue (operator, 2026-12-16, after Task 9's stop)

Task 9's scored run stopped on an in-range failure: C3 stock 15 kHz −17 dBV, band 2, sample 8, at the cap. A finer
neighbourhood (13,938 onsets from rest, 9–20 kHz, −40 to +10 dBV, 44.1/48/96 kHz) found 85 such failures. The cause:
the full-wave rectifier hands conduction from one diode to the other between two samples, Newton's first step from
the committed solution sends the off diode the wrong way, and the solve falls into a limit cycle across the corners
(plan Task 9, diagnosis). The operator's decision: a better start, then a rescue.

- **The start rule.** When a rectifier diode's conduction switches between samples (or the trigger the measurements
  find), the reduced solve starts from a better guess of the junction states and the line. It is kept only if it
  reduces failures without hurting fidelity, iterations or the ≤ +15 dBV targets (measured on the neighbourhood and
  on Task 6's set).
- **The rescue: the one exception to "no second solver method".** When the reduced solve reaches its cap on a
  sample, that sample is re-solved from the committed state with the full 13-unknown joint system: the lab's
  equations with the line joined in as a column, the exact junction and string laws, the same trapezoidal step and
  discretisation (the investigation's `joint.h` is the prototype).
  - It has its own cap. If it fails too, that is decision 7's failure, by value.
  - Fidelity is unchanged, since the equations and the step are the same; on rescued samples the result must match
    the lab within decision 2.
  - Every rescue is counted in the stats. No allocation. Its worst-case cost is bounded and added to Task 7's
    guaranteed worst sample.
  - On the vector path a lane that reaches the cap drops to the scalar rescue for that sample (per lane, scalar code
    after vzeroupper, as before).

**Outcome (2026-12-16).**
- **The start rule: measured, not kept.** The candidate held the line at its committed value and solved the detector
  alone until it converged (at most 30 iterations), then released the line. Measured in scratch, against the
  neighbourhood scan and ordinary material (stock, 100 Hz to 15 kHz at −40 to +15 dBV, 0.25 s each, 44.1/48/96 kHz):

  | Trigger | Neighbourhood failures (of 85) | Mean iterations, ordinary material (44.1 / 48 / 96 kHz) |
  |---|---|---|
  | none (the engine) | 85 | 5.30 / 5.20 / 4.19 |
  | the first iteration limits any junction (fires on 25% of band-samples) | 12 | 5.75 / 5.60 / 4.45 |
  | the first iteration hits a rectifier's reverse floor (13%) | 63 | 5.58 / 5.45 / 4.32 |
  | always | 0 | (neighbourhood mean 9.21 against 7.63) |

  Each trigger reduces failures but raises the mean iterations (by 3–9%), against the operator's condition, while the
  rescue alone removes every failure; so the engine has no start rule.
- **The rescue** is `realtime-joint-rescue.h`, called in the compressor's `finishStep`, so both paths take it. The
  start's string internals are recovered exactly from the terminal voltages (the pair and the release from their
  series rows, the attack string by inversion and its series row). Its cap is 200 iterations
  (`RealtimeNewtonOptions::rescueMaxIterations`).

## 5. Sample rates and generated data

- **44.1, 96 and 192 kHz** filter and summing tables are generated by plan A's generator scripts
  (`tools/a-type-encoder-research/scripts/cpp-reference-*.ts`), with the same stamps and `--check`. 48, 64 and 320 kHz
  remain.
- **The detector, the gain stage, the limiter and the string tables do not depend on the rate.**
- **Lab reference at the new rates.** The lab itself gains the new rates through the same headers, so that the lab
  (the reference) can run at 44.1, 96 and 192 kHz. Equivalence at those rates is lab against engine; the TypeScript
  fixture exists only at 48 kHz.

## 5a. The input range (operator, 2026-12-16)

- **The engine has a defined input range.** It runs up to the pin-10 level at which the limiter drive reaches the end
  of the limiter table: |Vth| = 264.75 V, the drive at the table's 0.8 V node, the same in every band.
- **Beyond it is a recorded failure.** It is decision 7's `limiterDriveBeyondTable`, recorded by value, as in the lab.
- **Amended (operator, 2026-12-16, after Task 6's first run): the failure is judged on the converged drive.** Task 6
  found that the table's end was reached only at intermediate Newton iterates. Each sample's first iterate starts
  at the previous line, where the attenuator is still open, while the converged drives stayed near 1 V. So:
  - beyond the table's end, intermediate iterates use a defined extension of the limiter law, which only steers the
    solver. It is the table's last segment continued linearly, v(s) = sign(s)·(v_T + g_T·(|s| − T)), with T the
    table's top drive, v_T its node voltage and g_T the last segment's slope. That makes it continuous in value and
    slope at the table's end, and strictly increasing;
  - a decision-7 failure is recorded only if the converged drive is beyond the table. Converged results within the
    table are unchanged;
  - the engine's input range then follows the circuit, and is restated from measured converged drives (below). The lab
    keeps its own behaviour: its loop's trials still fail beyond the table.
- **The input range restated (operator, 2026-12-16): at least +60 dBV, judged on the converged drive.** This was
  measured with the engine as adopted (corner snapping, the current guard, the extension). The inputs were sines from
  silence for 0.1 s at the octave points 20 Hz–20.48 kHz and each band's edge frequency (the table below), into each
  band's compressor through the lab's own filters, at 44.1, 48, 96 and 192 kHz:
  - from +10 to +60 dBV in 2 dB steps: no failure in any band at any rate. The largest converged |drive| is 155.6 V,
    from band 4 at 44.1 kHz, 16.9 kHz, +60 dBV. That leaves a **margin of 4.6 dB** to the table's top, 264.75 V.
    Elsewhere: band 4 at 48 kHz 147.2 V; band 2 87.2 V; band 3 at most 74.4 V; band 1 45.8 V;
  - (review, 2026-12-16) in Task 6's 48 kHz edge cases the largest converged drive is 246.5 V, 0.6 dB under the
    table's top;
  - from +60 to +90 dBV in 1 dB steps, the first converged drive beyond the table:

| Rate | Band 1 | Band 2 | Band 3 | Band 4 | Whole encoder |
|---|---|---|---|---|---|
| 44.1 kHz | +76 (20 Hz) | +70 (160 Hz) | +72 (16.9 kHz) | +65 (16.9 kHz) | +65 |
| 48 kHz | +76 (20 Hz) | +70 (160 Hz) | +72 (20.48 kHz) | +66 (20.48 kHz) | +66 |
| 96 kHz | +76 (20 Hz) | +70 (160 Hz) | +74 (27.0 kHz) | +72 (27.0 kHz) | +70 |
| 192 kHz | +76 (20 Hz) | +70 (160 Hz) | +75 (10.2 kHz) | +74 (20.48 kHz) | +70 |

  - Over both scans the most iterations in any sample were 75 (band 4, 48 kHz, at +60 dBV), under the cap of 100.
  - Above the range a failure is recorded by value: for example, a +80 dBV sine at the whole encoder's edge frequency
    records `limiterDriveBeyondTable` within 4 samples at every rate (measured). The scratch scans are in
    `/tmp/claude-1000/s/999805154660/scratchpad/impl/` (`margin.cpp`, `edge2.cpp`).
  - These figures are for sines from silence. The caveats of "Not covered" below still apply to arbitrary waveforms.
  - **Beyond the range any recorded failure is acceptable (operator, 2026-12-16).** Decision 7 records it by value
    and every output is NaN after it, whatever its kind. Task 6's constructed case (stock, +80 dBV at the whole
    encoder's edge frequency) records `limiterDriveBeyondTable` in its band set at every rate. Band 4 alone at
    44.1 kHz on that input records `notConverged` at sample 4 (input 21.6 kV); this is accepted.
  - The sine derivation that follows is kept as the record of the first definition.
- **Mapping digital full scale safely inside the range** belongs to the core effect's design (decision 7, scope).
- **The derivation.**
  - The limiter's input is s = g0·M(A·x_band), with x_band = H_band(H_lp(pin10)).
  - The attenuator factor A is at most 1. It is exactly 1 at and below the baseline control voltage, checked over
    −5 to +10 V about it.
  - So the largest drive for a sustained sine is at the uncompressed onset, A = 1. The level is then
    top/(g0·max_f |H_lp·H_band·M|) as a peak, with the maximum taken from 10 Hz to 0.49·fs.
  - The whole encoder's range is the smallest over its bands. Each band's chain is independent of the others.
- **The derived edges** in dBV RMS, with the frequency of the largest gain. The headroom is measured above +9.5 dBV,
  the top of the card's characterised range (C3):

| Rate | Band 1 | Band 2 | Band 3 | Band 4 | Whole encoder | Headroom |
|---|---|---|---|---|---|---|
| 44.1 kHz | +26.8 (30 Hz) | +24.8 (102 Hz) | +21.8 (16.9 kHz) | +16.2 (16.9 kHz) | +16.2 | 6.7 dB |
| 48 kHz | +26.8 (30 Hz) | +24.8 (102 Hz) | +22.6 (20.4 kHz) | +16.8 (19.8 kHz) | +16.8 | 7.3 dB |
| 96 kHz | +26.8 (30 Hz) | +24.8 (102 Hz) | +24.4 (27.0 kHz) | +23.2 (26.1 kHz) | +23.2 | 13.7 dB |
| 192 kHz | +26.8 (30 Hz) | +24.8 (102 Hz) | +25.0 (26.8 kHz) | +24.8 (27.3 kHz) | +24.8 | 15.3 dB |

- **Measured against it (the engine, 48 kHz, sines from silence for 0.2 s, 0.5 dB steps).**
  - Band 4 at 19.75 kHz: the first failure is at +17.0 dBV, at sample 12. Band 4 alone and stock agree.
  - Band 3 at 20.35 kHz: the first failure is at +22.0 dBV, at sample 6. That is below the derived +22.6 because the
    filter's onset overshoots. It is still above the whole encoder's edge.
  - Bands 1 and 2 at their peak frequencies: no failure up to +50 dBV. The detector compresses before the low-frequency
    filters reach their steady state.
- **Not covered by the sine derivation.**
  - An arbitrary waveform of the same peak can reach the table sooner. The worst case is set by the chain's impulse
    response, not its frequency response.
  - With A held at 1, the bound is peak ≤ top/(g0·‖m∗h‖₁): 6.67 V peak for the whole encoder at 48 kHz. That is
    above the +9.5 dBV sine's 4.21 V.
  - With A varying, the loose product bound ‖m‖₁·‖h‖₁ gives 2.09 V.
  - Plan Task 6's stress set probes this at the edge.

## 6. Verification

1. **Fidelity (decision 2).** On every run of a comparison set, compare the engine with the lab:
   - Sample by sample: max|Δ| ≤ 8.7e-4 × peak(lab) on pin 4, pin 8, tp33 and each band's y. That is 0.05° of phase
     (8.73e-4 rad), which also bounds level to under 0.01 dB (1.15e-3).
   - Control voltages: max|Δ| ≤ the voltage whose gain effect through the attenuator's slope at the run's operating
     point is 0.01 dB.
   - The comparison set:
     - the fixture's bursts and step;
     - the investigation's whole-encoder tone bursts at every rate;
     - an enlarged stress set: +9.5 dBV and above-rail drives at 20 Hz–20 kHz per band and whole-encoder, level steps
       both ways, and silence ↔ maximum toggles.
2. **Scores (decision 2).** Plan B's runner scores the engine. Every C1–C6 cell's verdict and mismatch status must equal
   the lab's in `adopted-model-scores.txt`, with numeric differences reported. The runner gains an engine mode; its
   rules are unchanged.
3. **Robustness.** Every run of the comparison and stress sets is ok, with the iteration histogram and the count of
   out-of-table evaluations reported.
4. **Real time (decisions 1, 4 and 6).** A benchmark reports:
   - the mean, the loudest case and the worst 32-sample block, at 44.1, 48, 96 and 192 kHz, on this machine;
   - the guaranteed worst single sample, from the cap and the per-iteration cost.

   The pass conditions are decision 1's shares and decision 6's block budget. If 192 kHz misses on scalar code, stop and
   report with the AVX2 option (decision 4). An Apple Silicon measurement is included if the operator can run it.
5. **Safety.** Plan A's allocation sentinel test over the engine, including out-of-table evaluations and cap failures.
6. **Unit tests** with independent expectations:
   - the tables against `seriesCurrent` at each node and between nodes;
   - the range derivation;
   - the out-of-range exact path;
   - the 6×6 system's Jacobian against finite differences;
   - the trust region's behaviour;
   - the cap failure record.

## 7. Out of scope

- The core effect: parameters, presets, the reference-level mapping, float I/O conventions and plugin hookup (decision
  7).
- The AVX2 path, unless decision 4's measurement calls for it.
- Fidelity work on C2 and C6 against the card: the engine reproduces the lab, including its failures.
- The three known Linux test failures.

## 8. Risks

- **Heuristic robustness.** R6x relies on the trust region and on per-junction limiting, and the plain 6-unknown form
  cycled. The enlarged stress set is the guard; a failure there stops the plan for the operator.
- **Table range.** Sizing from the rails must cover every reachable state; the out-of-range path covers the rest at a
  higher cost, which is counted.
- **192 kHz:** see decision 4.
- **Platform differences.** Scalar speed on Apple Silicon and Windows has not been measured.

## 9. Outcome (2026-12-16)

- **Built as designed, with the amendments above.** R6x with the trust region, corner snapping, the limiter
  extension, two-resolution string tables, the AVX2 four-band path (default where available) and the one rescue
  (§4b). The lab README's "Real-time engine" section is the user-facing summary.
- **Fidelity (decision 2):** worst ε 2.311e-8 against 8.7e-4, worst control-voltage ratio 1.852e-4 against 1, over
  plan Task 6's whole set at 44.1, 48, 96 and 192 kHz, on both paths. The rescue changes neither: it solves the same
  equations at the same step, and it agrees with the lab within decision 2 on every rescued sample tested (the 85
  neighbourhood onsets, both paths).
- **Scores:** all 562 C1–C6 cells have the lab's verdicts and mismatch statuses, and equal printed values
  (`docs/a-type-encoder/research/data/realtime-engine-scores.txt`); one sample rescued; 63 s against 468 s.
- **Real time:** as recorded in §4a. With AVX2 the ≤ +15 dBV targets are met at 44.1, 48 and 96 kHz; 192 kHz is not
  real time on this CPU class; the scalar path is real time at 44.1 and 48 kHz only. The ceilings are pinned. The
  guaranteed worst sample, now including a rescue to its cap, is a bound far above a period (about 4.4 ms in the
  tables at 44.1 and 48 kHz); the measured blocks are the real-time evidence.
- **Robustness:** 0 failures inside the input range over the comparison, stress and scoring sets and a 13,938-onset
  neighbourhood scan of the scored cells; the 85 neighbourhood onsets (the rectifier's conduction handover) and the
  one scored sample are rescued. The start rule was measured and not kept (§4b).
- **Allocation:** none, on both paths at every rate, including the out-of-range path, forced cap failures and forced
  rescues.
- **Next:** the core effect design (§7's first item): parameters, presets, the reference-level mapping below the
  ceiling of the path and rate it runs at, float I/O and plugin hookup. High-rate speed waits on an Apple Silicon
  measurement.

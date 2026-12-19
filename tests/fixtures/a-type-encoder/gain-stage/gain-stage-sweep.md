# CAT22 gain-stage sweep: fixture and acceptance report

The gain-stage sweep of the refitted CAT22 card, as fitting data for the acfx encoder fit. Plan:
`docs/superpowers/plans/2026-12-11-cat22-gain-stage-sweep.md` (operator decisions 1-8, approved
2026-12-11). Everything here is Simulated, from models that include Estimated devices.

**Operator approval (2026-12-12).** The operator approved both fixtures, this report's acceptance
results and the departures listed below, at commit 98d5423a, for use as fitting data in acfx.

## The fixtures

| File | Content | Series | Rows |
| --- | --- | --- | --- |
| `circuits/cat22/reference/fixtures/gain-stage.json` | Sweep: gain from each band's stimulus node to its compressor output net, against forced control voltage and level | 7 (one per band and frequency) | 2152 |
| `circuits/cat22/reference/fixtures/gain-stage-range.json` | Range: small-signal gain at 1 kHz and the shunt FETs' Vgs, against forced control voltage | 4 (one per band) | 144 |

- Curve `gain-stage`, validation class "fitting data (not an acceptance curve)", no tolerances,
  variant `stock`.
- `measurementCommit` 61ef8ee1819a8a384836a1e56e82a6062b0f84d9: the launch commit of the run,
  carried by all 228 logs and all four range files. `writerCommit`
  e5d33ddaf3f8ce540356a0dd0f65937464b88081.
- **Levels** (inputDbv) are dBV RMS of the sine at each band's stimulus node (tp78, tp51, tp32,
  tp14), not at pin 10.
  - These fixtures do not record the transfer from pin 10 (the card input) to the stimulus node,
    which differs by band and frequency. So no pin-10 or Dolby Level figure can be derived from
    them, and a fitter needing card-input levels must obtain that transfer separately.
  - No committed artifact records it at the sweep frequencies. `transcription-simulated.md` gives
    only normalised worst-case deviations of tp78, tp32 and tp14 against the card input (none for
    tp51), not absolute gains. The card model can compute the transfer; no such run is recorded.
- The writer refuses two launch commits, and any log or range file whose measurement manifest
  differs from the current files. So the baseline AC gains it computes (below) use the run's model.
- The range series are in their own file. A range series and its band's 1 kHz sweep series carry
  the same variant and coordinates (`stock`, `{ band, frequencyHz: 1000 }`), and `validateFixture`
  refuses a fixture that holds the same variant and coordinates twice. `format.ts` is a
  measurement file, so changing it would break the run's manifest.

### Sweep columns

controlVolts, inputDbv, inputRms, outputRms, gainDb, attenuationDb, settled, relativeChange,
limiterPeakVolts, limiterActive, limiterSwingVolts, limiterAbsoluteActive, achievedControlVolts,
baselineSmallSignalGainDb.

- **attenuationDb** = baselineSmallSignalGainDb − gainDb (departure 4 below).
  - baselineSmallSignalGainDb is the small-signal AC gain of the forced deck at the band's
    baseline control voltage and the series frequency. The writer computes it (departure 5) and
    records it as a column, the same value in every row of a series.
  - At 1 kHz the writer also checks that it reproduces the range file's baseline point within
    1e-6 dB.
- **limiterActive** is the stop flag, on the swing: limiterSwingVolts = max |V − window mean| at the
  limiter test point reaches the knee (departure 3).
  - The swing is used because the test point's DC (about 36 mV in every band: 36.3, 35.8, 36.2
    and 36.2 mV in bands 1-4, as limiterPeakVolts − limiterSwingVolts at most) comes only from the
    Estimated U33 leakage resistors on Cn04/Cn05.
  - limiterPeakVolts is max |V|, with the DC included. limiterAbsoluteActive is limiterPeakVolts at
    or above the knee.
- **controlVolts** is the requested control-line voltage, an operating-point (.op) value.
  achievedControlVolts is the forced deck's .op control-line voltage, within 1 mV.
  - The hold fixes V(control line) − V(compensation node), not the line's voltage to ground.
  - So under a large signal the line's mean follows the compensation node's DC shift. That shift is
    not recorded.

### Range columns

controlVolts, smallSignalGainDb, attenuationDb, vgsQn01, vgsQn02, stopReason. attenuationDb is the
range finder's own (the gain at the baseline control voltage minus the gain at the point).
stopReason is a string on the last row and null elsewhere.

## Departures from the approved decisions, for the operator's endorsement

The operator approved decisions 1-8 of the plan on 2026-12-11. The method departs from them in the
points below. Each departure was made by the controller during execution, after that approval, and
is recorded in the plan as an amendment. None has been endorsed by the operator yet.

1. **How the control line is forced (decision 1).**
   - Approved: the control line forced by an ideal DC source.
   - Done: the integrator capacitor Cn06 is replaced by an ideal DC source between the control line
     and the compensation node (Qn06's emitter), solved so the operating point puts the line at the
     requested voltage within 1 mV. Rn40, Dn06, Dn07 and Dn08 are removed, which opens the loop.
   - Why: an ideal source on the line holds its AC at 0. That strips the card's Qn06 → Cn06
     bootstrap, through which the FET gates carry part of the drain AC, and so gives the wrong
     large-signal behaviour of the gain element. Against the unforced card the bootstrap ratio
     agrees within 0.08%.
   - Effect on the data: controlVolts is an operating-point value. Under a large signal the line's
     mean follows the compensation node's DC shift, which is not recorded. achievedControlVolts is
     within 0.67 mV of controlVolts everywhere.
2. **The range direction check (decision 2).**
   - Approved: the range finder throws if the first step does not raise attenuation.
   - Done: it throws unless the first step raises both FETs' Vgs toward 0 V, and unless the finished
     range contains a point of at least 1 dB attenuation.
   - Why: at the baseline both FETs are pinched off (Vgs about -3.4 V against VTO -3 V), so the first
     +0.05 V step changes attenuation by about 0 dB, and the approved check would throw on a correct
     direction.
   - Effect on the data: none on the recorded points. The stop rules are unchanged, and every band
     stopped at 30 dB.
3. **The limiter flag (decision 3).**
   - Approved: the limiter is active when the peak |V| at the limiter test point reaches the knee.
   - Done: the stop flag limiterActive uses the peak swing about the window mean. The approved
     absolute peak is recorded beside it, as limiterPeakVolts, with its own flag,
     limiterAbsoluteActive.
   - Why: the test point's DC, about 36 mV in every band, comes only from the Estimated U33 leakage
     resistors, and no result may depend on their exact value.
   - Effect on the data: in 208 of the 228 jobs the first flagged level is the same under both
     definitions. In the other 20, the absolute flag falls one 5 dB level below the swing flag, so
     the walk recorded one more level than the approved rule would have run. Those 20 points are
     the absolute-only points (flagged on the absolute peak, not the swing). A fit can exclude
     either set.
4. **The attenuation reference (decision 1).**
   - Approved: attenuation at a point is the gain at the baseline control voltage, at the same level
     and frequency, minus the gain at the point.
   - Done: attenuation is the baseline's small-signal AC gain at that band and frequency
     (baselineSmallSignalGainDb) minus the gain at the point.
   - Why: the baseline job is the first to reach the limiter flag, at -30 dBV. Above that level it
     has no gain to subtract.
   - Effect on the data: where the baseline is uncompressed the two definitions agree, to
     0.00042 dB at -60 dBV (table (a)). At higher levels the reference stays fixed, so attenuationDb
     includes the baseline's own level-dependent compression (see "Compression below the limiter
     flag"). gainDb is recorded, so either definition can be computed where the data allow.
5. **Where the reference AC gain comes from (decisions 1 and 6).**
   - Approved: the plan assumed the run would carry the baseline gain.
   - Done: the logs carry no small-signal AC gain except the range files' 1 kHz values. So the
     writer computes the baseline AC gain per band and frequency, but only after refusing any log or
     range file whose measurement manifest differs from the current files. At 1 kHz it reproduces
     the range file's value within 1e-6 dB.
   - Why: the alternative is no reference at all at 100 Hz, 5 kHz and 15 kHz.
   - Effect on the data: the column baselineSmallSignalGainDb. It is also criterion (a)'s AC
     reference.
6. **Two files, not one (decision 7).**
   - Approved: the fixture stored at `gain-stage.json`.
   - Done: the sweep series are in `gain-stage.json` and the range series in `gain-stage-range.json`.
   - Why: a range series and its band's 1 kHz sweep series carry the same variant and coordinates,
     which one fixture may not hold twice. Any other variant or coordinate would misstate the data.
   - Effect on the data: none; acfx vendors both files.
7. **The level reference (decision 3 and the plan's provenance constraint).**
   - Approved: provenance as for C1-C6, whose level reference places levels at pin 10.
   - Done: the fixtures' levelReference places levels at the stimulus node, and states that the
     pin-10 transfer is not recorded.
   - Why: decision 3 puts the levels at the stimulus node, so the C1-C6 text would be false here.
   - Effect on the data: none; it corrects the description only.

## Compression below the limiter flag

At the baseline control voltage both FETs are pinched off, yet the gain already compresses below
the limiter flag:

| Level (dBV) | baseline attenuationDb across the 7 sweep series (dB) | limiterActive |
| --- | --- | --- |
| -40 | 0.014-0.017 | no |
| -35 | 0.072-0.084 | no |
| -30 | 0.540-0.640 | yes |

- At the baseline this compression cannot come from the FET gain law.
- The knee is defined as a conductance equality, not as the onset of compression.
- So a fit that excludes only flagged points folds up to about 0.08 dB of compression from outside
  the gain element into the gain law's level dependence near 0 dB attenuation.
- The exclusion margin is the fitter's choice. The fixture notes carry the same figures.

## Acceptance

The criteria are the operator's (operator decision 6). They are quoted, not restated. The figures
are from `bun tools/cat22-reference/report-gain-stage.ts`, which reads the written fixtures.

### (a) Consistency: met in every cell

> For each band and frequency, at the baseline control voltage and -60 dBV, the transient gain
> agrees with the small-signal AC gain within 0.05 dB.

| Band | Frequency (Hz) | Baseline control (V) | Transient gain (dB) | AC gain (dB) | Transient − AC (dB) | (a) |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 100 | 2.980983 | 18.76550 | 18.76561 | -0.00010 | met |
| 1 | 1000 | 2.980983 | 18.77355 | 18.77368 | -0.00013 | met |
| 2 | 1000 | 2.980979 | 18.35457 | 18.35469 | -0.00012 | met |
| 3 | 1000 | 2.954212 | 18.74758 | 18.74771 | -0.00013 | met |
| 3 | 5000 | 2.954212 | 18.72755 | 18.72772 | -0.00016 | met |
| 4 | 1000 | 2.954269 | 18.74058 | 18.74071 | -0.00013 | met |
| 4 | 15000 | 2.954269 | 18.55373 | 18.55415 | -0.00042 | met |

The baseline series' attenuationDb at -60 dBV is the negated difference in this table. It is within
0.01 dB of zero in every band and frequency.

### (b) Coverage: met

> Every planned point is recorded. Unsettled and limiter-flagged points are counted in the report,
> and none is dropped.

- All 228 planned jobs are recorded, each with its `.done` marker.
- In every job the levels are the planned walk: -60 dBV upward in 5 dB steps, each level once,
  ending at the first limiterActive level (kept) or at -10 dBV.
- The writer refuses a run that breaks this, and the fixture test checks it again on the written
  file.

| Band | Frequency (Hz) | Jobs planned | Jobs recorded | Points | Unsettled | limiterActive | limiterAbsoluteActive | Absolute-only | Walks to -10 dBV without a flag |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 100 | 28 | 28 | 257 | 0 | 18 | 20 | 2 | 10 |
| 1 | 1000 | 28 | 28 | 257 | 0 | 18 | 20 | 2 | 10 |
| 2 | 1000 | 60 | 60 | 607 | 0 | 28 | 34 | 6 | 32 |
| 3 | 1000 | 28 | 28 | 258 | 0 | 18 | 21 | 3 | 10 |
| 3 | 5000 | 28 | 28 | 258 | 0 | 18 | 21 | 3 | 10 |
| 4 | 1000 | 28 | 28 | 257 | 0 | 18 | 20 | 2 | 10 |
| 4 | 15000 | 28 | 28 | 258 | 0 | 18 | 20 | 2 | 10 |
| All | | 228 | 228 | 2152 | 0 | 136 | 156 | 20 | 92 |

- **Unsettled** points fail the 0.2% two-window rule at the last stop. There are none.
- **limiterActive** is the swing flag the walk stops on, so it falls on the last level of a job.
- **Absolute-only** points have limiterAbsoluteActive true and limiterActive false: the absolute
  peak reaches the knee but the swing does not. A fit that excludes every limiter point on the
  absolute definition removes these 20 as well as the 136.

### (c) Range: met; 30 dB reached in every band

> For each band, either 30 dB is reached, or the stop reason and the maximum attenuation are
> recorded.

| Band | Points | Control (V) | Stop reason | Max attenuation (dB) | 30 dB reached |
| --- | --- | --- | --- | --- | --- |
| 1 | 28 | 2.981 to 4.331 | target-attenuation | 30.374 | yes |
| 2 | 60 | 2.981 to 5.931 | target-attenuation | 30.104 | yes |
| 3 | 28 | 2.954 to 4.304 | target-attenuation | 30.474 | yes |
| 4 | 28 | 2.954 to 4.304 | target-attenuation | 30.159 | yes |

The stop reason and the maximum attenuation are recorded in every band as well: `stopReason` on the
last row of each range series, and the attenuationDb column.

## Monotonicity of attenuation with control voltage (reported, not judged)

A pair is two adjacent control voltages in a series, compared at the same level. The pair counts
only where both control voltages recorded that level; the range series have one row per control
voltage. A decrease means attenuation falls as the control voltage rises.

| Series | Pairs | Decreases | Largest decrease (dB) | Highest attenuation at a decrease (dB) | Levels with a decrease (dBV) |
| --- | --- | --- | --- | --- | --- |
| Range, band 1, 1000 Hz | 27 | 9 | 1.100e-8 | 0 | |
| Range, band 2, 1000 Hz | 59 | 7 | 4.953e-8 | 0 | |
| Range, band 3, 1000 Hz | 27 | 9 | 7.533e-8 | 0 | |
| Range, band 4, 1000 Hz | 27 | 9 | 7.519e-8 | 0 | |
| Sweep, band 1, 100 Hz | 246 | 1 | 3.119e-9 | 1.021e-4 | -60 |
| Sweep, band 1, 1000 Hz | 246 | 53 | 5.199e-8 | 0.640 | -60 to -30 |
| Sweep, band 2, 1000 Hz | 596 | 49 | 9.980e-8 | 0.540 | -60 to -30 |
| Sweep, band 3, 1000 Hz | 247 | 63 | 1.144e-7 | 0.634 | -60 to -30 |
| Sweep, band 3, 5000 Hz | 247 | 60 | 5.536e-5 | 0.628 | -60 to -30 |
| Sweep, band 4, 1000 Hz | 246 | 63 | 1.091e-7 | 0.636 | -60 to -30 |
| Sweep, band 4, 15000 Hz | 247 | 61 | 4.876e-5 | 0.590 | -60 to -30 |

- Every decrease is at most 5.536e-5 dB.
- In the range series, every decrease sits where the attenuation is at most 0 dB: the steps near
  the baseline, where both FETs are pinched off (departure 2).
- In the sweep series, the highest attenuation at a decrease is 0.640 dB.
  - Band 1 at 100 Hz has one decrease, at -60 dBV, from 1.021e-4 dB.
  - In the other six series, the highest attenuation at a decrease equals, to four decimals, the
    baseline control voltage's own attenuationDb at -30 dBV: 0.6400, 0.5397, 0.6335, 0.6284,
    0.6359 and 0.5900 dB in table order.
  - So those decreases sit where attenuation has not yet moved from its baseline value. Their
    size is the decrease column, at most 5.536e-5 dB.

## Baselines, nodes and knee

These are taken from the range files and the fixture notes.

| Band | Baseline control (V) | Stimulus DC (V) | Vgs Qn01 (V) | Vgs Qn02 (V) | Control | Stimulus | Output net | Limiter TP |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 2.98098 | 9.73461 | -3.48852 | -3.49016 | tp75 | tp78 | pin_b | tp71 |
| 2 | 2.98098 | 6.99498 | -3.38360 | -3.38500 | tp48 | tp51 | pin_h | tp44 |
| 3 | 2.95421 | 9.95600 | -3.47693 | -3.48525 | tp29 | tp32 | pin_l | tp25 |
| 4 | 2.95427 | 9.95198 | -3.47654 | -3.48818 | tp11 | tp14 | pin_r | tp7 |

The limiter knee is 0.26987 V: the voltage across the anti-parallel 1N914 pair at which the forward
diode's incremental conductance equals 1/Rn19 (operator decision 3), that is
N·Vt·ln(N·Vt / (IS·Rn19)) from the 1N914 model file's IS and N.

## Regenerating

```
bun tools/cat22-reference/write-gain-stage.ts
bun tools/cat22-reference/report-gain-stage.ts
```

Commit the code first: the writer refuses a dirty tree.

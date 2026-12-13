# CAT22 control voltage in the running card: fixture and acceptance report

The control-line voltage of each band in the stock refitted CAT22 card, run closed loop as for C3,
at 1000 Hz, as diagnostic data for acfx. Plan:
`docs/superpowers/plans/2026-12-12-cat22-control-voltage.md` (operator decisions 1-5, approved
2026-12-13). Everything here is Simulated, from models that include Estimated devices.

**Operator approval (2026-12-13).** The operator approved the fixture and this report's acceptance
results (a), (b) and (c), at commit 089ef633, for use in acfx as diagnostic data.

This report states the results against the operator's approved acceptance criteria (decision 4).
It does not judge them, and it draws no conclusion about acfx's model: agreement with that model
is acfx's question, not this fixture's. The operator decides.

## The fixture

| File | Content | Series | Rows |
| --- | --- | --- | --- |
| `circuits/cat22/reference/fixtures/control-voltage.json` | Each band's control-line voltage, its rise above zero signal, the compressor input and output RMS and gain, and the card's pin-4 gain | 4 (one per band) | 16 (four runs per band) |

- Curve `control-voltage`, validation class "diagnostic (not fitting data, not an acceptance
  curve)", no tolerances, variant `stock`, coordinates `{ band, frequencyHz: 1000 }`.
- `measurementCommit` d16cd3d2d64d2488fa3bcd2860ccd51ac9e3a014: the launch commit of the run,
  carried by all four logs. `writerCommit` 643b294aa64079a26a36c1ef2adb7bb96cd8f776.
- **Runs.** A sine at pin 10 (ideal source, 0 ohm, 0 V offset), 1000 Hz, at -45, -40 and -30 dBV
  RMS, and a zero-signal run (the same deck, amplitude 0). No node is forced and nothing is
  removed: the deck is C3's own, `referenceTransientDeck("stock", NOMINAL, ...)`, with pin 4 read
  at 1e12 ohm and the rails ideal.
- **Window and settling** (decision 3). The window is the last 100 cycles before the stop. Stops of
  0.5, 1, 2 and 4 s, one transient each from t = 0. A driven run is settled at the first stop
  where C3's rule on pin 4 (20-cycle windows, 0.2%) holds and every band's control mean over the
  window and over the 100 cycles before agree within 1 mV. The zero-signal run uses the control
  rule alone. C3's stop is the first stop where C3's rule alone holds.
- **Rise** = the driven run's control mean minus the zero-signal run's, for the same band, both
  from the launch commit. `riseValid` is true only when both runs settled.
- **The C3 artifact is pinned.** The published gains are read from C3.json at the launch commit:
  git blob 30ebe8e42dfc887802ea8c028a79c762a3b8c71a, C3 measurementCommit
  98fa6eba2085f4224e50449ffa2fef5b3e5276f0, writerCommit
  9b8b286566ce41052b718b1725ff3f7fbf88e7e9. The writer refuses a C3.json that differs from that
  blob.
- The writer refuses a missing `.done` marker, a log whose header names another run, a walk that
  is not a contiguous prefix of the stops or that runs past its first settled stop, records whose
  bands are not the four in order, two launch commits, and a manifest that differs from the
  current measurement files.
- The pin-4 columns (pin4GainDb, c3RuleGainDb, c3PublishedGainDb, relativeChange, settled,
  stopSeconds, c3StopSeconds) are the card's, one per run, and repeat across the four series.

### Stops

| Run | Chosen stop (s) | C3's stop (s) | Settled |
| --- | --- | --- | --- |
| zero signal | 0.5 | (not applicable) | true |
| -45 dBV | 1 | 0.5 | true |
| -40 dBV | 0.5 | 0.5 | true |
| -30 dBV | 0.5 | 0.5 | true |

At -45 dBV, C3's rule held at 0.5 s (relative change 5.6e-8), but band 2's control mean moved
6.67 mV between the two 100-cycle windows there, so the chosen stop is 1 s.

## Acceptance (a): deck identity

For each driven level, the launch deck at C3's stop (with `controlVoltageSettings`) was compared
with the deck emitted at 98fa6eba2085f4224e50449ffa2fef5b3e5276f0 (with C3's `measureStop`
settings) for the same stimulus, `{ kind: "sine", amplitude: √2·10^(dBV/20), frequencyHz: 1000,
offset: 0 }`, and stop. `bash tools/cat22-reference/historical-deck.sh` emits both through
`emit-transient-deck.ts` (the historical one in a detached worktree at 98fa6eba, removed
afterwards) and prints the diff.

Every differing line, per level (historical first, then launch):

- **-45 dBV, stop 0.5 s:** one line, line 668.
  - `.tran 1.562500000000e-5 5.000000000000e-1 4.599687500000e-1 1.562500000000e-5`
  - `.tran 1.562500000000e-5 5.000000000000e-1 2.999687500000e-1 1.562500000000e-5`
- **-40 dBV, stop 0.5 s:** one line, line 668.
  - `.tran 1.562500000000e-5 5.000000000000e-1 4.599687500000e-1 1.562500000000e-5`
  - `.tran 1.562500000000e-5 5.000000000000e-1 2.999687500000e-1 1.562500000000e-5`
- **-30 dBV, stop 0.5 s:** one line, line 668.
  - `.tran 1.562500000000e-5 5.000000000000e-1 4.599687500000e-1 1.562500000000e-5`
  - `.tran 1.562500000000e-5 5.000000000000e-1 2.999687500000e-1 1.562500000000e-5`

The only differing line at each level is the `.tran` line, and within it only the save start:
0.45996875 s (C3's 40 cycles before the stop, less two steps) against 0.29996875 s (200 cycles
before the stop, less two steps). Step, stop and maximum step are the same. **Met** at all three
levels.

Scope of (a) and (b). Neither (a) nor (b) proves that every internal node behaves identically.
(a) shows that the circuit text is the same and that the run's settings (the save start) are the
only stated difference; (b) shows that the pin-4 gain reproduces C3's. The -45 dBV deck was
compared at C3's stop (0.5 s), while that run's row is read at its chosen stop (1 s). The deck at
1 s differs from the deck at 0.5 s in its `.tran` line only.

## Acceptance (b): reproduction

`c3RuleGainDb` at C3's stop against C3.json's stock 1000 Hz `gainDb` at the same level; the
criterion is agreement within 0.001 dB.

| Level | C3's stop (s) | c3RuleGainDb (dB) | Published gainDb (dB) | Difference (dB) | Result |
| --- | --- | --- | --- | --- | --- |
| -45 dBV | 0.5 | 14.199193477742636 | 14.199193477742636 | 0 | met |
| -40 dBV | 0.5 | 11.213359548428157 | 11.213359548428157 | 0 | met |
| -30 dBV | 0.5 | 6.619823480668384 | 6.619823480668384 | 0 | met |

C3's rule held by 4 s in every driven run, so no cell has the reason "C3's rule did not hold by
4 s". The differences are exactly 0: the values are equal to the last digit. **Met** in all three
cells.

## Acceptance (c): coverage

- All four runs (zero signal, -45, -40 and -30 dBV) are recorded for all four bands: 4 series of
  4 rows, 16 rows. No run is dropped.
- Unsettled runs: **0** of 4.
- Rises with `riseValid` false: **none** (0 of 12 driven cells).

**Met.**

## Reported, not judged

### Zero-signal mean beside the unforced operating point

The zero-signal run's control mean at its chosen stop (0.5 s), beside
`gainStageBaseline(band).controlVolts` (the unforced card's .op, pin 10 held at 0 V).

| Band | Zero-signal mean (V) | Unforced .op (V) | Difference (V) |
| --- | --- | --- | --- |
| 1 | 2.9809828110656906 | 2.980982811073033 | -7.34e-12 |
| 2 | 2.9809786266161225 | 2.980978626753312 | -1.37e-10 |
| 3 | 2.9542119088458634 | 2.954211908918235 | -7.24e-11 |
| 4 | 2.9542693091525987 | 2.954269309215034 | -6.24e-11 |

### Chosen stop's 100-cycle pin-4 gain against C3's published gain

| Level | Chosen stop (s) | pin4GainDb (dB) | Published gainDb (dB) | Difference (dB) |
| --- | --- | --- | --- | --- |
| -45 dBV | 1 | 14.19919861456542 | 14.199193477742636 | 5.14e-6 |
| -40 dBV | 0.5 | 11.213327301688786 | 11.213359548428157 | -3.22e-5 |
| -30 dBV | 0.5 | 6.619795149271984 | 6.619823480668384 | -2.83e-5 |

## Control voltage per band and run

Over the 100-cycle window at each run's chosen stop. The fixture holds every value at full
precision; the means here are rounded to the microvolt. The measured control line of bands 1/2/3/4
is test point 75/48/29/11 (nets tp75, tp48, tp29, tp11), taken from the sheet transcription
(`circuits/cat22/sheet/compressors.ts`, `docs/cat22/transcription.md`).

| Band | Run | Mean (V) | Minimum (V) | Maximum (V) | Rise (mV) | riseValid | Stop (s) | Settled |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | zero signal | 2.980983 | 2.980983 | 2.980983 | null | null | 0.5 | true |
| 1 | -45 dBV | 2.981030 | 2.981007 | 2.981054 | 0.0476 | true | 1 | true |
| 1 | -40 dBV | 2.981152 | 2.981108 | 2.981198 | 0.1697 | true | 0.5 | true |
| 1 | -30 dBV | 2.982818 | 2.982664 | 2.982974 | 1.8348 | true | 0.5 | true |
| 2 | zero signal | 2.980979 | 2.980979 | 2.980979 | null | null | 0.5 | true |
| 2 | -45 dBV | 3.358547 | 3.354309 | 3.362843 | 377.5684 | true | 1 | true |
| 2 | -40 dBV | 3.423657 | 3.418966 | 3.428422 | 442.6788 | true | 0.5 | true |
| 2 | -30 dBV | 3.632845 | 3.626980 | 3.638821 | 651.8668 | true | 0.5 | true |
| 3 | zero signal | 2.954212 | 2.954212 | 2.954212 | null | null | 0.5 | true |
| 3 | -45 dBV | 2.968852 | 2.968410 | 2.969298 | 14.6404 | true | 1 | true |
| 3 | -40 dBV | 2.992977 | 2.992185 | 2.993775 | 38.7652 | true | 0.5 | true |
| 3 | -30 dBV | 3.150313 | 3.147800 | 3.152850 | 196.1011 | true | 0.5 | true |
| 4 | zero signal | 2.954269 | 2.954269 | 2.954269 | null | null | 0.5 | true |
| 4 | -45 dBV | 2.954408 | 2.954368 | 2.954448 | 0.1387 | true | 1 | true |
| 4 | -40 dBV | 2.954739 | 2.954664 | 2.954814 | 0.4696 | true | 0.5 | true |
| 4 | -30 dBV | 2.959105 | 2.958860 | 2.959350 | 4.8352 | true | 0.5 | true |

### Compressor input, output and gain

AC RMS of each band's compressor input and output over the same window. The compressor input of
bands 1/2/3/4 is test point 78/51/32/14 (nets tp78, tp51, tp32, tp14). The compressor output is
test point 57/56/54/55, which the sheet transcription names pin_b/pin_h/pin_l/pin_r (Q105's
emitter in band 1, and likewise in the others): band 1 pin_b (test point 57), band 2 pin_h (test
point 56), band 3 pin_l (test point 54), band 4 pin_r (test point 55). The control change is |mean over the window − mean over the 100 cycles before| for that band.

| Band | Run | Compressor input (mV RMS) | Compressor output (mV RMS) | Compressor gain (dB) | Control change (mV) |
| --- | --- | --- | --- | --- | --- |
| 1 | -45 dBV | 0.0365 | 0.2799 | 17.695 | 1.32e-5 |
| 1 | -40 dBV | 0.0649 | 0.5260 | 18.174 | 4.59e-3 |
| 1 | -30 dBV | 0.2052 | 1.7534 | 18.632 | 3.06e-2 |
| 2 | -45 dBV | 6.1605 | 50.9401 | 18.349 | 5.00e-2 |
| 2 | -40 dBV | 10.9401 | 56.6091 | 14.277 | 9.29e-3 |
| 2 | -30 dBV | 34.5454 | 70.8803 | 6.243 | 9.76e-3 |
| 3 | -45 dBV | 0.6200 | 5.3250 | 18.679 | 3.22e-6 |
| 3 | -40 dBV | 1.1024 | 9.5008 | 18.709 | 1.97e-2 |
| 3 | -30 dBV | 3.4857 | 30.1397 | 18.737 | 8.91e-2 |
| 4 | -45 dBV | 0.0609 | 0.4839 | 18.001 | 3.94e-8 |
| 4 | -40 dBV | 0.1083 | 0.8937 | 18.329 | 2.53e-4 |
| 4 | -30 dBV | 0.3425 | 2.9314 | 18.647 | 2.51e-3 |

The zero-signal rows carry null for the compressor fields: with no drive those nets carry no AC.

## Regenerating

From the finished logs in `build/cat22-reference/control-voltage/`, on a clean tree:

```
bun tools/cat22-reference/write-control-voltage.ts
bash tools/cat22-reference/historical-deck.sh
```

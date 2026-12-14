# CAT22 detector stages in the running card: fixture and acceptance report

Each band's detector stages in the stock refitted CAT22 card, run closed loop at 1000 Hz with the
control-voltage fixture's four runs, as diagnostic data for acfx. Plan:
`docs/superpowers/plans/2026-12-13-cat22-detector-stages.md` (operator decisions 1-5, approved
as written at fd976177). Everything here is Simulated, from models that include Estimated devices.

**Operator approval (2026-12-13).** The operator approved the fixture, its traces and this report's
acceptance results (a), (b) and (c), at commit 81ac05a8, for use in acfx as diagnostic data, and
approved the collector-balance departure (R<n>30 as the fifth branch) below.

This report gives the results against the acceptance criteria proposed in decision 4. It does
not judge them, and it draws no conclusion about acfx's model: agreement with that model is
acfx's question, not this fixture's. The operator decides.

## The fixture

| File | Content | Series / entries |
| --- | --- | --- |
| `circuits/cat22/reference/fixtures/detector-stages.json` | Each band's detector stages: the mix, the amplifier collector, its load and collector currents and the current-balance residual, both phase-splitter outputs and the running gains, the rectifier, pre-integrator and follower (mean, minimum, maximum, rise), each stage's adjacent-window change, and every control-voltage column | 4 series (one per band), 4 rows each |
| `circuits/cat22/reference/fixtures/detector-stages-traces.json` | Replay traces: per band and run, the last 20 cycles before the chosen stop, resampled onto one uniform timebase of 64 points per cycle (1280 samples), for the compressor input and output, the mix, both splitter outputs, the rectifier, the pre-integrator, the follower and the control line | 16 entries (4 bands × 4 runs) |

- Curve `detector-stages`, validation class "diagnostic (not fitting data, not an acceptance
  curve)", no tolerances, variant `stock`, coordinates `{ band, frequencyHz: 1000 }`.
- `measurementCommit` 00ac417dd82513263828cc92c5b0cfe1d54ef9ea: the launch commit of the run,
  carried by all four logs. `writerCommit` e563f9dc1cce73f6ceb17900cc759cfa319ee36a: the writer
  ran on the clean tree there, from the same logs. The data rows are the same as the first
  write at 00ac417d; only writerCommit and the collector-balance note changed.
- **Runs** (decision 1). These are the control-voltage fixture's four runs, unchanged:
  - a sine at pin 10 (ideal source, 0 ohm, 0 V offset), 1000 Hz, at -45, -40 and -30 dBV RMS;
  - a zero-signal run.
  - No node is forced and nothing is removed. The deck is the control-voltage run's own, with the
    loop closed, pin 4 read at 1e12 ohm and the rails ideal. The only change is that the stage
    nets and device currents are saved.
  - The runs used their own launch commit. No control-voltage log was reused.
- **Window and settling** (decisions 2 and 3).
  - The window is the last 100 cycles before the chosen stop. Means and AC RMS use
    `measureWindow` at 64 points per cycle. Minima and maxima are over the saved samples inside
    the window.
  - The settling rule is exactly the control-voltage rule, stated in full in the fixture's
    `provenance.method.settling`.
  - No rule is added for the stage nodes. Each stage's own change between the two adjacent
    100-cycle windows is recorded (`<stage>ChangeVolts`, signed), with the same band's
    zero-signal value beside it (`<stage>ZeroSignalChangeVolts`). Neither is judged.
- **Rises.** A rise is the driven mean minus the zero-signal mean of the same band, for the
  amplifier collector, rectifier, pre-integrator and follower. `riseValid` is inherited unchanged
  from the control line and screens the control line only; the stage rises are unscreened for
  their own stability.
- **Collector current and balance.**
  - `ampCollectorCurrentAmps` is Q<n>07's own collector-current vector from the simulator, as its
    window mean, positive into the collector.
  - `ampLoadCurrentAmps` is the R<n>29 load-resistor current, not the collector current.
  - `collectorBalanceResidualAmps` is the current balance at the collector node, from the saved
    currents.
  - **Departure, approved by the operator (2026-12-13):** the balance has five branches. R<n>30
    (`splitterBiasCurrent`), the node's fifth branch, is included beside decision 2's R<n>29,
    R<n>28 and Q<n>08's base. Without it the saved currents would not close the node's balance.
    The fixture's notes, written at e563f9dc before the approval, still call it pending; the
    approval is recorded here, and the fixture is not rewritten for it.
- **Zero-signal row.**
  - Null:
    - the control-voltage columns that control-voltage.json leaves null there;
    - mixRms, both splitter AC RMS values and both running gains (no drive: not applicable);
    - the four stage rises.
  - Every mean, minimum and maximum is recorded.
  - `<stage>ZeroSignalChangeVolts` equals `<stage>ChangeVolts` on that row.
- **The control-voltage fixture is pinned** (decision 5). It is circuits/cat22/reference/fixtures/control-voltage.json
  at the launch commit:
  - git blob d8e86f46064c1b4899f7a85973eb4eac44c77e76;
  - control-voltage measurementCommit d16cd3d2d64d2488fa3bcd2860ccd51ac9e3a014;
  - writerCommit 643b294aa64079a26a36c1ef2adb7bb96cd8f776.

  The writer refuses a control-voltage.json that differs from that blob. `c3PublishedGainDb` is
  read from it.
- **Nets** are read from the sheet, per band. They are listed in the fixture notes ("Nets, band n")
  and in the traces' node maps.

### Stops

| Run | Chosen stop (s) | Settled |
| --- | --- | --- |
| zero signal | 0.5 | true |
| -45 dBV | 1 | true |
| -40 dBV | 0.5 | true |
| -30 dBV | 0.5 | true |

These are the same stops as control-voltage.json (see (b)).

## Acceptance (a): node identity

The criterion (decision 4), for every band:
- the rectifier cathodes of `D${band}02` and `D${band}03` are one net;
- `Q${band}08`'s base is on `Q${band}07`'s collector;
- `Q${band}09`'s base is on an end of `R${band}36`;
- every net exists on the stock card.

The pins are read again from the sheet, and the nets are checked against the stock card
(`referenceNetwork("stock", NOMINAL)`) by `tools/cat22-reference/report-detector-stages.ts`. "Nets
on the stock card" covers the mix, the Q07 collector, R29's other end, the Q08 collector and
emitter, the rectifier, the Q09 base and emitter, the compressor input and output, and the
control line. "Trace nets" are every net in the traces file's node maps.

| Band | D02 / D03 cathodes | One net | Q07 collector / Q08 base | On it | Q09 base on an R36 end | Nets not on the stock card | Trace nets on the card | (a) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | tp67 / tp67 | true | compressor_band1_detector_amp_out / compressor_band1_detector_amp_out | true | tp66: true | none | true | met |
| 2 | tp40 / tp40 | true | compressor_band2_detector_amp_out / compressor_band2_detector_amp_out | true | tp39: true | none | true | met |
| 3 | tp21 / tp21 | true | compressor_band3_detector_amp_out / compressor_band3_detector_amp_out | true | tp20: true | none | true | met |
| 4 | tp3 / tp3 | true | compressor_band4_detector_amp_out / compressor_band4_detector_amp_out | true | tp1: true | none | true | met |

**(a): met** for all four bands.

## Acceptance (b): reproduction

The criterion (decision 4):
- Every column the control-voltage fixture already has is reproduced, per band and run: the
  means, minima, maxima and RMS exactly, and the same chosen stops.
- Saving more nodes must not change the solution.
- Any difference is reported cell by cell, not hidden.

All 18 control-voltage columns, in 4 bands × 4 runs, were compared against control-voltage.json
by strict equality: 288 cells in all, including `stopSeconds`, `c3StopSeconds`, `settled` and
`riseValid`.

**Identical.** All 288 cells are equal, and so every chosen stop is the same.

**(b): met.**

## Acceptance (c): coverage

The criterion (decision 4): all four runs are recorded for all four bands, and none is dropped.
Unsettled runs are counted in the report.

| Band | Rows | Runs | Unsettled rows | Trace entries |
| --- | --- | --- | --- | --- |
| 1 | 4 | zero signal, -45 dBV, -40 dBV, -30 dBV | 0 | 4 |
| 2 | 4 | zero signal, -45 dBV, -40 dBV, -30 dBV | 0 | 4 |
| 3 | 4 | zero signal, -45 dBV, -40 dBV, -30 dBV | 0 | 4 |
| 4 | 4 | zero signal, -45 dBV, -40 dBV, -30 dBV | 0 | 4 |

Unsettled runs: 0 of 4.

**(c): met.**

## Reported, not judged: the stages per band and run

The running gains are 20 log10(splitter-side AC RMS / mix AC RMS). The collector current is
positive into the collector. The balance residual is (R29 + R28 + R30 currents into the node) −
Q07's collector current − Q08's base current. Values are rounded to six significant figures
here, and to three for the changes; the fixture carries the full values. "null" marks a cell
that is not applicable.

### Band 1

Stages (V):

| Run | Stage | Mean | Min | Max | Rise |
| --- | --- | --- | --- | --- | --- |
| zero signal | rectifier | 3.57380 | 3.57380 | 3.57380 | null |
| zero signal | preIntegrator | 3.57113 | 3.57113 | 3.57113 | null |
| zero signal | follower | 3.03234 | 3.03234 | 3.03234 | null |
| -45 dBV | rectifier | 3.57385 | 3.57383 | 3.57388 | 0.0000499471 |
| -45 dBV | preIntegrator | 3.57118 | 3.57117 | 3.57120 | 0.0000498274 |
| -45 dBV | follower | 3.03239 | 3.03238 | 3.03240 | 0.0000484068 |
| -40 dBV | rectifier | 3.57398 | 3.57391 | 3.57406 | 0.000175163 |
| -40 dBV | preIntegrator | 3.57131 | 3.57127 | 3.57135 | 0.000174748 |
| -40 dBV | follower | 3.03251 | 3.03247 | 3.03254 | 0.000169824 |
| -30 dBV | rectifier | 3.57571 | 3.57491 | 3.57652 | 0.00190615 |
| -30 dBV | preIntegrator | 3.57304 | 3.57264 | 3.57344 | 0.00190162 |
| -30 dBV | follower | 3.03419 | 3.03380 | 3.03457 | 0.00184784 |

Amplifier, splitter, running gains and collector currents:

| Run | mixRms (V) | Collector mean (V) | Collector rise (V) | Splitter collector RMS / mean (V) | Splitter emitter RMS / mean (V) | Gain collector (dB) | Gain emitter (dB) | Load current (A) | Collector current (A) | Balance residual (A) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| zero signal | null | 4.43698 | null | null / 14.2468 | null / 3.76470 | null | null | 0.00135630 | 0.00100086 | 4.44175e-12 |
| -45 dBV | 0.0000124605 | 4.43698 | -8.63713e-8 | 0.00234619 / 14.2468 | 0.00235362 / 3.76470 | 45.4965 | 45.5240 | 0.00135630 | 0.00100086 | 4.43031e-12 |
| -40 dBV | 0.0000233465 | 4.43698 | 0.00000570291 | 0.00439607 / 14.2468 | 0.00440999 / 3.76471 | 45.4969 | 45.5243 | 0.00135630 | 0.00100086 | 4.40698e-12 |
| -30 dBV | 0.0000776200 | 4.43700 | 0.0000188169 | 0.0146156 / 14.2468 | 0.0146619 / 3.76472 | 45.4968 | 45.5243 | 0.00135630 | 0.00100085 | 4.09705e-12 |

Each stage's change, at this run's chosen stop / at the zero-signal stop (V):

| Run | ampCollector | splitterCollector | splitterEmitter | rectifier | preIntegrator | follower |
| --- | --- | --- | --- | --- | --- | --- |
| zero signal | -9.94e-10 / -9.94e-10 | 9.84e-10 / 9.84e-10 | -9.87e-10 / -9.87e-10 | 5.92e-13 / 5.92e-13 | 3.31e-13 / 3.31e-13 | 5.29e-13 / 5.29e-13 |
| -45 dBV | 4.02e-8 / -9.94e-10 | -3.97e-8 / 9.84e-10 | 3.99e-8 / -9.87e-10 | -3.48e-11 / 5.92e-13 | -5.63e-11 / 3.31e-13 | -3.31e-10 / 5.29e-13 |
| -40 dBV | -0.0000124 / -9.94e-10 | 0.0000122 / 9.84e-10 | -0.0000123 / -9.87e-10 | -5.52e-8 / 5.92e-13 | -6.37e-8 / 3.31e-13 | -1.57e-7 / 5.29e-13 |
| -30 dBV | -0.0000400 / -9.94e-10 | 0.0000395 / 9.84e-10 | -0.0000396 / -9.87e-10 | -3.01e-7 / 5.92e-13 | -3.52e-7 / 3.31e-13 | -9.78e-7 / 5.29e-13 |

### Band 2

Stages (V):

| Run | Stage | Mean | Min | Max | Rise |
| --- | --- | --- | --- | --- | --- |
| zero signal | rectifier | 3.57380 | 3.57380 | 3.57380 | null |
| zero signal | preIntegrator | 3.57113 | 3.57113 | 3.57113 | null |
| zero signal | follower | 3.03234 | 3.03234 | 3.03234 | null |
| -45 dBV | rectifier | 3.96807 | 3.90969 | 4.06022 | 0.394266 |
| -45 dBV | preIntegrator | 3.96448 | 3.93506 | 4.01054 | 0.393344 |
| -45 dBV | follower | 3.41631 | 3.38790 | 3.46075 | 0.383974 |
| -40 dBV | rectifier | 4.03570 | 3.97233 | 4.14062 | 0.461899 |
| -40 dBV | preIntegrator | 4.03196 | 3.99997 | 4.08430 | 0.460822 |
| -40 dBV | follower | 3.48246 | 3.45151 | 3.53304 | 0.450127 |
| -30 dBV | rectifier | 4.25266 | 4.17345 | 4.39814 | 0.678860 |
| -30 dBV | preIntegrator | 4.24843 | 4.20820 | 4.32107 | 0.677293 |
| -30 dBV | follower | 3.69507 | 3.65597 | 3.76573 | 0.662735 |

Amplifier, splitter, running gains and collector currents:

| Run | mixRms (V) | Collector mean (V) | Collector rise (V) | Splitter collector RMS / mean (V) | Splitter emitter RMS / mean (V) | Gain collector (dB) | Gain emitter (dB) | Load current (A) | Collector current (A) | Balance residual (A) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| zero signal | null | 4.43698 | null | null / 14.2468 | null / 3.76470 | null | null | 0.00135630 | 0.00100086 | 4.44176e-12 |
| -45 dBV | 0.00226482 | 4.43648 | -0.000495762 | 0.425190 / 14.2471 | 0.426528 / 3.76443 | 45.4710 | 45.4983 | 0.00135635 | 0.00100093 | -2.98649e-10 |
| -40 dBV | 0.00259295 | 4.43572 | -0.00125491 | 0.486433 / 14.2478 | 0.487966 / 3.76375 | 45.4646 | 45.4919 | 0.00135643 | 0.00100107 | -3.92697e-10 |
| -30 dBV | 0.00363826 | 4.43528 | -0.00170244 | 0.679893 / 14.2480 | 0.682047 / 3.76358 | 45.4309 | 45.4584 | 0.00135647 | 0.00100113 | -7.53267e-10 |

Each stage's change, at this run's chosen stop / at the zero-signal stop (V):

| Run | ampCollector | splitterCollector | splitterEmitter | rectifier | preIntegrator | follower |
| --- | --- | --- | --- | --- | --- | --- |
| zero signal | 3.90e-10 / 3.90e-10 | -3.86e-10 / -3.86e-10 | 3.87e-10 / 3.87e-10 | -3.22e-13 / -3.22e-13 | -2.78e-13 / -2.78e-13 | -3.00e-13 / -3.00e-13 |
| -45 dBV | 0.00000139 / 3.90e-10 | -0.00000138 / -3.86e-10 | 0.00000138 / 3.87e-10 | 3.01e-7 / -3.22e-13 | 3.93e-7 / -2.78e-13 | 0.00000113 / -3.00e-13 |
| -40 dBV | 0.000801 / 3.90e-10 | -0.000791 / -3.86e-10 | 0.000794 / 3.87e-10 | 0.00000234 / -3.22e-13 | 0.00000279 / -2.78e-13 | 0.00000257 / -3.00e-13 |
| -30 dBV | 0.000862 / 3.90e-10 | -0.000850 / -3.86e-10 | 0.000855 / 3.87e-10 | -8.17e-7 / -3.22e-13 | -7.97e-7 / -2.78e-13 | -8.98e-7 / -3.00e-13 |

### Band 3

Stages (V):

| Run | Stage | Mean | Min | Max | Rise |
| --- | --- | --- | --- | --- | --- |
| zero signal | rectifier | 3.54427 | 3.54427 | 3.54427 | null |
| zero signal | preIntegrator | 3.54297 | 3.54297 | 3.54297 | null |
| zero signal | follower | 3.00499 | 3.00499 | 3.00499 | null |
| -45 dBV | rectifier | 3.55963 | 3.55387 | 3.56528 | 0.0153562 |
| -45 dBV | preIntegrator | 3.55831 | 3.55542 | 3.56115 | 0.0153377 |
| -45 dBV | follower | 3.01988 | 3.01713 | 3.02257 | 0.0148909 |
| -40 dBV | rectifier | 3.58492 | 3.57096 | 3.59848 | 0.0406445 |
| -40 dBV | preIntegrator | 3.58357 | 3.57659 | 3.59035 | 0.0405957 |
| -40 dBV | follower | 3.04442 | 3.03778 | 3.05086 | 0.0394292 |
| -30 dBV | rectifier | 3.74938 | 3.70929 | 3.80129 | 0.205110 |
| -30 dBV | preIntegrator | 3.74784 | 3.72761 | 3.77383 | 0.204867 |
| -30 dBV | follower | 3.20443 | 3.18503 | 3.22932 | 0.199439 |

Amplifier, splitter, running gains and collector currents:

| Run | mixRms (V) | Collector mean (V) | Collector rise (V) | Splitter collector RMS / mean (V) | Splitter emitter RMS / mean (V) | Gain collector (dB) | Gain emitter (dB) | Load current (A) | Collector current (A) | Balance residual (A) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| zero signal | null | 4.43698 | null | null / 14.2468 | null / 3.76470 | null | null | 0.00135630 | 0.00100086 | 4.44158e-12 |
| -45 dBV | 0.000236335 | 4.43697 | -0.00000535894 | 0.0443753 / 14.2468 | 0.0445147 / 3.76470 | 45.4723 | 45.4995 | 0.00135630 | 0.00100086 | 1.15415e-12 |
| -40 dBV | 0.000421613 | 4.43696 | -0.0000174009 | 0.0791643 / 14.2468 | 0.0794109 / 3.76469 | 45.4723 | 45.4993 | 0.00135630 | 0.00100086 | -6.01762e-12 |
| -30 dBV | 0.00133837 | 4.43680 | -0.000173739 | 0.251086 / 14.2469 | 0.251862 / 3.76461 | 45.4649 | 45.4918 | 0.00135632 | 0.00100088 | -1.00232e-10 |

Each stage's change, at this run's chosen stop / at the zero-signal stop (V):

| Run | ampCollector | splitterCollector | splitterEmitter | rectifier | preIntegrator | follower |
| --- | --- | --- | --- | --- | --- | --- |
| zero signal | -5.00e-11 / -5.00e-11 | 4.95e-11 / 4.95e-11 | -4.96e-11 / -4.96e-11 | -4.88e-14 / -4.88e-14 | -1.53e-13 / -1.53e-13 | -1.49e-13 / -1.49e-13 |
| -45 dBV | 3.73e-9 / -5.00e-11 | -3.22e-9 / 4.95e-11 | 3.70e-9 / -4.96e-11 | -2.01e-9 / -4.88e-14 | -1.71e-9 / -1.53e-13 | -1.70e-9 / -1.49e-13 |
| -40 dBV | 3.41e-7 / -5.00e-11 | 4.11e-7 / 4.95e-11 | 3.41e-7 / -4.96e-11 | -0.00000228 / -4.88e-14 | -0.00000229 / -1.53e-13 | -0.00000177 / -1.49e-13 |
| -30 dBV | 0.00000116 / -5.00e-11 | 0.00000261 / 4.95e-11 | 0.00000116 / -4.96e-11 | -0.0000114 / -4.88e-14 | -0.0000115 / -1.53e-13 | -0.00000940 / -1.49e-13 |

### Band 4

Stages (V):

| Run | Stage | Mean | Min | Max | Rise |
| --- | --- | --- | --- | --- | --- |
| zero signal | rectifier | 3.54427 | 3.54427 | 3.54427 | null |
| zero signal | preIntegrator | 3.54297 | 3.54297 | 3.54297 | null |
| zero signal | follower | 3.00499 | 3.00499 | 3.00499 | null |
| -45 dBV | rectifier | 3.54442 | 3.54436 | 3.54448 | 0.000145473 |
| -45 dBV | preIntegrator | 3.54312 | 3.54309 | 3.54315 | 0.000145298 |
| -45 dBV | follower | 3.00513 | 3.00511 | 3.00516 | 0.000141028 |
| -40 dBV | rectifier | 3.54477 | 3.54457 | 3.54497 | 0.000492687 |
| -40 dBV | preIntegrator | 3.54346 | 3.54337 | 3.54356 | 0.000492094 |
| -40 dBV | follower | 3.00547 | 3.00538 | 3.00556 | 0.000477636 |
| -30 dBV | rectifier | 3.54935 | 3.54737 | 3.55132 | 0.00507276 |
| -30 dBV | preIntegrator | 3.54804 | 3.54705 | 3.54903 | 0.00506666 |
| -30 dBV | follower | 3.00991 | 3.00897 | 3.01085 | 0.00491819 |

Amplifier, splitter, running gains and collector currents:

| Run | mixRms (V) | Collector mean (V) | Collector rise (V) | Splitter collector RMS / mean (V) | Splitter emitter RMS / mean (V) | Gain collector (dB) | Gain emitter (dB) | Load current (A) | Collector current (A) | Balance residual (A) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| zero signal | null | 4.43698 | null | null / 14.2468 | null / 3.76470 | null | null | 0.00135630 | 0.00100086 | 4.44156e-12 |
| -45 dBV | 0.0000215605 | 4.43698 | -4.67689e-8 | 0.00404811 / 14.2468 | 0.00406095 / 3.76470 | 45.4719 | 45.4994 | 0.00135630 | 0.00100086 | 4.41168e-12 |
| -40 dBV | 0.0000397401 | 4.43698 | -3.11864e-7 | 0.00746143 / 14.2468 | 0.00748508 / 3.76470 | 45.4719 | 45.4993 | 0.00135630 | 0.00100086 | 4.34552e-12 |
| -30 dBV | 0.000130124 | 4.43698 | -0.00000173547 | 0.0244320 / 14.2468 | 0.0245092 / 3.76470 | 45.4720 | 45.4994 | 0.00135630 | 0.00100086 | 3.46283e-12 |

Each stage's change, at this run's chosen stop / at the zero-signal stop (V):

| Run | ampCollector | splitterCollector | splitterEmitter | rectifier | preIntegrator | follower |
| --- | --- | --- | --- | --- | --- | --- |
| zero signal | -7.12e-11 / -7.12e-11 | 7.02e-11 / 7.02e-11 | -7.06e-11 / -7.06e-11 | 1.14e-12 / 1.14e-12 | 1.24e-12 / 1.24e-12 | 1.23e-12 / 1.23e-12 |
| -45 dBV | 8.08e-10 / -7.12e-11 | -7.94e-10 / 7.02e-11 | 8.01e-10 / -7.06e-11 | -2.62e-11 / 1.14e-12 | -1.82e-11 / 1.24e-12 | -1.81e-11 / 1.23e-12 |
| -40 dBV | 2.35e-7 / -7.12e-11 | -2.23e-7 / 7.02e-11 | 2.33e-7 / -7.06e-11 | -2.96e-8 / 1.14e-12 | -2.96e-8 / 1.24e-12 | -2.26e-8 / 1.23e-12 |
| -30 dBV | 1.41e-7 / -7.12e-11 | -4.58e-8 / 7.02e-11 | 1.40e-7 / -7.06e-11 | -2.91e-7 / 1.14e-12 | -2.92e-7 / 1.24e-12 | -2.23e-7 / 1.23e-12 |

## Regenerating

- Run: `bash tools/cat22-reference/run-detector-stages-all.sh` at a clean committed HEAD. It writes
  the four logs to `build/cat22-reference/detector-stages/`.
- Fixture and traces: `bun tools/cat22-reference/write-detector-stages.ts` on the clean tree.
  It refuses:
  - logs from two launch commits;
  - a log copied under another run's name, or one that is not the planned walk;
  - a manifest that differs from the current measurement files;
  - a control-voltage.json that differs from its blob at the launch commit;
  - a trace whose node names are not exactly compressorInput, compressorOutput, mix,
    splitterCollector, splitterEmitter, rectifier, preIntegrator, follower and control.
- The tables here: `bun tools/cat22-reference/report-detector-stages.ts`.

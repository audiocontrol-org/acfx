# Vendored reference-curve fixtures

These files are copied byte for byte from the audio-circuits repository (oletizi/audio-circuits, branch feature/cat22), directory `circuits/cat22/reference/fixtures/`.

Source commit: `3c6bf874968224c89cb9554f710bed9095d9fd0d`

Each fixture also carries its own measurement and writer commits in its `provenance` block.

## Files and sha256

Each sha256 equals `git show 3c6bf874968224c89cb9554f710bed9095d9fd0d:circuits/cat22/reference/fixtures/<file> | shasum -a 256` in audio-circuits.

| File | sha256 |
| --- | --- |
| C1.json | a1a9e421cdacef8004114b4d12361672137ce73766d539cbb883407088c2780d |
| C2.json | 30876fd1d841d84d513cc9e8b2eaf3e735aa54d5e2dade0b768dee1b729962ce |
| C3.json | 48711d4ab314945baef8c16a35417b80b8865e8337804f463e6a95f4697ba2b7 |
| C4.json | 2144b8766b27a33f9e9a38ec70d3f960c54d1176900fcfe17e048e0c2e42ef6a |
| C5.json | 048113e572ea7dd38fb6ad6a8fd06719289c764a65dd774e96ca813b205771eb |
| C6.json | 4e08c7fedc8e2c82d9ca3a8ddda96e8ce73ccd9e2456f7f2e14e9d891d4b3fcd |
| README.md | 9eba8b033b5bf4264605656b628d73da8bc8484686e7fda4909d603e4eca2d88 |

## Refresh policy

Refreshing these files is an explicit, committed step. The build never fetches them. A refresh replaces the files, the source commit and the sha256 values above in one commit.

## Validation class

Every curve is Reconstruction agreement: agreement with a reconstruction of the circuit from its schematic and fitted values, not fidelity to hardware. Estimated inputs: fitted AOT values, SPF321_SHUNT (fitted FET), SFD108, U33 leakage additions, R502, ?M9-1. Fixtures state levels as volts RMS (also dBV) of a sine at pin 10 driven by an ideal source; the relation to Dolby Level is open (U37), and no level is dB re Dolby Level.

## Tolerances

Taken verbatim from each fixture's own `tolerances` array.

| Curve | Quantity | Tolerance | Applies to | Status |
| --- | --- | --- | --- | --- |
| C1 | Frequency response, pin 4 / pin 10 magnitude | 0.5 dB | all grid points, 20 Hz to the 20 kHz grid point inclusive; stock, studio trick, and the direct-path variant | approved |
| C1 | Pin 4 own phase | none | all variants | approved |
| C2 | Relative phase (rel, and arg(N / D) at pin 4) | 3 deg | stock; all grid points, 20 Hz to the 20 kHz grid point inclusive | approved |
| C2 | Relative phase (rel, and arg(N / D) at pin 4) | 2 deg | studio trick; grid points from 251.785 Hz (labelled 252 Hz) to the 20 kHz grid point inclusive | approved |
| C3 | Static gain and boost against level | 0.5 dB | every level and frequency of C3; stock, studio trick, and the direct-path variant | approved |
| C4 | Frequency response at level, pin 4 / pin 10 magnitude | 0.5 dB | all grid points, 20 Hz to the 20 kHz grid point inclusive; stock and studio trick | approved |
| C5 | Maximum enhancement (boost at the lowest level) | 0.5 dB | all of C5; stock and studio trick | approved |
| C6 | Detector timing: afterDrive t10 and t90, the detector's own response after the drive change | 10 percent | valid afterDrive t10/t90 times (non-null cells), stock and studio trick | approved |

## C6 status

- C6's ±10% is approved by the operator (2026-12-11) as a model-agreement figure on the valid afterDrive t10 and t90 times, like C1-C5's ±0.5 dB: a C6 pass means the timing matches the nominal model, not a real CAT22.
- C6 timing depends strongly on FET values that are Estimated (SPF321_SHUNT); the audio-circuits sensitivity record (`docs/cat22/reference-curves.md`, "Timing sensitivity and the C6 tolerance") shows that hardware uncertainty separately, and it is not part of the tolerance.
- afterDrive is C6's timing basis; the raw columns are a reference measurement (they time the drive step) and every raw time cell is null.
- C6 time cells that are null are invalid. The status and flag columns give the reason for each.
- C6 times are crossings of a per-cycle envelope: one AC RMS value per whole cycle of the test frequency (cycles start at multiples of the period, so the step falls on a cycle boundary), each placed at its cycle midpoint, with crossings interpolated linearly between adjacent cycle values. Times are counted from the step. The afterDrive reference point is the first whole cycle after the step, and the final value is the mean of the last 20 cycles. A reader must compute times the same way for the ±10% check to be meaningful.
- Some valid times lie under one cycle after the step (stock 1000 Hz up20/away t10 is 0.74 cycles), so for those cells ±10% is finer than one envelope sample. This is disclosed, not changed: keep the cells unless an implementation's tests show them fragile, and treat that as an operator decision.

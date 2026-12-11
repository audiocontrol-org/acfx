# Vendored reference-curve fixtures

These files are copied byte for byte from the audio-circuits repository (oletizi/audio-circuits, branch feature/cat22), directory `circuits/cat22/reference/fixtures/`.

Source commit: `c4f03090eeaf7b641624a871d2ec0e168112db2e`

Each fixture also carries its own measurement and writer commits in its `provenance` block.

## Files and sha256

Each sha256 equals `git show c4f03090eeaf7b641624a871d2ec0e168112db2e:circuits/cat22/reference/fixtures/<file> | shasum -a 256` in audio-circuits.

| File | sha256 |
| --- | --- |
| C1.json | 8d033a2eebc27a5134d87856d99b752a3260866f255da158997bb4a56659570c |
| C2.json | 44e993ce0d53433ce292e1194d0ed8830079da875c2808c023d831ceb780ec57 |
| C3.json | 78e2985b8f0b437fde026bf93f137c91729892be3d5325dd600bad11feb4a038 |
| C4.json | 15303676eeaddeef48f65454ac4d730398f13d6c6998738c803980b8d0eb627e |
| C5.json | 35e8b00c68df7548ae0c3d9a90f470fe8ce6c0c099054ec1c9c05080c38fa335 |
| C6.json | 7290d46c6a9106a9670a666a262e9596f71380ed938a7415e86bd79b37d7204c |
| README.md | c28eb1dd29cc63b8781b4f6f1d29b9bf402f3d3607ab64a678efe02540466b56 |

## Refresh policy

Refreshing these files is an explicit, committed step. The build never fetches them. A refresh replaces the files, the source commit and the sha256 values above in one commit.

## Validation class

Every curve is Reconstruction agreement: agreement with a reconstruction of the circuit from its schematic and fitted values, not fidelity to hardware. Estimated inputs: fitted AOT values, SPF321_SHUNT (fitted FET), SFD108, U33 leakage additions, R502, ?M9-1. Fixtures state levels as volts RMS (also dBV) of a sine at pin 10 driven by an ideal source; the relation to Dolby Level is open (U37), and no level is dB re Dolby Level.

## Tolerances

Taken from each fixture's own `tolerances` array.

| Curve | Quantity | Tolerance | Applies to | Status |
| --- | --- | --- | --- | --- |
| C1 | Frequency response, pin 4 / pin 10 magnitude | 0.5 dB | all grid points, 20 Hz to the 20 kHz grid point inclusive; stock, studio trick, and the direct-path variant | approved |
| C1 | Pin 4 own phase | none | all variants (a phase common to both paths does not change the sum; the criterion is the relative phase, C2) | approved |
| C2 | Relative phase | 3 deg | stock; all grid points, 20 Hz to the 20 kHz grid point inclusive; small signal | approved |
| C2 | Relative phase | 2 deg | studio trick; grid points from 251.785 Hz (labelled 252 Hz) to the 20 kHz grid point inclusive; none at or below 200 Hz; small signal | approved |
| C3 | Static gain and boost against level | 0.5 dB | every level and frequency of C3; stock, studio trick, and the direct-path variant | approved |
| C4 | Frequency response at level, pin 4 / pin 10 magnitude | 0.5 dB | all grid points, 20 Hz to the 20 kHz grid point inclusive; stock and studio trick only | approved |
| C5 | Maximum enhancement (boost at the lowest level) | 0.5 dB | all of C5; stock and studio trick | approved |
| C6 | Detector timing: t10 and t90 of the raw pin 4 envelope after a level step | 10 percent | raw t10 and t90 where valid; 1000 and 5000 Hz; stock and studio trick | provisional |

## C6 status

- The C6 tolerance of 10 percent is the section 9.7 figure and is provisional: the evidence gives no figure.
- No raw detector time is valid at the run's per-cycle resolution, so no timing tolerance has been proposed.
- Whether the afterDrive diagnostic, or a finer re-analysis of the stored envelopes, may stand in for the raw times is an open operator question.
- C6 time cells that are null are invalid. The status and flag columns give the reason for each.

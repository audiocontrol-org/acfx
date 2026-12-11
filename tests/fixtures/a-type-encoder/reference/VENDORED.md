# Vendored reference-curve fixtures

These files are copied byte for byte from the audio-circuits repository (oletizi/audio-circuits, branch feature/cat22), directory `circuits/cat22/reference/fixtures/`.

Source commit: `013aa723d4822280d19488b9ca3a3b2006c5424b`

Each fixture also carries its own measurement and writer commits in its `provenance` block.

## Files and sha256

Each sha256 equals `git show 013aa723d4822280d19488b9ca3a3b2006c5424b:circuits/cat22/reference/fixtures/<file> | shasum -a 256` in audio-circuits.

| File | sha256 |
| --- | --- |
| C1.json | 86c86fe353f8f7cb80a8c03dc488421879f61f79c0c3bbb31caa1baae950dc7a |
| C2.json | 3a9f9022d9e7402791498a123b10614c48fffdbc13b414d3bea38da7668ae856 |
| C3.json | 8de7eece64ce148403d0c4d0f13ad557581a21fa9783522b56fe8507a324c760 |
| C4.json | 07219f4590eab7a8637a3171d2b35114848af983835df9bbd51504adaabf6065 |
| C5.json | 160681fff0a22b8bea27deb9e58f7e541056001b18fadca9895f566ee968cbea |
| C6.json | e1b66f8f2d3247291676bf89ada4cb1acb14a64d8b58f05889dbb8960e7ce6eb |
| README.md | 207292fe0a6c9e74e33709e8e849294b68dfdfb13c59bd700dfe3467292050d8 |

## Refresh policy

Refreshing these files is an explicit, committed step. The build never fetches them. A refresh replaces the files, the source commit and the sha256 values above in one commit.

## Validation class

Every curve is Reconstruction agreement: agreement with a reconstruction of the circuit from its schematic and fitted values, not fidelity to hardware. Estimated inputs: fitted AOT values, SPF321_SHUNT (fitted FET), SFD108, U33 leakage additions, R502, ?M9-1. Fixtures state the level reference as pin 10 volts; U37 (the level reference) remains open.

## Tolerances

Taken from each fixture's own `tolerances` array.

| Curve | Quantity | Tolerance | Applies to | Status |
| --- | --- | --- | --- | --- |
| C1 | Frequency response, pin 4 / pin 10 magnitude | 0.5 dB | 20 Hz-20 kHz; stock, studio trick, and the direct-path variant | approved |
| C1 | Pin 4 own phase | none | all variants (a phase common to both paths does not change the sum; the criterion is the relative phase, C2) | approved |
| C2 | Relative phase | 3 deg | stock; 20 Hz-20 kHz; small signal | approved |
| C2 | Relative phase | 2 deg | studio trick; 252 Hz-20 kHz; none at or below 200 Hz; small signal | approved |
| C3 | Static gain and boost against level | 0.5 dB | every level and frequency of C3; stock, studio trick, and the direct-path variant | approved |
| C4 | Frequency response at level, pin 4 / pin 10 magnitude | 0.5 dB | 20 Hz-20 kHz; stock and studio trick only | approved |
| C5 | Maximum enhancement (boost at the lowest level) | 0.5 dB | all of C5; stock and studio trick | approved |
| C6 | Detector timing: t10 and t90 of the raw pin 4 envelope after a level step | 10 percent | raw t10 and t90 where valid; 1000 and 5000 Hz; stock and studio trick | provisional |

## C6 status

- The C6 tolerance of 10 percent is the section 9.7 figure and is provisional: the evidence gives no figure.
- No raw detector time is valid at the run's per-cycle resolution, so no timing tolerance has been proposed.
- Whether the afterDrive diagnostic, or a finer re-analysis of the stored envelopes, may stand in for the raw times is an open operator question.
- C6 time cells that are null are invalid. The status and flag columns give the reason for each.

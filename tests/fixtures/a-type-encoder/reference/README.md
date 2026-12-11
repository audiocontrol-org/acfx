# CAT22 reference-curve fixtures

The reference curves C1-C6 of the refitted CAT22 card, in the fixture format of
`circuits/cat22/reference/format.ts` (validated by `validateFixture`). Every figure is
Simulated, from models that include Estimated devices (each fixture lists them under
`provenance.modelInputs`). The validation class of every fixture is **Reconstruction
agreement**: agreement with the reconstructed circuit, not fidelity to hardware.

The generation record is `docs/cat22/reference-curves.md`; the curve set and the tolerances
were approved in `docs/cat22/reference-curve-proposal.md`.

## Fixtures

Each fixture records its own `measurementCommit` (the code that measured it) and
`writerCommit` (the code that wrote the file). For C1, C2 and C5 they are the same commit.
For C3, C4 and C6, `measurementCommit` is the launch commit of the large-signal run.

| Fixture | Curve | Analysis | Series | Tolerance | Status | measurementCommit | writerCommit |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `C1.json` | Pin 4 / pin 10 magnitude and phase | small-signal AC | 7 (every variant) | ±0.5 dB magnitude, all grid points 20 Hz to the 20 kHz grid point inclusive; stock, studio trick and the direct path. No tolerance on pin 4's own phase | approved | e68f27db | e68f27db |
| `C2.json` | Relative phase | small-signal AC | 2 (stock, studio trick) | ±3 deg stock, all grid points 20 Hz to the 20 kHz grid point inclusive; ±2 deg studio trick, grid points from 251.785 Hz (labelled 252 Hz) to the 20 kHz grid point inclusive | approved | e68f27db | e68f27db |
| `C3.json` | Static gain and boost against level | transient, settled | 24 (3 variants × 8 frequencies) | ±0.5 dB, every level and frequency; stock, studio trick and the direct path | approved | 98fa6eba | e68f27db |
| `C4.json` | Frequency response at level | transient, settled | 15 (3 variants × 5 levels) | ±0.5 dB, all grid points 20 Hz to the 20 kHz grid point inclusive; stock and studio trick | approved | 98fa6eba | e68f27db |
| `C5.json` | Maximum enhancement (boost against frequency), with its C3 check | derived from C1 | 2 (stock, studio trick) | ±0.5 dB; stock and studio trick | approved | e68f27db | e68f27db |
| `C6.json` | Detector timing after a level step | transient, level step | 4 (2 variants × 2 frequencies) | 10%, raw t10 and t90 where valid; stock and studio trick | **provisional** | 98fa6eba | e68f27db |

The full commits: e68f27db6e417988b16824f732639ae9a555f772 (writer for every fixture, and the
measurement commit of C1, C2 and C5) and 98fa6eba2085f4224e50449ffa2fef5b3e5276f0 (launch commit
of the large-signal run).

Notes on reading them:

- The direct path and the single-band variants are non-reference combinations, for internal
  correctness only (`internalCorrectnessOnly: true`).
- C3: a boost is a reference only where `boostValid` is true.
- C6: a time column holds seconds only where the time is valid; otherwise it is null, and the
  status and flag columns say why. `resolutionLimited` applies the 3-cycle rule, including
  where one crossing is not resolved and the other lies under 3 cycles after the step. No raw
  time is valid at the run's per-cycle resolution, so every raw time cell is null.
  `afterDrive` is a diagnostic, not the approved timing. No timing tolerance is proposed from
  raw. Whether afterDrive, or a finer re-analysis of the stored envelopes, may stand in is the
  operator's question (`docs/cat22/reference-curves.md`, "Timing sensitivity: a proposal for
  the operator"). The 10% stays provisional.

## Unsettled points

None. Every point settled under the 0.2% two-window rule:

| Fixture | Points | Unsettled |
| --- | --- | --- |
| C3 | 1704 | 0 |
| C4 | 465 | 0 |
| C6 | 32 steps, before and after the step | 0 |

C1, C2 and C5 are small-signal AC or derived from it, and have no settling.

## Regenerating

The writers refuse a dirty tree under `circuits/`, `lib/` and `tools/cat22-reference/` (this
directory excepted), so commit code first. The transient writer refuses any log whose
measurement manifest differs from the current files.

1. The large-signal run (C3, C4, C6 and the refined G4 sweep), detached:

   ```
   mkdir -p build/cat22-reference
   nohup bash tools/cat22-reference/run-all.sh > build/cat22-reference/run.log 2>&1 &
   ```

2. C3, C4 and C6, from the finished logs:

   ```
   bun tools/cat22-reference/write-transient.ts
   ```

3. C1, C2 and C5, with C5's check against the written C3:

   ```
   bun tools/cat22-reference/write-ac.ts --c5-check circuits/cat22/reference/fixtures/C3.json
   ```

The sensitivity record and the refined G4 sweep are not fixtures. They are in `docs/cat22/data/`
(`bun tools/cat22-reference/write-sensitivity.ts`;
`bun tools/cat22-reference/write-g4-refined.ts --merged build/g4-merged.json`).

`bun test tests/circuits/cat22-reference-fixtures.test.ts` validates every fixture here.

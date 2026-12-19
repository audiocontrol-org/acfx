# Adopted-model reference fixture

Generated: regenerate, never edit.

`adopted-model-reference.json` holds the frozen TypeScript reference's outputs for the adopted model,
`gain-corrected-exponential-all-with-elements`, for the C++ lab's equivalence tests (plan
`docs/superpowers/plans/2026-12-16-a-type-encoder-cpp-lab.md`, Tasks 3 and 14; design
`docs/superpowers/specs/2026-12-16-a-type-encoder-adopt-working-model-design.md` §3.2).

## Command

From `tools/a-type-encoder-research`: `bun scripts/cpp-reference.ts --write fixture` writes it and this README;
`bun scripts/cpp-reference.ts --check fixture` regenerates both in memory and compares them byte for byte.
The headers must be current first (`--write headers`): the fixture's stamps must equal theirs.

## Contents

Every number is a JSON number in 17-significant-digit text (an exact round trip). Every node voltage of
a detector trace is relative to its own solved rest (the reference's frame).

- `stamps`: the five stamps the generated headers carry (below). `options`: the adopted variant's options,
  read from `DETECTOR_VARIANTS` by id.
- `rests`, per band: `detectorRest(elementsCircuit(band, "exponential-all", CARD_ELEMENTS, baselineControlV), null)`:
  absolute node volts, d0, I_E0, I_B0, Vbe0, the anode drops, the branch currents, the largest KCL residual, and
  the 13-unknown solution `x` with its unknowns' names in order.
- `bursts`: each band's compressor alone at 48 kHz (`createCompressor`), from rest, on its stimulus node: a sine
  on the test scale (peak √2·10^(L/20) V, `testSineVolts`) for 30 ms (1440 samples), then 30 ms (1440 samples)
  of zero. Every sample of the input `x`, the output `y`, `controlVolts` and the four detector nodes
  (tp67, tp66, tp65, line, from `lastSample`). `controlVolts` is absolute: baselineControlV + line.
  Levels (dBV): -60, -45, -30, -15, 0, +9.5. Frequencies: band 1: 40 Hz; band 2: 1000 Hz; band 3: 5000 Hz; band 4: 15000 Hz.
- `replays`: the detector alone, open loop at 64 kHz from its own rest (`elementsRestState`, `elementsStep`),
  driven by the card's signed splitter drive a (`replayDrive`) of each detector-stages trace (four bands × zero
  signal, −45, −40 and −30 dBV), repeated (`periodic`) for 2 s (128000 samples). `drive` is a (1280 samples, one
  period); `window` is every sample of tp67, tp66, tp65 and the line over the last two periods (from
  `windowStart`, sample 125440, to 127999); `strided` is every 128th sample over the run (samples 127, 255, ..., 127999).
  The drive rule: step n, counted from 0, takes drive[n mod 1280] as a, at h = 1/64000 s.
  The four zero-signal replays have the line exactly 0.0 at every recorded sample: their drive is about 1e-8 V,
  below the resolution of a node near 3 V in the relative frame.
- `step`: the whole encoder, stock, at 48 kHz (`createBlockModel`, one sample per `process`), 1 kHz on pin 10
  at −50 dBV, stepping to −30 dBV at 0.25 s (sample 12000), 0.75 s (36000 samples) in all. Every sample of
  the input `pin10`, tp33, pin 8, pin 4 and the four control voltages. The taps are absolute signal volts
  (0 at rest, as the block model gives them); the control voltages are absolute (baselineControlV + line).

Counts, sample indices, bands, rates and frequencies are JSON integers; every other number is a double.

`line-response.json` (cpp-reference-line-response.ts) is a second, small check fixture: for every line
configuration (all 16, in table order) at 48 and 176.4 kHz, at 20, 200, 1000, 5000 and 15000 Hz, the line
node's phasor `[re, im]` for a unit phasor on each band input (`responses[frequency][band]`), from the block
model's netlist (`lineNetlist`) through `acSolve` at the bilinear-warped frequency (fs/π)·tan(π·f/fs). Its
rates and frequencies are written as doubles.

## The narrowing (decision 1, as the operator approved it)

The design asks for sine bursts per band at the C3 levels. This fixture takes 6 of C3's 71 levels and 1 of its
8 frequencies per band, as listed above. The alternatives were all 71 levels (about 140 MB at one frequency),
all 8 frequencies at the 6 levels (about 50 MB), or a binary format.

Operator, 2026-12-16: the fixture is 22.35 MB — bursts 10.4, replays 5.2, step 6.7 — accepted as is (plain
JSON); the 12 MB estimate counted only the bursts.

## Stamps

- model fingerprint: `077f13213db8e0f0`
- generator scripts (sha256 over scripts/cpp-reference*.ts, in name order): `9ce2c4524fe450c3c700e838bfd2d35592819f22799cfa72f1efb0347bdee7a7`
- generated coefficients (sha256, as the headers define it): `4169e2ebca0ab166371752daaf842ad0d2f79f0b9a8513383e79f18352373e52`
- card-values.json (sha256): `1973acacd99a33d93df31b0b051685c6d62d388cc1f555da9881da18fc7e7576`
- gain-law-fit.json (sha256): `f943ba84b3fa5a0852bcc0b9c11a364c34d318c46999d725bfb02b0c3aab0ff5`

# A-type encoder effect

`acfx::ATypeEncoderEffect` (`a-type-encoder-effect.h`) is a simulation of a four-band A-type noise-reduction
encoder card, built as an `acfx::Effect`. It runs one real-time engine per channel
(`core/primitives/a-type-encoder/`), in mono or stereo, at 44.1, 48, 64, 88.2, 96, 176.4 and 192 kHz. Any other rate
or channel count makes `prepare` throw, and the message names what is supported.

The model is validated against the circuit simulation (`docs/a-type-encoder/research/`); there is no hardware to
measure against.

The design is `docs/superpowers/specs/2026-12-17-a-type-encoder-core-effect-design.md` ("design §n" below), and the
plan is `docs/superpowers/plans/2026-12-17-a-type-encoder-core-effect.md`.

| File | Holds |
|---|---|
| `a-type-encoder-parameters.h` | The parameter table and the reference positions |
| `a-type-encoder-calibration.h` | The level mapping |
| `a-type-encoder-configuration.h` | The latched configuration, its ramps, and the pending values (a seqlock) |
| `a-type-encoder-status.h` | The reference indicator, the real-time warning, the failure flag and the counters |
| `a-type-encoder-presets.h` | The presets |
| `a-type-encoder-level-match.h` | The Level match tracker: the loudness gap and the gain's motion |
| `a-type-encoder-effect-mix.h` | The output mix: NR in against NR out, with the Level match factor |
| `a-type-encoder-effect.h` | The effect |

The adapters:
- the `atype` CLI, in `adapters/cli/`;
- the "acfx A-Type Encoder" plugin, in `adapters/plugin/`.

## Parameters (design §4.1)

One table drives the plugin and the CLI.

| Parameter | Range | Default | Reference position |
|---|---|---|---|
| Input | −24 to +24 dB | 0 dB | 0 dB |
| Output | −24 to +24 dB | 0 dB | 0 dB |
| Reference | −30 to −10 dBFS RMS | −18 | −18 |
| Band 1 to 4 | off / on | off, off, on, on (Studio trick) | none (see below) |
| Amount | 0 to 100 % | 100 % | 100 % |
| Stereo link | independent / linked | independent | independent |
| Bypass | off / on | off | off |
| Band 1 to 4 correction gain | −12 to +6 dB | 0 dB | 0 dB |
| Detector timing | 0.25× to 4×, logarithmic | 1× | 1× |
| Level match | off / on | on | none (see Level match) |

- **The band switches** have no reference position of their own. The reference indicator instead requires a
  hardware-reference band combination, which today is all four bands on.
- **Reference positions under float automation.** A continuous value within 1e-5 of its range of its reference
  position is taken as that position (operator, 2026-12-17).
- **Amount** scales the correction term (tp61) in the output sum. At 100 % the engine is unchanged.
- **A band's correction gain** scales that band's output into the summing line, after its detector tap. Its minimum
  is not "band off": the band switch is.
- **Level match** has no reference position: it never changes the encoded sound, so it does not enter the
  reference indicator.
- **Reference indicator** (design §4.3). It is true only when all of the following hold:
  - every control that has a reference position is at it (Stereo link is ignored in mono);
  - the band combination is a hardware-reference one (today only all four on);
  - nothing is ramping or crossfading.

## Level mapping (design §5)

- A sine at L dBFS RMS stands for 0.300 × 10^((L − Reference)/20) V RMS at the card's input (pin 10).
- The input is multiplied by the Input gain and by k(Reference), in double precision.
- The output is pin 4 divided by the same k, then multiplied by the Output gain. The card's own gain therefore shows
  as it is (R3).
- Digital full scale stands for **FS = −10.46 − Reference + Input dBV RMS** at pin 10:
  - **+7.54 dBV at the defaults**;
  - +43.5 dBV at the extremes (Reference −30, Input +24), inside the engine's input range of +60 dBV.

## Real-time warning, ceilings and build identity (design §5)

- **The warning.** At `prepare` the effect looks up the pinned ceiling C for its build, rate, engine path (scalar or
  AVX2, chosen at run time), channel count and, in stereo, Stereo link. It reports one of:
  - **warning** when FS > C − 6 dB;
  - **within** otherwise;
  - **unmeasured** where no row is pinned.
- **The table.** The ceilings are measured and pinned in `core/primitives/a-type-encoder/a-type-encoder-ceilings.h`,
  on an AMD Ryzen 3 3100. A ceiling is the loudest level at pin 10 at which every 32-sample block stays within its
  budget, and each failing level is confirmed by a 2-of-3 vote. Nothing is measured at run time.

The tables below are in dBV; "floor" means −40 dBV itself fails, so real time always warns. The marks †, ‡ and \* are
explained in design §5.

Mono, scalar / AVX2:

| Rate | x86_64 | x86_64_v3 |
|---|---|---|
| 44.1 kHz | +36† / +42 | +37 / +41 |
| 48 kHz | +32 / +38 | +33 / +38 |
| 64 kHz | −40 / +34 | −31\* / +34 |
| 88.2 kHz | −38 / +37 | −37 / +36 |
| 96 kHz | −38 / +38 | −36 / +37 |
| 176.4 kHz | floor / −28 | floor / −27\* |
| 192 kHz | floor / −28 | floor / −29 |

Stereo, AVX2 (every scalar stereo row is at the floor on both builds):

| Rate | x86_64 unlinked | x86_64 linked | x86_64_v3 unlinked | x86_64_v3 linked |
|---|---|---|---|---|
| 44.1 kHz | +32 | +34 | +32 | −28‡\* |
| 48 kHz | +29 | +33 | +29 | +32 |
| 64 kHz | −37\* | −32\* | −35\* | −32\* |
| 88.2 kHz | −36 | −36 | −36 | −36 |
| 96 kHz | −36 | −36 | −36 | −36 |
| 176.4 kHz | floor | floor | floor | floor |
| 192 kHz | floor | floor | floor | floor |

Each linked row pins the lower of two measurements: the same signal on both channels, and channel 1 10 dB below
channel 0.

**At the defaults (FS +7.54 dBV), "within" needs C ≥ +13.54 dBV:**
- Mono is within at 44.1 and 48 kHz on both paths, and at 64, 88.2 and 96 kHz on AVX2.
- Mono warns on the scalar path from 64 kHz up, and on every path at 176.4 and 192 kHz.
- Stereo is within at 44.1 and 48 kHz on AVX2, unlinked and linked, except x86_64_v3 at 44.1 kHz linked.
- Stereo warns everywhere else.

**The build identity rule.** Only a build with the measured flags reads the table:
- **The flags:** `-O3 -ffp-contract=fast`, from GCC or Clang, outside Debug, with no link-time optimisation, no
  sanitizer, no fast-math and no other `-march` than the baseline or `-march=x86-64-v3`, on Linux x86-64.
- **How a target gets them:** it calls `acfx_use_a_type_encoder_measured_flags(<target>)`
  (`cmake/acfx-a-type-encoder-build.cmake`) exactly once. The CMake check defines
  `ACFX_A_TYPE_ENCODER_MEASURED_FLAGS`.
- **How the name is chosen:** the compiler's own macros pick the name, in
  `core/primitives/a-type-encoder/a-type-encoder-build-identity.h`:
  - `x86_64` for the baseline;
  - `x86_64_v3` for exactly `-march=x86-64-v3`;
  - none otherwise.
- **Everything else** (Debug, other flags, macOS, Windows, ARM) reads "unmeasured", never a pass and never a broken
  build. The design's §5 has the full list.
- **Where it is used:** the `atype` CLI and the plugin's shared code call the helper. The desktop and cli presets set
  no `-march`, so they are `x86_64`. The effect reports its identity in `status().build`.
- **Where it can't leak:** ctest `a_type_encoder_measured_flags_targets` checks that no other target compiles with
  the macro. It is registered only with the Makefile and Ninja generators, which write `compile_commands.json`.

## Stereo cost

A stereo instance runs two engines, so its worst block can be up to about twice one channel's (R5). The stereo
ceilings above are measured as the effect runs: per sample, alternating channels, unlinked and linked.

The effect's own cost over the bare engine was measured at 48 kHz on x86_64 (2026-12-18, `the effect's cost…` in
`tests/core/a-type-encoder-effect-benchmark-test.cpp`). The machine was shared and heavily loaded (load 9.6), so
these figures are indicative only. The full output, command and machine are recorded in
`docs/a-type-encoder/research/data/effect-cost.txt`.

| Measure | AVX2 | Scalar |
|---|---|---|
| Effect overhead over the bare engine, blocks of 32 | +0.21 % | +0.72 % |
| Effect overhead over the bare engine, blocks of 512 | +6.84 % | +0.65 % |
| Worst 32-sample block, stereo against mono | 1.81× | 0.89× |

- The target for the overhead is under 5 %. The +6.84 % at blocks of 512 is the only figure over it, and it was
  taken under load.
- In the scalar run the mono worst block (1.75 ms) exceeded the 32-sample budget (0.67 ms). Scalar mono at 48 kHz
  is pinned at +32 dBV, not at the floor, so this points to the machine load, not to the ceilings. The 0.89×
  stereo/mono ratio has the same cause.

## Stereo link (design §7)

- **The law.** In each band, each channel's attenuator takes Vc_eff = max(Vc_own, Vc_other).
- **The lag.** Vc_other is the other channel's committed control voltage from the previous sample: a one-sample lag,
  23 µs at 44.1 kHz (R7).
- **Independent mode** is bit-identical to running each channel alone.
- **Switching** the link crossfades over 20 ms. The linked input is Vc_own,prev + a·(Vc_other − Vc_own,prev), with a
  running from 0 to 1, or from 1 to 0.
- **Mono** ignores the link setting.

## Configuration changes (design §6)

- `setParameter` writes a pending value.
- At the start of `process`, a whole committed set is latched as one `Configuration`. A partial set is never
  processed.
- The gains and k ramp over 20 ms.
- A band-mask change crossfades the old and new summing lines over 20 ms. All four compressors always run (R6).
- Bypass crossfades to dry over 20 ms, and the engine keeps running.
- Level match switches over 20 ms (see Level match).
- Detector timing latches at the block boundary.
- Block size never changes the output.

## Failure handling (design §8)

- **During the block.** When a channel's engine records a solve failure, that channel's wet output is silenced for
  the rest of the block: its output is (1 − wet)·f·x, where f is the Level match factor (1 with Level match off).
  That is zero when not bypassed, and exactly the dry input, matched, with Bypass fully on. Its encoded signal is
  not measured for the rest of the block (see Level match).
- **Recorded.** A sticky flag keeps the first failure's `SolveStatus` and its channel. Failures, resets and rescues
  are counted.
- **Restored.** At the next block the engine is restored from its rest copy. When linked, both channels are restored.
- **Cleared.** `clearFailure()` clears the flag.
- **Wrong channel count.** A block with a channel count other than the prepared one is silent and flagged.
- **No NaN** ever reaches an output.
- **Subnormals.** The engine flushes its own subnormals after every sample (`subnormal-flush.h`), so no adapter needs
  FTZ/DAZ.

## Metering

Plugin panel plan, Task 2 (`a-type-encoder-meters.h`). After every processed block the effect pushes one
`MeterFrame` into `meterRing()`, a lock-free single-producer ring of 1024 frames (`primitives/metering/frame-ring.h`).
The message thread drains it.

- **Levels.** Each channel keeps a running peak and sum of squares of three signals:
  - the input, before Input gain;
  - the card level, x·g_in, which feeds the reference-level meter;
  - the written output.

  The frame's peak is the maximum over channels. Each sum of squares comes from the louder channel. Levels use
  the AES17 scale of `a-type-encoder-calibration.h`: a full-scale sine is 0 dBFS RMS, and the level is
  10·log10(2·sum/samples) dBFS. A −20 dBFS RMS sine has peak 0.1.
- **Band compression.** For each band, 1 minus the attenuator factor at the band's effective control voltage
  (`RealtimeEncoder::bandAttenuatorFactor`), read once per channel at the end of the block. The effective voltage
  is the one the attenuator uses: the band's own running control voltage, or its linked control voltage when the
  stereo link is on and that is higher. So with the link on, both channels read the louder channel's clamping.
  The value is:
  - 0 when the band passes quiet material at full enhancement;
  - rising towards 1 as the band's compressor clamps;
  - clamped to [0, 1], taking the maximum over channels (the more compressed one);
  - 0 for a band that is off. A failed channel, not yet restored, adds nothing.

  Measured with band 4 alone and a 10 kHz tone, after 0.5 s at 48 kHz: 0.00000 at Reference −40 dB and 0.99022 at
  Reference +10 dB (AES17 levels: −58 and −8 dBFS RMS).
- **Status bits.** Each frame copies the status after its block: reference, the real-time warning, failed, the
  failed channel (`failedChannel`, 0-based, −1 when none; the panel names it, "Solve failed on channel 2") and
  channel mismatch. A channel-mismatched block pushes a frame with no levels.
- **Level match.** Each frame carries `levelMatchDb`, the gain applied to the NR-out side at the block's last
  sample (20·log10 f; 0 while the factor is 1), `levelMatchOn`, whether Level match is on (latched), and
  `levelMatchClamped`, true when the applied gain is held at the ±48 dB limit because the measured gap is beyond
  it (Level match on and its switch settled). A channel-mismatched frame carries them too.
- **Full ring.** When the ring is full the frame is dropped and counted (`dropped()`); `process` never waits.
- **Output.** Metering only reads, so the output is unchanged, bit for bit.
- **Cost.** Per sample: a peak and a sum of squares for each measured signal. Band compression is read once per block.
- **Clear request.** `requestClearFailure()` may be called from any thread. The audio thread calls `clearFailure()`
  at the start of its next `process()`. `clearFailureRequested()` is true until then.

## Level match

Level match plan `docs/superpowers/plans/2026-12-19-a-type-encoder-level-match.md`, design
`docs/superpowers/specs/2026-12-19-a-type-encoder-level-match-design.md`. With Level match on, the NR-out (dry)
side plays at the encoded signal's loudness, so NR in-out compares sound, not level. The encoded side is never
touched (operator choice A).

- **The measure.** BS.1770 K-weighting (the pre-filter shelf, then the RLB high-pass), with coefficients derived for
  the prepared rate at every supported rate (`primitives/metering/k-weighting.h`). Loudness is
  −0.691 + 10·log10(Σ over channels of the channel's mean square), every channel weighted 1.0, so stereo is one
  loudness per signal and one gain for both channels.
- **The signals.** The dry input x, and the encoded signal at the effect output: (pin 4 / k)·g_out, the wet path with
  Output gain. Both are measured on every sample, NR in or out, Level match on or off. A channel failed this block
  is not measured (neither meter hears it).
- **The window.** Short-term, 3 s, updated every 100 ms of samples (30 hop sums; fewer until 30 have filled;
  `primitives/metering/short-term-loudness.h`).
- **The gate.** While either reading is below −70 LUFS, the target holds its last value, so silence and fades to
  nothing leave the gain where it was.
- **The clamp.** The target is L_wet − L_dry, clamped to ±48 dB. The slew limit holds while clamped. Once g
  reaches the limit with the last gated gap beyond it, the meter feed's `levelMatchClamped` is true and the panel's
  readout says so: the match is incomplete there. The operator chose the ±48 dB limit on 2026-12-19 so the match covers the reach of the Input and Output
  controls (each ±24 dB).
- **The motion.** The gain g moves toward the target per sample, so block size never changes it:
  - while the dry signal is audible (Bypass on or crossfading), by at most 1 dB/s;
  - while NR is fully in and settled, by a one-pole of 20 ms, so g is on the target when you switch. The target
    is the 3 s short-term average, so for up to about 3 s after the material changes it still partly reflects
    the earlier material; switching NR out in that time, g then corrects at the slew rate.
  Both land exactly on the target.
- **The switch.** The applied factor f = 1 + m·(10^(g/20) − 1), where m ramps between 0 (off) and 1 (on) over the
  effect's 20 ms. Off settles at exactly 1. The tracker runs while Level match is off, so switching it on starts
  from the measured gap.
- **Applied.** The dry term of the crossfade becomes (1 − wet)·f·x, and with Bypass fully on the output is f·x.
  When f is exactly 1 the mix evaluates the expressions it had before Level match, so with Level match off the
  output is bit-identical to before, and with NR fully in it is bit-identical whether Level match is on or off.
- **Reset and prepare.** A `prepare` whose sample rate or channel count differs from the previous `prepare`'s (or
  the first one) clears the filters and the history and sets g to 0 dB. A `prepare` with the same rate and channel
  count (a new block size, a host reactivating or rendering offline) keeps g, the target, the history and the
  filters. `reset()` keeps them too: some hosts reset at every transport start. Either way, if a meter's state is
  not finite (an overflow), `reset()` starts the meters fresh, keeping g.
- **Readout.** `levelMatchDb()` is the applied gain in dB at the last processed sample (20·log10 f); the meter feed
  carries it (see Metering).
- **The values.** Limit ±48 dB; gate −70 LUFS; slew 1 dB/s; follow time constant 20 ms; window 3 s in 100 ms hops;
  switch 20 ms (`kLevelMatchLimitDb`, `kLevelMatchGateLufs`, `kLevelMatchSlewDbPerSecond`,
  `kLevelMatchFollowSeconds` in `a-type-encoder-level-match.h`).
- **The CLI** has no flag for it: it has no Bypass, so Level match never changes its output. Its metadata lists the
  parameter with the other rows.

## Presets and classes (design §9)

| Preset | Bands | Class |
|---|---|---|
| Original encoder (hardware reference) | 1 2 3 4 | hardware-reference baseline |
| Studio trick (estimated), **the default** | 3 4 | estimated |
| Presence (estimated) | 3 | estimated, non-reference |
| Air (estimated) | 4 | estimated, non-reference |

- **What a preset sets.** Every parameter except Bypass and Level match: its bands as listed, everything else at
  its reference position. A recall is one atomic configuration.
- **Bypass.** Operator decision, 2026-12-18: presets leave Bypass alone. The one rule is `presetSetsParameter`
  (`a-type-encoder-presets.h`):
  - the effect's `applyPreset` writes only the parameters it names;
  - `atype --preset` starts from `presetValues(preset, defaults)`, which takes Bypass from the defaults;
  - the plugin's programs set only the parameters the effect's `presetSetsParameter` hook names
    (`forEachProgramValue`, `adapters/plugin/plugin-effect-traits.h`).
- **Level match.** Presets leave it alone too, for the same rule: it is a listening aid, not part of the sound.
  `matchesPreset` ignores it.
- **Labels** carry their class.

## Known limits

- **192 kHz and 176.4 kHz** are not real time on this machine: AVX2 mono is −28 / −27 dBV or below, every other row
  is at the floor, and the warning is raised at the defaults.
- **The scalar path at 64 kHz and above** (96 kHz among them) is −31 dBV or below in mono and at the floor in stereo,
  so it warns. A CPU without AVX2 runs the scalar path.
- **Unmeasured platforms** read "unmeasured": macOS (Intel and Apple Silicon, arm64), Windows, other ARM, and any
  build without the measured flags.
- **Ceiling rows that are not monotonic** (marked \*): levels above the pinned ceiling passed again. They are pinned
  as the search found them, and their treatment is open (design §13).
- **Ceilings read slightly optimistic with metering.** The pinned ceilings were measured before the meter feed
  existed. Metering adds a small per-sample and per-block cost, and the ceilings were not re-measured
  (operator, 2026-12-18: meters kept cheap, no re-measurement this round).
- **Ceilings were measured before Level match.** Its measurement adds four biquads per channel per sample (two
  K-weighting filters, each a shelf and a high-pass, for the dry and the encoded signal) and a pow while the gain
  moves. The ceilings were not re-measured (design §6: re-measuring is not a gate).
- **A CLAP host's own bypass plays the unmatched input.** clap-juce-extensions never marks NR in-out
  `CLAP_PARAM_IS_BYPASS`, so a CLAP host's bypass is a hard switch around the plugin, and Level match cannot act on
  it. In CLAP, use the panel's NR in-out button. AU and VST3 hosts' bypass drives NR in-out, so it is matched.

## The `atype` CLI (`adapters/cli/`)

```
atype encode in.wav out.wav [--preset original|studio-trick|presence|air] [--bands 3,4]
      [--input-gain dB] [--output-gain dB] [--reference dBFS] [--amount pct] [--band-gain n=dB]
      [--timing x] [--link] [--engine-path automatic|scalar] [--format f] [--metadata out.json]
```

- **What it runs.** The effect, in blocks of 512.
- **Flags.** Every flag goes through the parameter table, and a value outside a parameter's range is refused. There
  is no `--bypass`.
- **Formats.** Mono or stereo WAV; 16-, 24- and 32-bit integer and 32-bit float. Integer output uses the plain PCM
  header, not WAVE_FORMAT_EXTENSIBLE.
- **Metadata JSON:** the configuration, the reference status, the rate, path, ceiling and warning, the counters, and
  the build stamps.
- **Exit codes:**

| Code | Meaning |
|---|---|
| 0 | Success |
| 1 | Internal error |
| 2 | Usage error (a bad flag or value, including an unknown `--format`) |
| 3 | Input unreadable |
| 4 | Input unsupported |
| 5 | Output unwritable |
| 6 | Engine failure (the output is kept) |
| 7 | The output would exceed RIFF WAV's 4 GiB (RF64 is not written) |

How the outputs are written (`adapters/cli/atype-main.cpp`):
- **Committed together.** Each output is written to a temporary file beside it and renamed over it only when the
  whole run succeeded. The audio and the metadata are committed together: if either cannot replace its target, both
  are put back.
- **Directory and target.** The output's directory must be writable: a writable file in a read-only directory is
  refused (exit 5), as is a file that is not writable, or a directory.
- **The replaced file is a new file.** It keeps the permission bits, but not the owner, ACLs or extended
  attributes. Other hard links keep the old contents.
- **Symbolic links** are written through. A dangling link is refused.
- **Interruptions.** SIGINT and SIGTERM remove the temporary files, so existing files stay as they were. SIGKILL can
  leave a `.<name>.atype-tmp-<pid>-<n>` file.
- **Devices.** `/dev/null` may take both outputs. A FIFO, socket or terminal as the audio output is refused before
  encoding.

## The plugin (`adapters/plugin/`)

"acfx A-Type Encoder": VST3 and CLAP, built and tested on Linux; all three formats (AU, VST3, CLAP) build on macOS
(Apple Silicon). On macOS the AU bundle builds, installs and ad hoc signs (`codesign --verify --deep` passes), but
`auval -v aufx Aate Acfx` could not find it: no third-party AU at all was registered on that machine (`auval -a`
lists Apple's only), so AU validation and loading in a host are still unverified. PLUGIN_CODE `Aate`, CLAP id
`org.acfx.a-type-encoder`, VST3 sub-category Fx|Dynamics.

- **Parameters.** The host sees the table above. The IDs are the parameter names (version 1), and they are pinned by
  a test. Typed text is read in each parameter's units (kHz, ms and x are accepted); other text is rejected.
- **Layouts.** Mono or stereo, the same in and out.
- **Programs.** The four presets, in the host's program list. Choosing one sets every parameter but Bypass and Level
  match through the host-parameter path, as one transaction.
- **Session state.** Every parameter and the program, as versioned XML:
  - a blob in an unknown format is refused, with nothing changed;
  - missing or unknown values take their defaults;
  - a restore is applied as one transaction, safely while audio runs.
- **Bypass.** The host's bypass is the effect's own click-free Bypass (`getBypassParameter`):
  - **VST3:** the DAW's bypass button drives it.
  - **AU:** JUCE's AU wrapper maps it in the same way as VST3, but it is not verified in an AU host (auval did not register the bundle on the macOS test machine).
  - **CLAP:** hosts still show their own bypass as well. clap-juce-extensions never marks a parameter
    `CLAP_PARAM_IS_BYPASS`, so in a CLAP host the host's bypass is a hard switch and "Bypass" is an ordinary
    parameter. The host's bypass therefore plays the unmatched input (see Known limits).
- **FTZ/DAZ.** The plugin sets none for this effect, because the engine flushes its own subnormals. Its output then
  equals the effect's own, unless the host itself runs with DAZ, which changes only subnormal inputs (about
  −750 dBFS).
- **A rate the effect refuses** (for example 32 kHz): the plugin is silent until a supported rate is prepared, and the
  message is logged (operator, 2026-12-18). The plugin's `reset()` is the effect's reset.
- **Editor.** A dedicated panel, drawn in code with JUCE and resizable. It has:
  - lit square buttons for NR in-out (Bypass) and Bands 1 to 4; a band's button also glows with how much that band
    is enhancing now (enhancement, not gain reduction), and shows none when the band is off;
  - Input, Output and Amount knobs, a preset selector (the host's program; it reads "modified" when any parameter
    the preset sets has moved off it), and an advanced drawer with the four correction gains, detector timing,
    Reference and Stereo link (not operable in mono);
  - meters: a VU-style reference-level meter (0 at a sine at the Reference level, after Input; VU ballistics,
    300 ms to 99 %, on linear amplitude as a VU needle follows voltage), input and output
    level meters in dBFS (the louder channel in stereo), fed by the effect's meter feed (see Metering);
  - status: the reference lamp, the real-time warning ("unmeasured" is shown as such), a way to clear a solve
    failure, and a note when the sample rate is unsupported;
  - values shown while dragging, typed values, double-click to the default, and accessibility names and keyboard
    focus on every control.
- **Gain link.** A chain-link toggle between the Input and Output knobs: turning one by a number of dB moves the
  other by the opposite amount, so the gain added stays the same. It is panel-only and is saved with the project as
  editor state, not as a host parameter. Known limits, by decision:
  - at a knob's ±24 dB limit the follower stops and the link shows it no longer matches; the offset is kept as it
    stands;
  - host automation of one knob, a preset recall and the CLI do not move the other knob; a later in-effect gain link
    is meant to fix that;
  - it matches the gain added, not the encoder's enhancement: driving the input harder still changes how much the
    bands lift quiet detail.
- **Licence.** acfx is GPL-3.0-or-later. The plugin binaries are built on JUCE 8, which is AGPL-3.0 (or commercial),
  so they are distributed under AGPL-3.0 terms (operator decision; see `THIRD-PARTY-LICENSES.md`).

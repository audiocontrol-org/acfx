# A-Type Encoder: level-matched NR in-out — design

Status: approved by the operator, 2026-12-19.

## 1. Intent

The operator compares the encoder in and out by ear, using NR in-out (the effect's Bypass) or the DAW's bypass,
which drives the same parameter. Louder sounds better, so an unmatched comparison misleads. The encoder adds
level that depends on the program: quiet passages get several dB, mostly in the highs, while loud passages get
almost nothing. A fixed trim can't fix that.

The operator's words: "Having matched levels when listening to the effect in and out is critical to making
judgements free of the loudness bias. Ideally, it would be switchable."

## 2. Goals

- With **Level match** on, the NR-out signal plays at the same perceived loudness as the NR-in signal. The match
  tracks the program slowly and continuously.
- It can be switched, as a plugin parameter.
- Switching NR in-out stays click-free and level-smooth, using the effect's existing 20 ms crossfade.
- The panel shows the gain currently applied to the NR-out side.

## 3. Non-goals and anti-goals

- **Non-goal:** changing the encoded sound. With NR fully in, the output is bit-identical whether Level match is
  on or off (operator choice A: the NR-out side is adjusted, never the NR-in side).
- **Non-goal:** an auto gain on the encoded output (choice B, rejected).
- **Non-goal:** a loudness meter, integrated LUFS readout or true-peak handling.
- **Non-goal, a documented limit:** a CLAP host's own bypass. clap-juce-extensions never marks NR in-out
  `CLAP_PARAM_IS_BYPASS`, so a CLAP host's bypass is a hard switch that plays the unmatched input. The operator
  works mostly in AU and VST3, whose host bypass drives NR in-out. In CLAP, use the panel's NR in-out button. The
  README's plugin section records this.
- **Non-goal:** a CLI flag. The CLI has no bypass, so Level match has no effect there.
- **Anti-goal:** a match that acts like a compressor. A fast match would undo the encoder's effect on dynamics,
  and you would be comparing the wrong thing.
- **Anti-goal:** pumping or wandering. The gain must not swing during silence or fades to nothing, and a level
  jump when switching is unacceptable.
- **Anti-goal:** any change to the output with Level match off. The output must be bit-identical to today, so the
  existing goldens and the byte-identical CLI comparison still hold.

## 4. Decisions

### Operator's decisions

- **Choice A.** The dry (NR-out) path is scaled to match the encoded output. The encoded path is untouched.
- **Switchable.** On by default, on the controller's recommendation, which the operator accepted ("your
  recommendation"). The DAW's bypass, which drives NR in-out, therefore also plays the matched dry signal while
  Level match is on.

### Controller's calls (operator may correct)

- **Where it lives: in the effect** (`core/effects/a-type-encoder/`), the only place that has the encoded signal
  while NR is out. The engine keeps running under bypass. The plugin adapter sees only the mixed output, so it
  cannot measure the encoded loudness during NR out.
- **Measure** (operator: "RMS or LUFS or something"):
  - **Weighting:** BS.1770 K-weighting, the high-shelf pre-filter plus the RLB high-pass, with coefficients
    computed for the prepared rate at every supported rate.
  - **Two signals:** the dry input x, and the encoded signal at the effect output, the wet path including Output
    gain. The match targets what you hear in each state.
  - **Channels:** stereo uses BS.1770 channel weights of 1.0 per channel, and the two channels are summed into one
    loudness per signal. One gain then applies to both channels, so the stereo image is not shifted.
- **Averaging:** about 3 s, the short-term loudness window. The window's shape (sliding, or a block-sum ring) is
  the builder's choice, within the limits in §6.
- **Gain:** the target is g_dB = L_wet − L_dry, clamped to ±48 dB (the operator widened this from ±12 dB on 2026-12-19, so the match covers the Input and Output controls' reach, each ±24 dB).
- **How g moves (builder check, controller's call):**
  - While the dry signal is audible (wet < 1), g is slew-limited so it never jumps. The builder starts at about
    1 dB/s each way and records the value in the README.
  - While NR is fully in (wet = 1), the dry term is zero, so g follows the target quickly, without the slew
    limit. Use a short smoothing so g stays continuous: a 20 ms one-pole, which reaches the target within about 100 ms
    of the target moving. The target itself is the 3 s short-term average, so after the material changes it takes
    up to about 3 s to read the new gap: switch to NR out sooner and g starts from a gap partly measured on the
    earlier material, then corrects at the slew rate.
- **Fades (controller's call):** g follows the 3 s measurement down a fade. The encoder's gap really is larger on
  quieter material, so following it is the correct match for what you are hearing. There is no relative gate. If
  you switch NR out at the start of a loud passage after a long quiet tail, g corrects at the slew rate. While NR
  is in, it has already caught up.
- **Hold:** when either signal is below an absolute gate of about −70 LUFS (BS.1770's absolute gate), the target
  holds its last value, so silence doesn't move g.
- **Start and reset (controller's call):**
  - After a `prepare` whose sample rate or channel count differs from the previous `prepare`'s (a rate or layout
    change, or the first `prepare`), the filters and loudness history start fresh and g starts at 0 dB. A
    `prepare` with the same rate and channel count (hosts also call it for a new block size, reactivation or an
    offline render) keeps g, the target, the history and the filters, as `reset()` does (final review, finding 2).
  - `reset()` keeps g and the loudness history. The plugin passes the host's reset straight through, and some
    hosts call it at every transport start, so convergence must not restart on every play.
- **Switching Level match itself (controller's call):**
  - The switch ramps the applied gain between 1 and g over the effect's usual 20 ms, like its other switches. It
    is a deliberate change the operator expects to hear at once.
  - Off settles at exactly 1.0, which keeps the bit-identical guarantee.
  - Measurement runs while Level match is off too, so switching it on starts from the current measured gap.
- **Applied:** the dry term of the crossfade becomes (1 − wet)·g·x.
  - **NR fully in (wet = 1):** the output is exactly today's.
  - **Level match off:** g is exactly 1, so the output is today's bit for bit, including the `dryOnly` failure
    path.
  - **A failed channel** keeps the rule that the wet part is silenced and the dry part is kept, now (1 − wet)·g·x.
- **Measurement runs whenever processing runs,** NR in or out, so the gap is already known when you switch.
- **Parameter:** `Level match`, discrete off/on, default on, appended to the end of the parameter table so
  existing indices and automation keep their meaning.
  - Presets leave it alone, like Bypass (`presetSetsParameter`).
  - A session saved before it existed restores it at its default (the plugin state reader already fills missing
    parameters with defaults).
- **Meter feed:** `MeterFrame` gains the applied match gain in dB, plus whether matching is active (Level match
  on).
- **Panel:**
  - A small Level match toggle near NR in-out, styled like the panel's existing switches.
  - A readout of the NR-out gain, e.g. "match +3.1 dB", shown dim while NR is in and bright while NR is out.
  - Layout and look go through the `/frontend-design` skill (Commandment 4) and are recorded in
    `docs/a-type-encoder/panel-visual-design.md`.
  - Screen readers get the toggle's state and the readout's value, and both join the Tab order next to NR
    in-out.

## 5. Approaches considered

- **In the effect (chosen).** The only place where both signals exist in every state, and where the gain can go
  inside the bypass crossfade.
- **In the plugin adapter only (rejected).** The adapter sees only the mixed output. With NR out it has no encoded
  signal to measure, and scaling the output after the crossfade would also scale the encoded part mid-crossfade.
- **Matching the encoded side to the input (choice B, rejected by the operator).** It would make the trim part of
  the render and move it with the program.

## 6. Constraints

- **Real-time safety:** no allocation or locks in `process()`. The averaging state is sized at prepare for the
  highest supported rate, or uses block sums, so nothing grows with the rate at run time.
- **Core stays platform-independent.** No JUCE in core.
- **File size:** within about 300–500 lines. `a-type-encoder-effect.h` is already about 464 lines, so the
  K-weighting filter and the loudness tracker go in their own headers, under `core/primitives/` if they are
  general.
- **Block-size independence:** the effect's rule that block size never changes the output holds for the match
  gain as well.
- **Cost:** small, about four biquads per channel plus sums. The real-time ceilings measured earlier may shift
  slightly; re-measuring is not a gate (the operator said "keep the meters cheap"), but the README notes it.

## 7. Tests the builder must include

- **K-weighting:** the response at 1 kHz, 100 Hz and 10 kHz matches the BS.1770 filter within tolerance, at
  48 kHz and at least one other supported rate.
- **Loudness:** a 997 Hz sine at −20 dBFS reads about −23 LUFS at 48 kHz on one channel, the standard
  calibration check, within a tolerance the builder states.
- **Convergence:** program material, such as the bitid test signal's tone sections or a quiet sine, with NR out
  and Level match on. After settling, the output's K-weighted loudness is within 0.5 dB of the same material with
  NR in.
- **NR in:** the output is bit-identical with Level match on and off.
- **Level match off:** the output is bit-identical to the effect before this change, using the existing goldens
  plus a same-machine old-versus-new comparison.
- **Hold:** silence after program leaves g unchanged, and once the signal falls below the gate, g does not move
  past its value at the gate.
- **Slew:** while NR is out, g is limited to the slew rate. While NR is in, g reaches its target within about
  100 ms.
- **Reset:** `reset()` keeps g. `prepare` keeps g when the rate and channel count are unchanged, and starts g at
  0 dB when either changes.
- **Switching Level match:** on to off with NR out ramps the gain to exactly 1.0 over 20 ms. Off to on starts from
  the measured gap.
- **Clamp:** a gap over 48 dB clamps to ±48, and the slew limit holds.
- **Block size:** the same input in different block sizes gives an identical output and an identical g.
- **Real-time:** no allocation in `process()`, using the existing allocation guard tests.
- **Plugin:** the parameter exists, defaults on, is left alone by presets and restores at its default from an old
  session.
- **Panel:** the toggle follows the parameter, the readout shows the gain from the feed, and the accessibility
  state and Tab order are right.

## 8. Left to the builder

- The averaging window's implementation and the exact slew values, recorded in the README.
- The exact panel layout, through `/frontend-design`.
- Whether the K-weighting filter lives in `core/primitives/` (general) or under the effect.

# A-Type Encoder band lamps: state and activity separated — design

Status: approved by the operator, 2026-12-19.

## Why

The operator could not tell what the band buttons' brightness meant. With no audio an "on" band
was at full brightness; with audio the brightness moved with "something" in the band. The cause:
the glow showed each band's attenuator factor (its boost), which is highest at silence and falls as
the band's signal rises, the opposite of every meter an engineer knows. And one light carried two
meanings at once, "this band is on" and "how hard it is working", with no cue for either.

## Goal

Each button's light answers two questions, with one indicator each:

- **Is the band on?** Whether the lens is lit at all.
- **How hard is it working?** How far the lens's inner light and the perimeter glow rise above the
  on-state baseline.

## The design (operator's, refined in conversation)

- **Off:** the lens is unlit (the band's colour still faintly readable, as today), no perimeter glow.
- **On, at rest:** a steady minimum inner illumination, no perimeter glow. It must read clearly
  brighter than off at a glance, at 1x and 2x.
- **On, working:** the inner illumination and the perimeter glow rise together with the band's
  activity, from the baseline (activity 0) to fully lit with a full halo (activity 1). Visual
  smoothing stays as today: attack 30 ms, release 300 ms.
- **Activity is compression, not boost.** Activity = how hard the band is compressing:
  1 − the attenuator factor at the band's effective control voltage. 0 with silence or quiet
  material (the band boosts fully), rising as the band's signal passes its threshold, 1 when the
  band is clamped hard. Over channels, the largest compression (1 − the smallest factor). A band
  that is off, or a channel whose factor is not a number, adds nothing.
- **NR out:** the band buttons drop to the on-state baseline (no activity), because the bands are
  not shaping what is heard. A band switched off stays unlit. Bands return to showing activity when
  NR is back in. This settles the panel milestone's open question about band lamps with NR out.
- **NR in-out button:** a plain on/off lamp, unchanged.

## Approaches considered

- **A. Lamp shows state, a separate labelled meter shows boost.** Clear, but adds a new meter per
  band.
- **B. Invert today's glow so it rises with compression.** Familiar, but one light still carries
  two meanings.
- **C. Lamp shows state only.** Simplest; loses any view of the bands.
- **Chosen: the operator's split** — the lens's being lit carries state, the rise of inner light
  plus glow carries activity, and activity is compression (B's direction). It keeps one control per
  band and gives each indicator one job.

## Constraints

- All visual values (baseline illumination, the curve from activity to inner light and to the
  halo's opacity and radius) are decided through the `frontend-design` skill and recorded in
  `docs/a-type-encoder/panel-visual-design.md` §7; the operator sees a mockup of the states before
  the panel is built.
- Meters stay cheap: no new meters, no per-tick allocation; painting through the look-and-feel.
- Accessibility: buttons keep reporting on/off; no new accessible value is required for activity.
- The encoded audio is untouched: this changes only what the meter feed reports and how the panel
  paints it.

## Left to the builder

- Whether the core's meter frame reports compression directly (preferred: the feed then means
  what the panel shows) or the panel converts; either way, documented in
  `a-type-encoder-meters.h`.
- How the panel knows NR is out (the Bypass parameter, read on the message thread).

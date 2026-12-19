# A-Type Encoder panel: visual design

Status: approved by the operator, 2026-12-18, with the chain-link icon change folded in (§15).
§16 (Level match, 2026-12-19) and §17 (build identifier, 2026-12-19) extend it within the
approved language; the operator has not yet reviewed §16 or §17.
Source: produced through `/frontend-design` from the panel design record
(`docs/superpowers/specs/2026-12-18-a-type-encoder-plugin-panel-design.md`, §1, §3, §4, §5, §6.4, §6.5).
Mockups: `panel-mockup.svg` (main face, 800 × 460) and `panel-mockup-advanced.svg` (advanced open,
800 × 640), both at 1× logical size and drawn from the values below.

All sizes are logical pixels at 100 % scale. Every look is a vector fill, gradient, stroke, radius or
blurred glow that a JUCE `LookAndFeel` (or a small painter per control kind, §6.5) can reproduce. No
bitmaps this round.

## 1. Direction

**Bench-instrument enamel, lit by its lenses.** The panel reads as a piece of slate-green enamelled
test gear: a flat, slightly warm dark panel with off-white screen-printed lower-case legends and thin
engraved rules. Nothing on it shines except the square lens buttons. They are the one bold element:
the only saturated colour, the only light, and the band activity lives in their glow. Everything else
(knobs, meters, selector) is matte, quiet and in the legend colours, so a glance at the panel while a
track plays shows which bands are in and how hard each is working.

What it deliberately is not: no brushed metal, no wood cheeks, no chrome knobs, no rack ears or
screws, no card slot, no single wide VU as the centrepiece, no lit-paper meter face. No Dolby name,
logo or double-D mark. The layout follows the signal: input on the left, the encoder in the middle,
output on the right, with the gain link drawn as a bus joining the two outer columns.

Calls revised during the `/frontend-design` self-review:

- A lit ivory VU face was first planned for the ref-level meter; it became a dark face with legend
  ink, so the lenses stay the only light on the panel.
- Knob value arcs were first planned to fill from the minimum; they now grow from each control's
  **reference position**, so an arc means "off reference" (matches the plugin's honest-reference
  stance, §4). A panel at reference shows no arcs at all.
- Labels are lower case, as on the original unit, instead of tracked capitals.

## 2. Palette

| Token | Hex | Use |
|---|---|---|
| `panelTop` / `panelBot` | `#374442` / `#2F3A39` | Panel fill, vertical linear gradient top to bottom |
| `drawer` | `#2B3534` | Advanced drawer fill (one step darker: a recess) |
| `rule` | `#1C2322` | Engraved rules, outlines, field strokes |
| `ruleHighlight` | `#FFFFFF` at 6 % | 1 px line directly below / right of every rule (the engraving's lit edge) |
| `legend` | `#E6E1D3` | Primary legends, active values, knob pointers, value arcs, focus ring |
| `legend2` | `#A9B4B0` | Secondary legends: captions, scales, idle values, group rules |
| `bezel` | `#141817` | Lens bezels, ref meter surround |
| `well` | `#1A201F` | Meter wells, the ref meter face, text-entry field |
| `field` | `#262F2E` | Preset box, link pill, segmented control |
| `fieldSelected` | `#3F4C4A` | Selected segment, popup-menu highlight |
| `capHi` / `capLo` | `#2C3534` / `#171C1B` | Knob cap radial gradient (centre at 38 % height) |
| `track` | `#273130` | Knob value track |
| `tick` | `#6F7C78` | Knob ticks, meter scale ticks |
| `meterFill` | `#CFC8B4` | Level meter RMS fill |
| `amber` | `#F5A623` | Caution: "modified", gain-link mismatch, real-time warning, meter top zone |
| `red` | `#F0502F` | Clip lamps, the ref meter's over-reference zone, failure |
| `refOn` / `refOff` | `#7CE08A` / `#1F2A27` | Reference lamp lit / dark |

Contrast (WCAG 2 relative luminance, computed): `legend` is 7.8:1 on `panelTop` and 9.0:1 on
`panelBot`; `legend2` is 4.8:1 on `panelTop`, 5.5:1 on `panelBot` and 6.4:1 on `field`. Both meet
WCAG AA for small text on every panel fill.

### Lens colours

The original unit's five lens colours, assigned by frequency: warm for the low bands, cool for the
high, white for the master switch.

| Button | Lens | Lit core | Lit edge | Unlit tint |
|---|---|---|---|---|
| NR in-out | white `#F4E9CC` | `#FFFBF0` | `#B8AA88` | `#3E3C35` |
| Band 1 | red `#F0502F` | `#FFC2A8` | `#8E2A18` | `#4A221C` |
| Band 2 | amber `#F5A623` | `#FFE2A6` | `#8F5A0E` | `#4A3616` |
| Band 3 | green `#4FCB62` | `#C8FFC8` | `#1F6B2C` | `#1F3D25` |
| Band 4 | blue `#3E8EF0` | `#BFE0FF` | `#1A4A8A` | `#1B2E48` |

## 3. Typography

- **Family: Barlow Semi Condensed** (Jeremy Tribby), **SIL Open Font License 1.1**, compatible with
  GPL-3.0 / AGPL distribution (the OFL allows bundling with software; the font keeps its own licence,
  `OFL.txt` ships beside it). Weights embedded: Regular 400, Medium 500, SemiBold 600 (three TTFs,
  in `BinaryData`, loaded with `juce::Typeface::createSystemTypefaceFor`). Chosen for its engraved
  instrument-legend feel and its narrow figures, which fit values under 60 px knobs.
- One family only. No monospace, no italics, no capitals-only labels.
- SVG mockups name the family with fallbacks (`Arial Narrow`, `Helvetica Neue`, `Arial`), so they
  render without the font installed; widths differ slightly from the intended face.

| Role | Weight | Size | Colour |
|---|---|---|---|
| Product name ("acfx" + "a-type encoder") | SemiBold | 18 | `legend2` + `legend` |
| Control name (input, amount, reference …) | Medium | 14 | `legend` |
| Band number (1–4) | SemiBold | 14 | `legend` |
| Preset text | Medium | 14 | `legend`; class in parentheses `legend2` (hardware-reference class in `refOn`) |
| Button group label (NR in-out) | Medium | 13 | `legend` |
| Value text, idle | Regular | 13 | `legend2` |
| Value text, hovered / dragged / focused | Regular | 13 | `legend` |
| Link, advanced, ref labels | Medium | 13 | `legend` (`legend2` for ref when its lamp is dark) |
| Status line, "modified", meter captions | Regular / Medium | 12 | per state (§9) |
| Group rule label (bands, correction gain), frequency sublabels | Medium / Regular | 11 | `legend2` |
| Meter scales | Regular | 10 | `legend2` |

Values use a true minus sign (U+2212) and a space before units: "+4.0 dB", "−18.0 dBFS", "100 %",
"1.00×".

## 4. Window

- **Size:** 800 × 460 with the advanced drawer closed, 800 × 640 open.
- **Resizing:** yes, by uniform scale only (layout is fixed at 1×). A corner resizer (bottom right,
  12 × 12, three diagonal 1 px `legend2` lines at 40 %) scales from 75 % to 200 %, continuous. The
  editor applies the scale as a transform on one content component; the window is
  `800·s × 460·s` (or `640·s`). The scale is saved with the editor state (beside the link toggle).
- **Spacing:** outer margin 16; 8 px base unit (most offsets are multiples of 4 or 8). Three columns:
  input `x 0–176`, encoder `x 176–624`, output `x 624–800`, divided by engraved vertical rules at
  `x 176` and `x 624` (`y 62–372`, and `y 438–590` in the drawer).

## 5. Wireframes

### 5.1 Main face (800 × 460)

```
 0 ┌──────────────────────────────────────────────────────────────────────────────┐
   │ acfx a-type encoder     preset [● Studio trick (estimated)   v] modified  ○ ref│
48 ├──────────────────────────────────────────────────────────────────────────────┤
   │   in   │             ┌──────────────────────────┐             │  out        │
   │  ▄ 0   │  ref level  │ -20 -10 -7 -5 -3  0 ▬▬+3 │ 0 = -18 dBFS │   0 ▄       │
   │  █ -6  │             └────────────▲─────────────┘   RMS        │  -6 █       │
   │  █ -12 │                          ▲                            │ -12 █       │
   │  █ -18 │  NR in-out  ┌──────────── bands ─────────────┐        │ -18 █       │
   │  █ -24 │             1        2        3        4             │ -24 █       │
   │  █ -36 │   [■■]   │ [■■]     [■■]     [▓▓]     [▓▓]            │ -36 █       │
   │  █ -60 │   white  │  red     amber    green    blue            │ -60 █       │
   │        │          below 80  80-3k   above 3k  above 9k          │             │
   │        │ (● level match)                                       │             │
   │  ( ◜ ) │  match +3.1 dB     ( ◜ )                              │   ( ◝ )     │
   │  input │                    amount                             │  output     │
   │ +4.0 dB│                    100 %                              │ -4.0 dB     │
   │   └────────────────────────( ⛓ link )──────────────────────────────┘        │
424├──────────────────────────────────────────────────────────────────────────────┤
   │ real-time: unmeasured on this machine                              advanced >│
460└──────────────────────────────────────────────────────────────────────────────┘
```

### 5.2 Advanced drawer open (800 × 640)

The main face above is unchanged; the drawer is inserted between the link bus and the footer, and
the footer moves to `y 604`.

```
424├──────────────────────────────────────────────────────────────────────────────┤  drawer, darker
   │        │           │ ┌──────── correction gain ─────────┐  │               │
   │  ( ◝ ) │  ( ◠ )    │  ( ◠ )    ( ◠ )    ( ◠ )    ( ◜ )      │ [independent|linked]
   │reference│ detector │  ■ 1      ■ 2      ■ 3      ■ 4        │  stereo link  │
   │-18.0dBFS│ timing   │  0.0 dB   0.0 dB   0.0 dB   -2.0 dB    │ (mono: not    │
   │        │  1.00×    │                                        │  used in mono)│
604├──────────────────────────────────────────────────────────────────────────────┤
   │ real-time: unmeasured on this machine                              advanced v│
640└──────────────────────────────────────────────────────────────────────────────┘
```

Each advanced control sits under the main control it qualifies: reference under the input column
(it sets the input's calibration point, which the ref meter reads), detector timing under NR in-out,
each correction gain under its band button (same `x` centre), stereo link under the output column.

## 6. Layout coordinates (main face)

| Element | Geometry |
|---|---|
| Header | `y 0–48`; rule at `y 48` (+ highlight at `y 49`) |
| Product name | "acfx" at `x 16`, "a-type encoder" at `x 56`, baseline `y 30` |
| Preset caption | "preset", right-aligned at `x 250`, baseline 29 |
| Preset box | `x 260, y 10, 280 × 28`, radius 3 |
| "modified" text | `x 550`, baseline 29 |
| Ref lamp | centre `(722, 24)`, radius 5; label "ref" at `x 734`, baseline 29 |
| Input meter | bar `x 91–101`, `y 92–252`; clip lamp `x 91–101, y 84–89`; caption "in" centred, baseline 80; scale left |
| Output meter | bar `x 699–709`, same `y`; scale right |
| Input / output knobs | centres `(96, 308)` / `(704, 308)`, cap radius 30; name baseline 360, value baseline 376 |
| Ref meter | surround `x 288–512, y 62–118`, radius 4; face `x 290–510, y 64–116`, radius 3; scale spans `x 300–500` |
| Ref meter captions | "ref level" right-aligned at `x 278`, "0 = −18 dBFS RMS" from `x 522`, baseline 94 |
| Calibration pointer | triangle under the 0 mark, `y 121–128`, 9 wide |
| NR in-out button | bezel `x 208, y 176`, 60 × 60; label centred `x 238`, baseline 168 |
| NR / bands separator | engraved vertical rule `x 286, y 170–244` |
| Level match toggle | pill `x 192, y 264, 92 × 22`, radius 11 (§16) |
| Level match readout | centred `x 238`, baseline 302 (§16) |
| Bands group rule | `y 148.5` from `x 304` to `x 592`, 3.5 px end ticks down, gap `x 430–466` for "bands" (baseline 152) |
| Band buttons | bezels at `x 304, 380, 456, 532`, `y 176`, 60 × 60 (centres 334, 410, 486, 562); numbers baseline 168; frequency sublabels baseline 254 |
| Amount knob | centre `(400, 308)`, cap radius 30; name baseline 360, value baseline 376 |
| Link bus | 1.5 px; stubs `x 96` and `x 704` from `y 386` to `y 404.5`, bus `y 404.5` |
| Link pill | `x 368, y 394, 64 × 22`, radius 11; chain icon centre `(384, 405)` (§11); "link" at `x 399`, baseline 409.5 |
| Footer | rule `y 424`; status at `x 16`, baseline 447; "advanced" right-aligned at `x 764`, chevron `x 770–780` |

Frequency sublabels ("below 80 Hz", "80 Hz to 3 kHz", "above 3 kHz", "above 9.6 kHz") are the
band edges of the model, checked by the builder in Task 7 against `docs/a-type-encoder/research/filters.md`:
band 1 is a low-pass at f0 = 80.8 Hz, band 3 a high-pass at 2976.8 Hz, band 4 a high-pass at
9582.1 Hz (Estimated through R482), band 2 the input less bands 1 and 3. Band 4 was first labelled
"above 9 kHz" (the unit's nominal edge); the model's corner is 9.6 kHz, so the label says so (a
wording fix, 2026-12-18).

## 7. The lit square button (NR in-out, Band 1–4)

Revised 2026-12-19 for the band lamps design
(`docs/superpowers/specs/2026-12-19-a-type-encoder-band-lamps-design.md`): a band's light now has
two indicators with one job each. Whether the lens is lit says the band is on; how far the inner
light and the perimeter glow rise above the on-state baseline says how hard the band is
compressing. Produced through `/frontend-design`; mockup of the states:
`band-lamps-mockup.png` (off, on at rest, a = 0.25, 0.5, 1, and today's on-with-no-audio look for
comparison).

Geometry (unchanged): bezel 60 × 60, radius 5, fill `bezel`, inner 1 px stroke white at 7 %
(inset 0.5). Lens 48 × 48 inset 6, radius 2, 1 px inner stroke black at 50 %. Every state draws the
gloss overlay (vertical gradient white 14 % at the top to 0 % at 45 % height) and the four
concentric ring strokes at insets 5, 10, 15, 20 px.

### 7.1 Off (band out)

Unchanged. Lens filled with a vertical gradient from the unlit tint lightened 10 % toward white
(top) to the unlit tint (bottom). Rings 1 px white at 2.5 %, corner radius 1. No halo. The colour
is still readable, so an unlit band 3 is visibly "the green one". A band that is off shows no
activity whatever the feed says.

### 7.2 On: the inner light

The lens is filled with a radial gradient centred in the lens, radius 72 % of its side, three stops.
Each stop is a mix from its **baseline** colour (on, at rest) to its **full** colour (today's fully
lit lens), by the eased activity `e` (§7.4):

| Stop | Baseline (`e = 0`) | Full (`e = 1`) |
|---|---|---|
| 0 (centre) | mix(lit edge, lens, 0.7) | hot core |
| 0.6 | mix(lit edge, lens, 0.3) | lens |
| 1 (rim) | mix(lit edge, unlit tint, 0.4) | lit edge |

`stop = mix(baseline, full, e)`. Ring strokes white at `0.07 + 0.05·e` (corner radii 1.75, 1.5,
1.25, 1.0 as before).

Baseline stops, computed (centre / 0.6 / rim):

| Band | Centre | 0.6 | Rim |
|---|---|---|---|
| Band 1 (red) | `#D34528` | `#AB351F` | `#73271A` |
| Band 2 (amber) | `#D68F1D` | `#AE7114` | `#734C11` |
| Band 3 (green) | `#41AE52` | `#2D883C` | `#1F5929` |
| Band 4 (blue) | `#337AD1` | `#255EA9` | `#1A3F70` |

Why these: the baseline sits at full lens saturation but without the hot core, so it reads as a
lamp that is lit and idle. Against the off lens (muddy, desaturated, darker by roughly half) the
difference is a change of kind, not of degree, and holds at 1× as well as 2× (checked in the
mockup). The hot core is reserved for real work, so a white-hot centre always means the band is
clamping.

### 7.3 On: the halo (activity only)

A 64 × 64 rounded rectangle (radius 6) centred on the bezel, filled with the lens colour at opacity
`0.9·e`, blurred with radius `4 + 18·e` px (Gaussian, σ = radius / 2), painted **before** the bezel
so it spills around it. In JUCE: `juce::DropShadow(colour, radius, {0, 0}).drawForPath(g,
roundedRectPath)`. When `e = 0` the halo is not painted at all: an on band at rest has no perimeter
glow. Maxima at `e = 1` (opacity 0.9, radius 22) are today's, so a band clamped hard looks as a lit
band does today.

### 7.4 Activity and its curve

Activity `a` in 0..1 from the meter feed is compression: 1 − the attenuator factor (design record).
Visual smoothing on `a`, panel side, unchanged: attack 30 ms, release 300 ms. The smoothed `a`
then goes through one ease-out curve that drives both the inner light and the halo:

`e = 1 − (1 − a)²`

| a | e | Halo opacity | Halo radius |
|---|---|---|---|
| 0 | 0 | none | none |
| 0.05 | 0.10 | 0.09 | 5.8 px |
| 0.1 | 0.19 | 0.17 | 7.4 px |
| 0.25 | 0.44 | 0.39 | 11.9 px |
| 0.5 | 0.75 | 0.68 | 17.5 px |
| 0.75 | 0.94 | 0.84 | 20.9 px |
| 1 | 1 | 0.90 | 22 px |

Why ease-out quadratic: its slope at `a = 0` is 2, so the first tenth of compression already gives
about a fifth of the travel; a band just starting to work shows a faint, tight glow instead of
nothing. Its slope is finite there (unlike a square root), so feed noise near zero does not flicker
the lamp. It reaches full only at `a = 1`, and the last quarter of travel (0.75 to 1) still carries
the hot core's arrival, so heavy and very heavy compression stay distinct. A linear curve was
rejected: at `a = 0.1` it gives a 0.09-opacity, 5.8 px halo, too faint to see while a track plays.

### 7.5 NR out (encoder bypassed)

The bands are not shaping what is heard, so an on band's target activity is 0: it settles to the
baseline (§7.2, no halo) through the normal 300 ms release. A band that is off stays unlit. When NR
is back in, bands show activity again with the normal attack.

### 7.6 NR in-out

A plain on/off lamp, unchanged from the approved look: on = encoder in. It carries no activity; its
fixed look is today's at `a = 0.2`: centre stop mix(lens, hot core, 0.6), 0.6 stop lens, rim lit
edge, rings white 12 %, halo opacity 0.38, radius 7.6 px. Off as §7.1. Its pressed look is also
today's (operator ruling, 2026-12-19): 1 px lower and halo opacity down by 0.1, with no veil (§7.7).

### 7.7 Pressed and hover (all buttons)

- **Pressed:** while the mouse is down the lens and rings draw 1 px lower and the halo opacity drops
  by 0.1 (clamped at 0; no halo stays no halo). On the band buttons only, the lens is also veiled
  with black at 12 % (drawn over the fill and rings, under the gloss) so a press reads even at rest
  or off; NR in-out keeps today's press, with no veil (§7.6).
- **Hover:** bezel inner stroke rises to white 14 %.
- **Keyboard focus:** unchanged (§13): the dashed focus ring at the bezel expanded by 4, radius 8.

## 8. Knobs

- **Main knobs (input, amount, output):** cap radius 30, radial gradient `capHi` → `capLo` with the
  centre at 38 % height; 1 px white 10 % stroke at the cap edge; soft shadow: a black 35 % circle of
  radius 31 drawn 2 px lower, under the cap.
- **Pointer:** 2 px `legend` line with round caps, from 40 % to 87 % of the cap radius.
- **Sweep:** 270°, from −135° (minimum) to +135° (maximum), measured clockwise from 12 o'clock.
- **Track:** arc at radius cap + 7 (37 for main knobs), 3 px, round caps, `track`.
- **Value arc:** same radius and width, `legend`, from the control's **reference position** to its
  value. Input and output: reference 0 dB at 12 o'clock. Amount: reference 100 % at +135° (an arc
  appears only when amount drops). Reference: −18 dBFS at +27°. Detector timing: 1× at 12 o'clock
  (log skew). Correction gains: 0 dB at `−135 + 270·12/18 = +45°` of their −12..+6 dB range.
- **Ticks (main knobs only):** 11 ticks every 27°, 1 px `tick`, from radius cap + 11 to cap + 15.
- **Advanced knobs:** cap radius 20, track radius 27, no ticks; otherwise identical.
- **Interaction:** vertical drag (250 px for full travel; Shift for fine, ×0.1); scroll wheel;
  double-click returns to the reference position; arrow keys step (1 % of range, Shift 0.1 %).
- **Value text:** idle `legend2`, turns `legend` while hovered, dragged or focused. Clicking the value
  text opens an inline entry: field `well`, 1 px `legend` stroke, radius 2, same font, caret `legend`;
  units are optional on entry, Enter commits, Escape cancels.

## 9. Meters and status

### 9.1 Ref-level meter (VU-style)

- Surround `bezel`, face `well`. Edgewise layout: a straight scale, a vertical needle travelling
  horizontally.
- **Scale:** VU marks −20, −10, −7, −5, −3, −2, −1, 0, +1, +2, +3, placed linearly in voltage:
  `x = 300 + (10^(dB/20) − 0.1) / (10^(3/20) − 0.1) · 200`. Labels at −20, −10, −7, −5, −3, 0, +3
  (10 px, baseline 94). Major ticks (−20, −10, −5, 0, +3) 10 px long, others 6 px, from `y 70`.
  Ink `legend` below 0; above 0 the ticks, labels and a 2 px scale line are `red`. The 0 tick is
  1.5 px and its label SemiBold.
- **Needle:** 1.5 px `legend`, `y 67–113`. Pinned to the scale ends outside −20..+3.
- **Calibration pointer:** `legend` triangle under the 0 mark (the original unit's pointer arrow).
- **Caption** on the right states what 0 means: "0 = −18 dBFS RMS", following the Reference setting.
- Ballistics: the tested `VuBallistics` (300 ms to 99 %), run on linear amplitude (voltage, as a
  VU needle follows), not on dB: from silence a tone at 0 VU leaves the −20 mark in about 24 ms, and
  when it stops the needle passes −20 after about 176 ms. (Final review fix, 2026-12-18.)

### 9.2 Input and output level meters

- Bar 10 × 160 in a `well` (radius 1); 5 px clip lamp 3 px above it.
- **Scale:** 0 to −24 dBFS over the top 96 px (4 px/dB), −24 to −60 dBFS over the bottom 64 px.
  Ticks at 0, −6, −12, −18, −24, −36, −48, −60 (3 px `tick`, labels 10 px). Input's scale on its left,
  output's on its right (scales face outward, away from the encoder).
- **RMS fill:** `meterFill`, rising from the bottom; above −6 dBFS the fill turns `amber`. The −6..0
  zone of the well carries an amber tint at 10 % so the zone is visible when empty.
- **Peak:** a 2 px white line, held 1.0 s, then falling at 20 dB/s.
- **Clip lamp:** dark `#3A1E1A`; lit `red` with a 3 px glow when any peak ≥ 0 dBFS, held 2 s;
  clicking either meter resets both clip lamps and peak holds.
- RMS display release: 300 ms time constant; attack follows the feed.

### 9.3 Reference lamp

- Circle radius 5. Dark: `refOff` fill, 1 px `#0E1312` stroke, label "ref" in `legend2`. Lit: `refOn`
  fill, glow `refOn` at 60 %, blur σ 3, label "ref" in `legend`. Always a reflection of the effect's
  `reference` status through the feed, never a guess. Tooltip: "Lit when the settings are a hardware
  reference configuration."

### 9.4 Status line (footer, left)

| State | Text | Look |
|---|---|---|
| Within | "real-time: within this machine's measured limit" | `legend2` |
| Unmeasured | "real-time: unmeasured on this machine" | `legend2` |
| Warning | "real-time: close to this machine's measured limit" | `amber` text, 6 px `amber` dot at `x 16` (text moves to `x 28`) |
| Failure | "Solve failed on channel N: the encoder silenced the rest of that block, then restored itself." + **Clear failure** button | `red` 6 px dot, text `legend`; button 1 px `red` stroke, radius 11, 24 high, 12 px padding, text `legend` 12 Medium, placed 12 px after the text |
| Channel mismatch | "Channel layout does not match the encoder (mono or stereo only)." | `amber` dot + `legend` |

Failure takes priority over channel mismatch, which takes priority over the real-time text. The
failure's wording was checked against what the effect does (Task 7, 2026-12-18;
`core/effects/a-type-encoder/README.md`, "Failure handling"): a failed channel's wet output is
silenced for the rest of that block and the engine is restored at the next block; only the sticky
flag stays until cleared. "Muted until cleared" was not accurate and was replaced. N is the failed
channel, 1-based (channel 1 is the left of a stereo pair), carried by the meter frame's
`failedChannel`. Before the first meter frame arrives the status line is empty.

### 9.5 Unsupported sample rate

A notice strip under the header, `x 0–800, y 49–77` (28 high), fill `#4A3A18`, bottom rule `rule`,
text 12 Medium `legend` at `x 16`, baseline 67: "Silent at 22.05 kHz. The encoder runs at 44.1, 48,
64, 88.2, 96, 176.4 and 192 kHz." The rest of the panel stays operable; the meters read empty.

## 10. Preset selector and "modified"

- Box `field`, 1 px `rule` stroke, radius 3, 1 px black 25 % line along the inside top (recess).
  Text at 12 px from the left edge (22 px when the modified dot shows); chevron 10 × 6, 1.5 px
  `legend2`, 10 px from the right edge.
- The name is `legend`; the class in parentheses is `legend2`, or `refOn` for
  "(hardware reference)", so the hardware-reference preset visibly belongs with the ref lamp.
- **Modified mark:** a 3 px radius `amber` dot inside the box at `x +12`, and the word "modified"
  (12 Medium `amber`) 10 px to the right of the box. Both absent when the settings match the preset.
- Popup: fill `field`, 1 px `rule` border, radius 3, rows 26 high, text 14 Medium `legend`,
  highlight `fieldSelected`; the current preset carries a 6 px `legend` dot at the row's left.

## 11. Gain link

- **Toggle:** a pill `64 × 22`, radius 11, `field`, 1 px `rule`; the chain icon (below) centred
  at `(384, 405)`; "link" 13 Medium at `x 399`, baseline 409.5.
- **Chain icon:** the standard linked-chain glyph, two interlocking links, drawn as strokes only
  (`fill` none, round joins), stroke 1.5 px. Each link is a stadium (rounded rectangle) `9.5 × 6.5`
  with corner radius 3.25 (path centreline, so each draws 11 × 8 with its stroke). Link A has its
  centreline box at `x 376.75, y 401.75`; link B at `x 381.75, y 401.75` (5 px right of A, so the
  links overlap by 4.5 px and the open centres show the interlock). The whole icon spans
  `x 376–392`, `y 401–409`, centre `(384, 405)`. In JUCE: two `juce::Path::addRoundedRectangle`
  calls (`cornerSize 3.25`) stroked with `PathStrokeType(1.5f)`, translated to the toggle's
  top-left plus `(8.75, 7.75)`. Glow: the same strokes drawn first at 70 % under a σ 3 blur.
- **Off:** the chain drawn **broken**: the same two stadiums pulled apart, A at `x 373.75`, B at
  `x 386.25` (3 px between centrelines, 1.5 px clear between strokes; spans `x 373–397`; all other
  geometry unchanged), stroke `legend2`, no glow;
  text `legend2`; bus line 1.5 px `rule` (it nearly disappears, the columns read as unconnected).
- **On:** the chain whole, stroke `#FFFBF0` with glow (σ 3, 70 %); text `legend`; bus 1.5 px
  `legend2`.
- **Mismatch** (the follower is pinned at its ±24 dB rail): the whole chain in `amber` with glow
  (the same treatment as the on state, in the caution colour); bus `amber`, with
  an 8 px gap in the bus next to the pinned knob's stub; 11 Regular `amber`, "output at limit" or
  "input at limit", set on the bus at baseline 408.5, on the pinned knob's side of the pill: starting
  12 px right of the pill (`x 444`) for output, ending 12 px left of it (`x 356`) for input, with the
  bus broken 4 px either side of the words. Ends when the follower leaves the rail. (Fix round,
  2026-12-18: first placed under the pill at baseline 428, where it crossed the footer rule and, with
  the drawer open, the drawer's top rule and shadow; on the bus it stays on the face in both drawer
  states and points at the pinned side.)
- Tooltip: "Link input and output: turning one moves the other the opposite way, so the level out
  stays matched."

## 12. Advanced section

- **How it opens:** a drawer inside the same window. The "advanced" disclosure in the footer
  (13 Medium `legend` and a chevron, `>` closed, `v` open; hit area 100 × 28) grows the window from
  460 to 640 by `setSize`, inserting a 180 px drawer at `y 424` and moving the footer down. The
  resize is immediate (no animation: host windows animate poorly). Open or closed is saved with the
  editor state.
- **Drawer:** fill `drawer`; engraved rule at its top plus a 6 px black 18 % shadow under it (a
  recess); column rules continue at `x 176` and `x 624`; an engraved rule at `x 286` (`y 454–574`)
  continues the NR / bands separator.
- **Controls:** advanced knobs (§8) with centres at `y 492`; names baseline 540, values baseline 556.
  - Reference: centre `(96, 492)`, value "−18.0 dBFS".
  - Detector timing: centre `(238, 492)`, value "1.00×".
  - Correction gain 1–4: centres `x 334, 410, 486, 562`, under a group rule "correction gain"
    (`y 446.5`, gap `x 400–496`, label baseline 450). Each name is a 7 × 7 lens-colour swatch
    (radius 1) plus the band number, so it matches its button.
  - Stereo link: a two-segment control `x 628–780, y 480–504` (two 76 px segments, centred on the
    output column; first drawn `x 644–764`, where "independent" in 12 Medium overfilled its 60 px
    segment), radius 3, `field` with a 1 px `rule`
    divider; selected segment `fieldSelected` with `legend` text, the other `legend2` (12 Medium):
    "independent" and "linked". Name "stereo link" baseline 540.
- **Mono:** the stereo-link control draws at 40 % opacity, ignores clicks and keys, keeps its value
  visible, and shows "not used in mono" (11 Regular `legend2`, baseline 556). It stays in the
  accessibility tree, reported as disabled, so a screen reader still finds it.

## 13. Keyboard focus and accessibility

- **Focus ring:** 2 px `legend`, dashed 4 on / 3 off, drawn only for keyboard focus (not after a mouse
  click). Knobs: a circle at track radius + 6. Buttons: a rounded square 4 px outside the bezel,
  radius 8. Preset box, pill, segmented control: their own outline grown by 3 px, radius + 3.
  The advanced mockup shows it on detector timing.
- Focus order: preset, NR in-out, level match, level match gain (the readout, §16), band 1–4, input,
  amount, output, link, advanced disclosure, then the
  drawer (reference, detector timing, correction gain 1–4, stereo link), then clear failure when
  shown.
- Space or Enter toggles buttons, the link and the disclosure; arrow keys move knobs and the
  segmented control.
- Typed values from the keyboard: Return on a focused knob opens its value entry (the same inline
  field a double-click opens); Return commits, Escape leaves the value, and either gives the focus
  back to the knob. The value fields are not Tab stops of their own. (Accessibility note, fix round
  2026-12-18; no visual change.)
- Every control reports its name and value text (as displayed) to accessibility; meters report
  "input level −20 dBFS" style values on request (no announcements while playing).
- Hover tooltips after 700 ms: the name, the current value and, for buttons, what lit means
  ("lit: encoder in", "lit: band 3 in").

## 14. Ready for a skin

Every visual in this document is one painter call per control kind: lit button (state, lens colour,
activity), knob (value, reference position, size), level meter, ref meter, lamp, pill toggle,
segmented control, preset box, panel background and rules. The image-based skin later replaces those
painters; geometry (§6, §12) and behaviour stay.

## 15. Operator review (2026-12-18)

Status: approved by the operator on 2026-12-18. No open choices remain.

1. **Advanced section:** the drawer that grows the window (operator, 2026-12-18).
2. **Lens colours:** keep the current colours (operator, 2026-12-18).
3. **Gain-link mismatch mark:** ends when the follower leaves its rail (controller's ruling,
   2026-12-18; the operator did not know).
4. **Resizing:** resizable, uniform scale 75–200 % (operator, 2026-12-18).
5. **Further mockups:** none wanted; failure, mismatch and unsupported-rate states are specified
   (§9.4, §9.5, §11) but not drawn (operator, 2026-12-18).
6. **Change requested:** the link toggle uses the standard linked-chain icon instead of a dot
   (§11, drawn in both mockups).

## 16. Level match (2026-12-19)

Source: `/frontend-design`, from the level-match design record
(`docs/superpowers/specs/2026-12-19-a-type-encoder-level-match-design.md`, §4 Panel). Level match plays
the dry (NR-out) signal at the encoded signal's loudness, so switching NR in and out compares like
with like. The panel gets its switch and a readout of the gain it applies. Not drawn in the SVG
mockups; the plugin test's snapshots show it (`a-type-encoder-panel-*.png`). The window size is
unchanged.

### 16.1 Design calls

- **It belongs to NR in-out, so it sits under it,** in the NR column (`x 176–286`, left of the
  NR / bands separator), in the empty space between the NR button and the amount knob. No new
  column, no new rule: the toggle reads as a qualifier of the master switch, the way each advanced
  control sits under the control it qualifies (§5.2).
- **Not a sixth lens.** The lenses are the panel's only saturated light and each one is a signal
  path (§1). Level match is a listening aid, not a path, so it uses the panel's other switch, the
  pill of the gain link (§11): `field`, 1 px `rule`, radius 11, a Medium legend.
- **One deliberate tie to NR:** the pill's indicator is a small lamp in the NR lens's white
  (`#FFFBF0`, the NR lit core), glowing like the link's chain when on. It says "this is part of the
  white switch" without competing with the lens itself.
- **The readout uses the panel's idle / active value inks,** `legend2` and `legend` (§3, value
  text): dim while you hear NR in (the gain is not in play), bright while you hear NR out (the gain
  is what you are hearing). No new colour; the change of ink is the signal.
- Lower case throughout, true minus, a space before the unit, as everywhere else (§3).

### 16.2 Toggle

- Pill `x 192, y 264, 92 × 22`, radius 11, fill `field`, 1 px `rule` stroke (inset 0.5). Centred on the
  NR button's centre line (`x 238`).
- Lamp: circle centre `(pill x + 12, pill centre y)`, radius 3.5.
  - **On:** fill `#FFFBF0` (`kChainOn`), glow the same colour at 70 %, σ 3 (as §11's chain).
  - **Off:** fill NR's unlit tint `#3E3C35`, 1 px `#0E1312` stroke (as §9.3's dark lamp), no glow.
- Legend "level match", 12 Medium, at `pill x + 22`, baseline `pill y + 15.5`; `legend` when on,
  `legend2` when off.
- No hover change (as the link pill). Click, Space or Return toggles the `Level match` parameter as
  one complete gesture; the drawn state always follows the parameter (host automation, a restore).
- Focus ring: the pill grown by 3 px, radius 14 (§13).
- Hit area and component: the pill plus 4 px all round (`x 188–288, y 260–290`), room for the focus
  ring and clear of the readout below (fix round, 2026-12-19: first 6 px, which overlapped the readout).

### 16.3 Readout

- Text 12 Regular, centred on `x 238`, baseline 302; component `x 188–288, y 290–310`.
- Text by state:

| State | Text |
|---|---|
| No meter frame yet since the panel opened | "match —" (em dash: not known yet) |
| Level match off (newest frame's `levelMatchOn` false) | "match off" |
| Level match on | "match " + the newest frame's `levelMatchDb`, one decimal, signed, " dB": "match +3.1 dB", "match −1.2 dB"; a value that rounds to zero reads "match 0.0 dB" (the knobs' convention, `formatDecibels`) |
| Level match on, held at the limit (newest frame's `levelMatchClamped`: the gain at ±48 dB, the measured gap beyond it) | "limit " + the gain as above: "limit +48.0 dB", "limit −48.0 dB" |

- **Held at the limit (final review, 2026-12-19, through `/frontend-design`).** The match is
  incomplete there: NR out plays quieter (or louder) than NR in by the part of the gap beyond 48 dB (the limit the operator chose on 2026-12-19 so the match covers the Input and Output controls' reach; it was 12 dB at first),
  and the listener must know the comparison is no longer level. The call: **the leading word
  changes, "match" to "limit"**, and nothing else does. Why the word and not a suffix or a colour:
  "match +48.0 dB max" does not fit the 100 px box at 12 Regular, and "limit +48.0 dB" is the same
  length as "match +48.0 dB", so the readout keeps its centre and never reflows; a new ink would be
  the panel's first warning colour outside the status line (§1 keeps saturated light for signal
  paths), and the change of word is legible at a glance in either ink, the way the change of ink
  already carries NR in against NR out. The value stays the applied gain, so the number still says
  what you hear. Snapshot: `a-type-encoder-panel-level-match-limit-2x.png`.
- Ink: `legend2` while NR is in (Bypass off), `legend` while NR is out (Bypass on), whatever the text.
- A tick with no new frame keeps the text shown (a stopped transport does not blank it).
- The string is rebuilt only when the shown value (tenths of a dB), the off / match / limit state or
  the ink changes, never per tick.
- Focus ring: the component's box reduced by 2 px, radius 3.

### 16.4 Accessibility and keyboard

- Toggle: title "level match", toggleable (reports on / off), description "lit: NR out plays at the
  encoded loudness", tooltip "level match: lit: NR out plays at the encoded loudness" (the lit
  buttons' "name: what lit means" form, §13).
- Readout: title "level match gain", a read-only static text whose value is the shown text
  ("match +3.1 dB"); held at the limit, the value spells it out: "match held at its limit, +48.0 dB;
  the gap is larger". Tooltip "Gain on the dry signal while NR is out, so it plays at the encoded
  loudness." It takes keyboard focus so a screen reader user can reach it by Tab; no announcements
  while playing (as the meters, §13).
- Tab order: preset, NR in-out, **level match, level match gain**, band 1–4, … (§13).

## 17. Build identifier (2026-12-19)

Source: `/frontend-design`, from the operator's request for a way to check, inside a host, which
build of the plugin is loaded. The advanced drawer shows the build's identifier; it is generated
at every build (`adapters/plugin/plugin-build-stamp.cmake`), so a rebuilt and reinstalled plugin
shows a new one. Snapshot: `a-type-encoder-panel-advanced-2x.png`.

- **Text:** "build " + the git short commit, "+dirty" when the working tree had uncommitted
  changes, ", " and the local date and time to the minute: "build 9439e05, 2026-12-19 11:42",
  "build 9439e05+dirty, 2026-12-19 11:42". The time is when this state of the tree was first built
  (a new commit, or a new set of uncommitted changes), so an unchanged rebuild keeps it. ISO date,
  so it reads the same in every locale; a comma, not a middle dot, between the two parts.
- **Where:** the drawer's bottom-right corner, right-aligned to the panel's 16 px outer margin
  (`x 784`, the same right edge as the footer's "advanced" disclosure below it), baseline `y 598`.
  The corner of the case is where test gear carries its serial plate: information you look for,
  not a control you use. It sits below the output column's controls and clear of the column rule
  (which ends at `y 590`, left of the text).
- **Type and ink:** 10 Regular `legend2`, the meter-scale role (§3): the smallest legend on the
  panel, quieter than every control name and value, still WCAG AA on `drawer`. No new colour, no
  rule or box around it.
- **Calls revised in the self-review:** first centred under stereo link (`x 704`), where it read as
  a caption of that control; first in `tick` ink, which is under AA for 10 px text.
- **Behaviour:** painted once through the look-and-feel; the text never changes while the plugin
  runs (no per-tick work). Accessibility: read-only static text, title "build", value the text;
  tooltip "The plugin build: its commit and when it was built". It takes no keyboard focus (not a
  control; the Tab order of §13 is unchanged).

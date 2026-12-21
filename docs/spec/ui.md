# UI

LVGL 9, portrait 240x320. Agreed points are in [decisions.md](../decisions.md);
the rest here is implementation choice.

![Jog](../screenshots/02-jog-live.png) ![Probe](../screenshots/06-probe-corner.png)

## Layout

- Top bar (32 px): battery on the left (hidden when there is no battery
  reading), machine state centred, work offset and tool badges on the right.
- Page body (228x190 at 6, 38).
- Strip (28 px) above the tabs: the loaded file name on the Jog page, a mini
  DRO on every other page.
- Tab bar (50 px): Jog, Probe, Zero, Setup.

A panel covers the page body on Jog, Probe and Zero (not Setup) while the
machine needs attention, with an amber title, a line of detail and one large
button that needs the dead-man like any command:

- **PAUSED** while LinuxCNC is paused (an `M0`, such as the M6 tool change):
  the host's prompt (`Load tool N` in a tool change), else the current line
  text, else `Resume when ready`, and a green Resume button.
- **NOT HOMED** while online and not every joint is homed: `Turn the machine on
  first` in ALARM, otherwise `Hold the button to home`, and a blue Home all
  button.
- **HOMING** while homing: no button.

While the panel covers the Jog page the wheel does not jog and shows no
`HOLD BUTTON`.

Released, the top bar is dark with the state text coloured by state. Held,
the bar fills with the state's colour: blue for IDLE, green for JOG and RUN,
amber for MDI, PROBE, HOMING and HOLD, red for ALARM. The tool badge shows the tool in
the spindle (`T99` after Load probe), amber on dark amber, and is hidden for
tool 0. The work offset badge (for example `G54`) sits to its left, light on
grey, and is hidden while a message shows so the message has room.

Messages replace the state in the top bar for 1.5 s, at the same bar height;
text too wide for 20 px drops to 16 px. `HOLD BUTTON`, `BUSY`,
`PICK A TARGET` and `LOAD PROBE` are amber; `REJECTED` and `FAILED` are red. `HOLD BUTTON`
shows when a command is pressed or the wheel turned without the dead-man, and
clears as soon as the dead-man is pressed. `X+ LIMIT` (and so on for each axis and
direction, amber) shows when a jog reaches a soft limit, and again, at most once
a second, while the wheel keeps pushing into it.

A message from LinuxCNC (see [protocol](protocol.md#messages)) covers the whole
screen, dimmed, with a card in the middle: `ERROR` in red with a red outline,
or `MESSAGE` in blue with a blue outline for information such as a Measure
result, then the text wrapped over as many lines as it needs, then `Tap anywhere
to dismiss`. A tap anywhere hides it and does nothing else. While it shows the
wheel does not jog, and a newer message replaces it.

The mini DRO shows X, Y and Z in monospace, truncated (not rounded) to two
decimals.

## Pages

**Jog.** Three DRO rows (X, Y, Z) with a coloured axis stripe, and a column of
three step chips (0.01, 0.1, 1 mm). Tapping a row selects the axis; tapping a
chip selects the step. The selected row has white text and is outlined blue on
dark blue; the dead-man does not change it.

**Probe.** A 3D view of the stock with nine targets on its top face: four
corners, four edge midpoints and the centre (top face). A tap selects the
nearest target; tapping it again clears it. The selected target shows the
probe's moves, enlarged and not to scale: blue dashes from the start point
outside the stock and down to depth, then a solid amber line ending in an amber
dot where the probe touches. Corners touch both faces. A key above the view
gives the distances from the host: the XY move (along for corners, step-out
for edges) and the depth, or the maximum search travel (`< 10 mm`) for the top
face. Below: Load probe (`M6 T99`), Measure and Zero. Measure and Zero are
greyed until a target is selected. With nothing picked they show
`PICK A TARGET`; unless T99 is in the spindle they show `LOAD PROBE` and send
nothing, because the routines' own check stops with an error the host
cannot see.

**Zero.** Zero X, Zero Y, Zero Z, Zero all, Go X0 Y0, Safe Z, all alike: every
command needs the dead-man.

**Setup.** Read-only rows: link, units, firmware. The dead-man is not
repeated here; the top bar shows it. Firmware is the
short git hash the build came from, with `+` when it had uncommitted changes;
the build regenerates it every time.

## Colours

| Name | Hex | Use |
|------|-----|-----|
| BG | `#0c0d0f` | background |
| S2 / S4 | `#191a1d` / `#26282c` | surfaces / outlines |
| TX / TX2 / TX3 | `#ececee` / `#a3a6ad` / `#8d9098` | text |
| ACC / ACC_FILL / ACC_BG | `#5b93ff` / `#2b66e0` / `#1e2f54` | selection |
| OK | `#3ecf8e` | jog and run, link, battery |
| WARN / WARN_BG | `#f2b441` / `#493c25` | tool badge, warnings, probe touch |
| ALARM | `#ff6166` | alarm, rejected or failed command, low battery |
| X / Y / Z | `#ff6b6b` / `#4cd28a` / `#6aa8ff` | axis stripes, mini DRO, probe key |

## Fonts

Noto Sans and Noto Sans Mono variable fonts (SIL OFL 1.1, `app/src/ui/fonts/OFL.txt`)
are rasterised at build time by `scripts/gen_font.py` into LVGL 4 bpp fonts,
ASCII only. Glyphs are rendered unhinted at 4x and scaled down, each centred
in its advance rounded to whole pixels (LVGL places glyphs on whole pixels), and
the font's own kerning pairs of a quarter pixel or more go into a kerning table.
FreeType's hinting is avoided because at these sizes it snaps each glyph's stems
independently and leaves uneven gaps. The sans fonts use proportional digits
(the OpenType `pnum` feature); the mono fonts keep tabular digits so the DROs
line up. The generator needs Pillow built with libraqm.

| Font | Face | Size | Weight |
|------|------|------|--------|
| `font_sans_14` | Noto Sans | 14 | 600 |
| `font_sans_16` | Noto Sans | 16 | 600 |
| `font_sans_20` | Noto Sans | 20 | 700 |
| `font_mono_14` | Noto Sans Mono | 14 | 600 |
| `font_mono_28` | Noto Sans Mono | 28 | 600 |

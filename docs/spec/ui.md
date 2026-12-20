# UI

LVGL 9, portrait 240x320. Agreed points are in [decisions.md](../decisions.md);
the rest here is implementation choice.

![Jog](../screenshots/02-jog-live.png)

## Layout

- Top bar (32 px): dead-man ring, machine state, battery (hidden when there is no battery reading).
- Page body (228x182 at 6, 38).
- Strip (34 px) above the tabs. Toasts appear here; otherwise it is empty.
- Tab bar (50 px): Jog, Probe, Zero, Setup.

The dead-man ring is filled blue while held and an outline in the state colour
when released. State text is coloured by state. Battery fill is green, red at
20 % or less.

A toast (amber on dark amber, 1.5 s) appears in the strip, for example when a
command is blocked by the dead-man.

## Pages

**Jog.** Three DRO rows (X, Y, Z) with a coloured axis stripe, and a column of
three step chips (0.01, 0.1, 1 mm). Tapping a row selects the axis; tapping a
chip selects the step. The selected row has white text; it is solid blue while
the dead-man is held, and outlined blue on dark blue when it is not.

**Probe.** A top view of the stock with nine targets: four corners, four edge
midpoints and the centre (top face). Back is the top of the screen. Tapping a
target selects it and names it below; tapping it again clears it. Below that:
Load probe (`M6 T99`), Measure and Zero. Measure and Zero are greyed until a
target is selected.

**Zero.** Zero X, Zero Y, Zero Z, Zero all, Go X0 Y0, Safe Z. Buttons that
move the machine have an amber outline, with a legend.

**Setup.** Read-only rows: link, dead-man, units, firmware.

## Colours

| Name | Hex | Use |
|------|-----|-----|
| BG | `#0c0d0f` | background |
| S2 / S4 | `#191a1d` / `#26282c` | surfaces / outlines |
| TX / TX2 / TX3 | `#ececee` / `#a3a6ad` / `#8d9098` | text |
| ACC / ACC_FILL / ACC_BG | `#5b93ff` / `#2b66e0` / `#1e2f54` | selection |
| OK | `#3ecf8e` | idle, link, battery |
| WARN / WARN_BG | `#f2b441` / `#493c25` | moves the machine, toast |
| ALARM | `#ff6166` | alarm, low battery |
| X / Y / Z | `#ff6b6b` / `#4cd28a` / `#6aa8ff` | axis stripes |

## Fonts

Noto Sans and Noto Sans Mono variable fonts (SIL OFL 1.1, `app/src/ui/fonts/OFL.txt`)
are rasterised at build time by `scripts/gen_font.py` into LVGL 4 bpp fonts,
ASCII only:

| Font | Face | Size | Weight |
|------|------|------|--------|
| `font_sans_16` | Noto Sans | 16 | 600 |
| `font_sans_20` | Noto Sans | 20 | 700 |
| `font_mono_28` | Noto Sans Mono | 28 | 600 |

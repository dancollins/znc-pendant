# UI

LVGL 9, portrait 240x320. Agreed points are in [decisions.md](../decisions.md);
the rest here is implementation choice.

![Jog](../screenshots/02-jog-live.png) ![Probing](../screenshots/05-probe-grid.png)
![Outside](../screenshots/06-probe-outside.png) ![Web](../screenshots/11-probe-web.png)
![Setup](../screenshots/16-probe-setup.png) ![Spindle](../screenshots/21-spindle-running.png)

## Layout

- Top bar (32 px): battery on the left (hidden when there is no battery
  reading), work offset and tool badges on the right, and the machine state
  centred in the space between them.
  Tapping the bar opens the machine sheet.
- Page body (228x190 at 6, 38); Jog's body runs down to the tabs (222 px).
- Strip (28 px) above the tabs: a mini DRO on every page but Jog, the probing
  grid and Probe setup, which run down to the tabs.
- Tab bar (50 px): Jog, Probe and a grid. The grid opens a page of tiles for
  the other pages (Program, Spindle and Settings); while one of those is open
  the third tab shows its name. The Probe tab opens the probing grid; on one of
  its pages the tab reads `< Name` and goes back to the grid. From another tab
  it reopens the last probing page.

### Takeover

Until the machine is on and homed, a panel covers the page body and the strip,
whatever page is selected, and a two-step checklist replaces the tabs:
`1 Power on`, `2 Home all`, the current step outlined, a done step green. The
panel has an amber title, a line of detail and
one large button that needs the dead-man like any command:

- **E-STOP** (red) or **MACHINE OFF** (amber), `Hold the button to power on`,
  and a green Power on button.
- **NOT HOMED**, `Hold the button to home`, and a blue Home all button.
- **HOMING**, no button.

**UPDATE NEEDED** (amber) while a host with another protocol version is talking
([protocol.md](protocol.md)). It takes the place of the other panels, as the link
is down: both protocol numbers, or `unknown`, and which side is older. It has no
button and keeps the tabs, so Settings can still be opened.

**PAUSED** while LinuxCNC is paused (an `M0`, such as the M6 tool change)
covers only the page body and leaves the tabs: the host's prompt (`Load tool
N` or `Remove tool N` in a tool change), else the current line text, else `Resume when ready`,
and a green Resume button.

While the panel covers the Jog page the wheel does not jog and shows no
`HOLD BUTTON`.

### Machine sheet

Tapping the top bar drops a sheet over the page body and strip: rows for
power, homed, link and the work offset's XY rotation, a Power on (green) or
Power off (dark red) button, then Home all and Clear rotation (`G10 L2 P0 R0`)
side by side. Clear rotation is amber while the offset is rotated, and grey and
does nothing otherwise. All need the dead-man. Tapping the bar again closes it.

### Top bar

Released, the top bar is dark with the state text coloured by state. Held,
the bar fills with the state's colour: blue for IDLE, green for JOG and RUN,
amber for MDI, PROBE, HOMING, HOLD and OFF, red for E-STOP. The tool badge shows the tool in
the spindle (`T99` after Load probe), amber on dark amber, and is hidden for
tool 0. The work offset badge (for example `G54`) sits to its left, light on
grey, and is hidden while a message shows so the message has room. While the
offset is rotated the badge reads `G54R` in amber on the same grey; the machine
sheet gives the angle.

While a move waits for the spindle to reach speed the state reads `WAIT SPINDLE`,
in amber, until the wait ends. Stop on the Program page cancels it, as do Power
off, the web page's stop and the E-stop.

Messages replace the state in the top bar for 1.5 s, at the same bar height;
text too wide for 20 px drops to 16 px. `HOLD BUTTON`, `BUSY`,
`NO PROGRAM`, `PICK A TARGET`, `LOAD PROBE`, `PROBE LOADED`, `SAFE Z FIRST` and `PROGRAM RUNNING` are amber;
`REJECTED` and `FAILED` are red. `HOLD BUTTON`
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

**Jog.** Three DRO rows (X, Y, Z) with a coloured axis stripe, and a column
beside them, as tall as the rows: step chips 1 and 0.1 mm. Tapping a row
selects the axis; tapping a chip selects the step. The selected row has white
text and is outlined blue on dark blue; the dead-man does not change it. Below,
after a 30 px gap that keeps them clear of the Z row, Safe Z (`G53 G0 Z0`) and
Go X0 Y0 side by side. Go X0 Y0 is grey and shows `SAFE Z FIRST` until Z is at
the safe height or above.

**Probing grid.** Twelve tiles, 3 x 4: Outside, Inside, Top, Boss, Hole,
Angle, Web, Slot, Zero, Calibrate, Runout, Setup. Each opens a full page; none
has a toggle. Zero and Setup are outlined lighter.

**Operation pages.** One page per operation. A key across the top gives the
values the routine will use; the drawing fills the rest of the body; below it
Load probe (`M6 T99`) and the action buttons. While T99 is in the spindle the
first button is Unload probe (`M6 T0`) instead. Measure only reports; Zero sets
the work offset. Nothing is sent unless T99 is in the spindle (`LOAD PROBE`),
because the routines' own check stops with an error the host cannot see.

- Outside and Inside: a 3D view of the stock, or of a pocket in it, with nine
  targets: four corners, four wall midpoints and the top or floor. A tap
  anywhere picks the nearest target; tapping it again clears it. The selected
  target shows the probe's moves, enlarged and not to scale: blue dashes from
  the start point and down to depth, then a solid amber line ending in an
  amber dot where the probe touches. The key gives the XY move (along for
  corners, step out for walls) and the depth. With nothing picked the buttons
  are grey and show `PICK A TARGET`. Each page keeps its own pick.
- Top: the same view with only the centre, and the maximum search travel
  (`< 10 mm`).
- Boss and Hole: a plan view, four touches and the centre. The key gives the
  depth and the size (`Dia 25`, `40 x 25` or `Size any`). Boss needs a size
  (`SET SIZE`).
- Web and Slot: a plan view and big Centre X and Centre Y buttons that choose
  the axis. The width is Size X, or Size Y along Y when it is set. Web needs a
  width.
- Angle: a plan of the stock; a tap picks the nearest face (`PICK A FACE`).
  The points and an arrow show the direction the spacing steps, set by its
  sign. The key gives depth, spacing, points and the current rotation
  (`R 1.250`). Measure and Rotate; Rotate sets the offset's XY rotation.
  Spacing 0 shows `SET SPACING`.
- Calibrate and Runout: the pin with four touches, and a single Run. Both need
  a pin diameter (`SET PIN`). Runout stops at each angle; Resume continues.

**Zero** (from the probing grid). Names the active work offset (`G54 at the
current position`) above Zero X, Zero Y, Zero Z and Zero all. Below, the XY
rotation in degrees, amber when it is not 0, and Clear (`G10 L2 P0 R0`).

**Probe setup** (from the probing grid). Every probing value on two screens of
five rows, with < and > buttons between them: Depth, Along, Step out, Size X,
Size Y; then Angle spacing, Angle points, Pin dia, Runout angles, Cal touches.
Sizes are shared by Boss, Hole, Web and Slot. Tapping a row edits it with the
wheel, outlined blue; tapping it again, the page, or leaving ends the edit. The
wheel needs no dead-man here, because nothing reaches the machine until a
probe page sends a request with the dead-man held. Size X, Size Y and Angle
spacing step 1 mm per detent and counts step 1, however fast the wheel turns.
Depth, Along and Step out step 0.1 mm and the pin 0.001 mm, and turning faster
speeds those up: 5 detents in 150 ms steps x10, 12 x100, and 24 x1000 for the pin. A value at 0 uses
the default: Depth, Along, Step out and Cal touches show the INI value with
`INI`; Size X shows `Any`, Size Y `= X`, spacing and pin `--`. Editing an INI
value starts from it, and coming back to it stores 0 again. The values live in
RAM and reset at boot.

**Program** (from the grid). The loaded file with its line count, or the line
being cut, then Start and Hold side by side and a full-width Stop. Start runs the
program from its first line and needs the dead-man; it shows `NO PROGRAM` with
nothing loaded and `PROGRAM RUNNING` during one. While paused it reads Resume, and
the paused panel does not cover this page. Hold and Stop work without the
dead-man, so a job can be stopped with one touch. During a spindle wait the page
says `Press Stop to cancel`. Stop is not an E-stop.

**Spindle** (from the grid). The speed in large digits, a hint below it, and
the range under the box (`6,000`, `100 per click`, `24,000` from the host's
limits). Tapping the box edits it with the wheel: 100 RPM per detent,
so 10,000 RPM per turn, between the limits; tapping anywhere else on the page
ends the edit. While the spindle is stopped the edit only sets the speed the
next CW or CCW starts at, and the wheel needs no dead-man. While it turns, each
change applies at once, and only counts with the dead-man held. While a
program runs the box edits the spindle override instead, 1% per detent, within
the host's override limits. Below: CCW, Off and CW, the running direction
outlined green. During a program they show `PROGRAM RUNNING`, and CW and CCW
show `PROBE LOADED` with T99 in the spindle; neither sends anything.

**Settings** (from the grid). Read-only rows: link, units, firmware, protocol. The dead-man is
not repeated here; the top bar shows it. Firmware is the short git hash the
build came from, with `+` when it had uncommitted changes; the build
regenerates it every time. Protocol is the protocol version, or `unknown`.

## Sleep

After 5 minutes without a touch, wheel turn or button press the screen turns off.
It stays on while the machine is doing anything: moving, running, paused or with
the spindle turning. Only the dead-man button wakes it. Touches and the wheel do
nothing while asleep, and the press that wakes it does not count as holding the
dead-man: release it and press again. The page is as it was left. The link stays
up throughout, so the host sees a connected pendant with the button released.

## Colours

| Name | Hex | Use |
|------|-----|-----|
| BG | `#0c0d0f` | background |
| S2 / S4 | `#191a1d` / `#26282c` | surfaces / outlines |
| TX / TX2 / TX3 | `#ececee` / `#a3a6ad` / `#8d9098` | text |
| ACC / ACC_FILL / ACC_BG | `#5b93ff` / `#2b66e0` / `#1e2f54` | selection |
| OK / OK_BG | `#3ecf8e` / `#173d2c` | jog and run, link, battery, power on, spindle direction |
| WARN / WARN_BG | `#f2b441` / `#493c25` | tool badge, warnings, probe touch |
| ALARM / ALARM_BG | `#ff6166` / `#4a1d20` | E-stop, rejected or failed command, power off, low battery |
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

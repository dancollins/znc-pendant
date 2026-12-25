# Decisions

Decisions the project owner has explicitly agreed to. Anything not listed here
is an implementation choice described in [the spec](spec/) and can change
without discussion.

| #  | Decision | Agreed |
|----|----------|--------|
| 1  | Firmware is built on the latest Zephyr release (v4.5.1 at bootstrap). | 2026-12-20 |
| 2  | West workspace is `west-pendant`, T2 topology, with `west.yml` in this repository (`znc-pendant`). | 2026-12-20 |
| 3  | Imports from the Zephyr manifest are kept to a minimum. | 2026-12-20 |
| 4  | Target hardware is the ESP32 "Cheap Yellow Display" (CYD). | 2026-12-20 |
| 5  | The display is used in portrait, in the orientation confirmed on hardware with the test pattern (devicetree `rotation = <0>`). | 2026-12-20 |
| 6  | C formatting uses the project's own `.clang-format` (Google-based, 4-space indent, Mozilla braces), not upstream Zephyr's. | 2026-12-20 |
| 7  | Lint bans comments in source files, using an AST-based tool (ast-grep / tree-sitter) where one exists. | 2026-12-20 |
| 8  | All documentation lives in Markdown: this file for agreed decisions, and spec files describing how the system works. | 2026-12-20 |
| 9  | LVGL is imported from the Zephyr manifest for the GUI. | 2026-12-20 |
| 10 | No MCUboot: the board boots with ESP "simple boot" (`BOOTLOADER_NONE`), a single image with no OTA slots. | 2026-12-20 |
| 11 | The micro-SD slot is unused; its VSPI controller drives the touch controller. | 2026-12-20 |
| 12 | The project is licensed Apache-2.0, via the `LICENSE` file. Source files carry no licence headers. | 2026-12-20 |
| 13 | Kconfig `help` text is not a comment and is kept in Kconfig files. | 2026-12-20 |
| 14 | The UI keeps the palette, layout and DRO of chipmagnet's `pendant-cyd` jog screen. | 2026-12-20 |
| 15 | Tapping a DRO row selects the jog axis; there are no separate X/Y/Z buttons. | 2026-12-20 |
| 16 | Jog step sizes are 0.01, 0.1 and 1 mm, shown to the right of the DRO. One turn of the MPG is about 100 mm at the largest step. | 2026-12-20 |
| 17 | The top bar shows only machine state, link signal and battery icons: no pendant name, no battery percentage, and no second status line. | 2026-12-20 |
| 18 | A dead-man button must be held for the pendant to send anything to the machine, including stop. Released, the menus still work but nothing is sent. E-stop is on the machine. | 2026-12-20 |
| 19 | The dead-man is the BOOT button (GPIO0) for now. | 2026-12-20 |
| 20 | Jogging is by an MPG quadrature encoder on GPIO 22 and 27. There are no other physical keys. | 2026-12-20 |
| 21 | The pendant talks to the LinuxCNC host over USB, using the CYD's own USB port. ESP-NOW (via an ESP32-C3 SuperMini on the host) is dropped for now. The protocol is not yet defined. | 2026-12-20 |
| 22 | The UI has a probe menu with a Load probe button that runs `M6 T99` (loads the probe and touches it off on the toolsetter). | 2026-12-20 |
| 23 | Probe targets are the 4 sides, 4 corners and top face of the stock. | 2026-12-20 |
| 24 | Each probe can either measure or zero (set the work offset). | 2026-12-20 |
| 25 | The firmware has three contexts: the encoder (input thread, highest), a comms thread that syncs with LinuxCNC, and the UI at the lowest priority with guaranteed runtime. | 2026-12-20 |
| 26 | The link is UART0 through the CYD's CH340 USB-serial chip. | 2026-12-20 |
| 27 | LinuxCNC does the motion: the pendant sends every wheel step and LinuxCNC turns them into movement, stopping when the wheel stops. | 2026-12-20 |
| 28 | The protocol is bidirectional, and the host sends the pendant details of the running program. | 2026-12-20 |
| 29 | Each frame carries the sender's full real-time state, built from live state at every send period, like a HID report. Messages are never queued, and a lost or corrupted frame is simply replaced by the next. | 2026-12-20 |
| 30 | Wheel jogs use LinuxCNC velocity mode unchanged. LinuxCNC drops wheel distance beyond one stopping distance, which can cut short large steps; that is accepted, and the pendant does not tune `jog-accel-fraction` or limit motion itself. | 2026-12-20 |
| 31 | The firmware is split into one folder per concern, and `main.c` sets everything up. | 2026-12-20 |
| 32 | Modules talk through zbus. The UI is told the current state over zbus and publishes the user's actions; comms exchanges state and commands with the host over zbus. | 2026-12-20 |
| 33 | The encoder context runs at a high enough priority not to miss steps; the UI thread publishes the encoder ticks, the dead-man and touch presses to the rest of the system. | 2026-12-20 |
| 34 | State machines use Zephyr SMF, not hand-rolled code. | 2026-12-20 |
| 35 | Each glyph, font and symbol in the UI has its own file. | 2026-12-20 |
| 36 | The top bar has no link signal strength (replacing that part of decision 17); the machine state (OFFLINE, IDLE, JOG, MDI and so on) stays. | 2026-12-20 |
| 37 | The top bar centres the machine state with no status ring, and its background turns blue while the dead-man is held. | 2026-12-20 |
| 38 | Messages such as `HOLD BUTTON` and `REJECTED` appear in the top bar, replacing toasts; the bar keeps its height and the text shrinks to fit. | 2026-12-20 |
| 39 | The tool in the spindle shows as a badge at the right of the top bar on every page, so Load probe can be confirmed. | 2026-12-20 |
| 40 | Pages other than Jog show a one-line mini DRO above the tabs, truncated (not rounded) to two decimals; the Jog page shows the loaded file name there instead. | 2026-12-20 |
| 41 | No RUN, HOLD or STOP buttons, to avoid mis-presses. | 2026-12-20 |
| 42 | No file picker for now. Files would come from the LinuxCNC machine, never from storage on the pendant. | 2026-12-20 |
| 43 | Every command needs the dead-man, including zeroing, so the Zero page has no amber outlines or legend. | 2026-12-20 |
| 44 | The Probe page shows a small 3D view of the stock and the selected probe's moves, with a key for the XY and Z distances, instead of naming the target or listing settings. | 2026-12-20 |
| 45 | Probe targets are X left and right, Y front and back, the top face (Z), and the 4 outside corners, which probe X and Y in one routine. Inside corners, boss, hole, web, slot and angle come later. | 2026-12-20 |
| 46 | The probe distances come from the LinuxCNC INI over the protocol; the pendant has no probe settings of its own. | 2026-12-20 |
| 47 | While the dead-man is held, the top bar fills with the colour of the machine state (replacing the always-blue bar in decision 37); `HOLD BUTTON` clears as soon as the dead-man is pressed. | 2026-12-20 |
| 48 | The Jog DRO rows do not change with the dead-man; only the selection is shown. | 2026-12-20 |
| 49 | The host frame reports which axes are at a soft limit, and the top bar says so (for example `X+ LIMIT`) when a jog reaches or pushes into one. | 2026-12-20 |
| 50 | The simulated machine uses the PrintNC's INI values (speeds, accelerations, soft limits, probe distances). | 2026-12-20 |
| 51 | The active work offset (for example `G54`) shows next to the tool badge; the pendant cannot change it yet. | 2026-12-20 |
| 52 | The Setup page shows the firmware as its short git hash, with `+` for uncommitted changes. | 2026-12-20 |
| 53 | Fonts are rasterised unhinted with kerning, and sans text uses proportional digits; the monospace DRO keeps tabular digits. | 2026-12-20 |
| 54 | While offline the pendant shows no `HOLD BUTTON` and drops every command; a request still pending when the link drops is never sent after it returns. | 2026-12-20 |
| 55 | The host reads the INI (from `INI_FILE_NAME`) at start-up and exits if it cannot open it, rather than running on default probe settings. | 2026-12-21 |
| 56 | Home all is a pendant command (LinuxCNC `home(-1)`, then teleop). Until every joint is homed a panel with Home all covers Jog, Probe and Zero, and the wheel does not jog. | 2026-12-21 |
| 57 | While LinuxCNC is paused (such as the M0 in the M6 tool change) a panel with Resume covers Jog, Probe and Zero. Resume sends `auto(AUTO_RESUME)` even while the paused request is pending. The pendant has no pause button. | 2026-12-21 |
| 58 | The wheel is smoothed by a realtime `ilowpass` per axis in the HAL file, with the host sending 100 counts per detent. | 2026-12-21 |
| 59 | Probe targets call the PrintNC routines (`probe_corner`, `probe_x`, `probe_y`, `probe_z`) with the INI's along and step-out; Measure passes report 1, Zero report 0. Measure and Zero need T99 in the spindle. | 2026-12-21 |
| 60 | LinuxCNC messages reach the pendant through Axis: `host/axis/znc_axisrc.py` (`USER_COMMAND_FILE`) wraps Axis's error poll and sends each message to the host by UDP on localhost, because the error channel is a queue and a second reader would take messages from Axis. Errors always show; info only during and just after a pendant request that isn't a tool change. They show as a pop-over until tapped. | 2026-12-21 |
| 61 | While paused in a tool change the pendant shows `Load tool N` (from `pocket_prepped`) above Resume. | 2026-12-21 |
| 62 | The tab bar has three tabs: Jog, Probe and a menu grid for every other page. A gear at the right of the top bar opens settings (the old Setup page). Program stays in the grid, not a fourth tab, until it has been used for a while. Replaces the Jog, Probe, Zero, Setup tabs. | 2026-12-23 |
| 63 | The Zero page is gone. Zero X, Y, Z and all move to a Set zero switch on the Probe page; Go X0 Y0 and Safe Z move to the Jog page. | 2026-12-23 |
| 64 | The Jog steps are 1 mm (top) and 0.1 mm; 0.01 mm is dropped. Safe Z takes the third place in the step column, styled as a command, and Go X0 Y0 is a full-width button under the DRO. The Jog page no longer shows the file name (replaces part of decisions 16 and 40). | 2026-12-23 |
| 65 | Until the machine is on and homed, a takeover covers the page, strip and tabs with one button, Power on and then Home all, above a two-step checklist. The gear and the machine state still work (replaces the Not homed panel of decision 56). | 2026-12-23 |
| 66 | Power on is a pendant command: reset the E-stop, wait for the Remora link, reset again while still in E-stop, then machine on. Power off is machine off. Both need the dead-man. The pendant has no E-stop: the machine's E-stop cuts motor and spindle power. | 2026-12-23 |
| 67 | Tapping the machine state in the top bar opens a machine sheet with power, homed and link, and Power on or off and Home all. | 2026-12-23 |
| 68 | A Spindle page in the grid has CCW, Off and CW and the speed. Tapping the speed lets the wheel edit it, 100 RPM per detent (10,000 RPM per turn; was 2000 per turn, too sluggish in use) within the INI's minimum and maximum; tapping elsewhere sets it. Editing while stopped stays on the pendant; while the spindle runs a change applies at once, only while the dead-man is held. During a program the wheel edits the spindle override and the direction buttons send nothing. With T99 in the spindle CW and CCW send nothing. | 2026-12-23 |
| 69 | No gear in the top bar: Settings is a tile in the grid, so the top bar is only state and badges. Supersedes the gear in 62 and 65; during the takeover Settings is out of reach, which is fine while it is read-only. | 2026-12-23 |
| 70 | The Probe tab opens a probing grid, one level down from the tabs: Outside, Inside, Top, Boss, Hole, Angle, Web, Slot, Zero, Calibrate, Runout and Setup, 3 x 4 tiles. On one of those pages the tab reads `< Outside` (and so on) and returns to the grid; from another tab it reopens the last probing page. The machine grid stays one level. Replaces the Probe tab of 62 and the Set zero switch of 63. | 2026-12-23 |
| 71 | One page per probing operation, no toggles. The drawing fills the body and the target nearest a tap anywhere in it is picked, so each target owns a large share of the screen. Web and Slot pick the axis with two large buttons (Centre X, Centre Y). | 2026-12-23 |
| 72 | No per-page gear. One Probe setup page holds every setting, over two screens with large < and > buttons: depth, along, step out, size X, size Y, angle spacing and points, pin diameter, runout angles and calibration touches. Size X and Y are shared by Boss, Hole, Web and Slot; size Y 0 means the same as X (round); size X 0 means unknown, which Hole and Slot search for. A value left at 0 uses the INI or routine default and says `INI`. Values are kept until power off. The wheel edits them, faster when turned fast. | 2026-12-23 |
| 73 | The screen is resistive: no scrolling, swipes or long presses. Anything longer than a screen pages with buttons, and touch targets stay at least about 44 px. | 2026-12-23 |
| 74 | The Angle page's Rotate runs `probe_angle` to set the work offset's rotation (G10 L2 R); Measure only reports. The Zero page shows the rotation with a Clear button (G10 L2 P0 R0). | 2026-12-23 |
| 75 | A rotated work offset shows on every page: the top bar's offset badge reads `G54R` in amber text. The angle itself doesn't matter there; the machine sheet, one tap away on that bar, shows it and clears it, as the Zero page also does. | 2026-12-24 |
| 76 | The host runs with or without the pendant and reconnects by itself. Unplugging sends nothing to the machine, so a running job carries on. A request, wheel turn or spindle change from before the link comes back is never acted on. | 2026-12-24 |
| 77 | Safe Z and Go X0 Y0 sit side by side at the bottom of the Jog page, 30 px clear of the Z row, and the step chips fill the column beside the rows, because the old buttons touched the Z row and got pressed by accident with the dead-man held. Go X0 Y0 is blocked, on the pendant and by the host, unless Z is at the safe height or above. Replaces the button layout of 64. | 2026-12-24 |
| 78 | `protocol/protocol.toml` is the only definition of the protocol; the firmware header is generated from it and the host reads it. The protocol version is the number of commits to that file, or unknown (0) without a full clone that descends from the project's first commit, or with uncommitted changes to the file. | 2026-12-25 |
| 79 | Different protocol versions, or an unknown one on either side, never work together: no link, jogging or requests. The pendant shows `UPDATE NEEDED` and the host logs it. Only the frame header and the version frame are frozen, so each side can always say what the other is. | 2026-12-25 |
| 80 | The firmware and host are released together in one zip with its own updater, which the web UI runs with LinuxCNC stopped; the machine is homed again afterwards. Flashing while the host keeps running was dropped, because a protocol change needs both ends updated anyway. The web UI also takes a `.bin` alone and warns if the protocols differ. Updates use `esptool` over the USB cable, still without MCUboot. | 2026-12-25 |
| 81 | The linker places a version block at a fixed address, 0xF000 in the image, and the build appends a SHA-256 to `znc-pendant.bin`. No header at the front, which would move the image off its flash address. The hash finds damage only; releases are not signed. The web UI reads the block, so its place and format don't change without changing the web UI first. | 2026-12-25 |
| 82 | A machine's own settings, such as the serial port, stay in its `.ini`, outside releases: the updater never changes them. `docs/machine-setup.md` is the runbook, and lists any config change a release needs. | 2026-12-25 |
| 83 | Every update also updates the pendant's HAL file: the machine's `.ini` loads it from the installed release and gives the port in `[ZNC_PENDANT]PORT`. Per-machine MDI commands and wheel smoothing are dropped from the setup, because edits to that file would not survive an update. | 2026-12-25 |
| 84 | A grid page, Program, has Start (Resume while paused), Hold and Stop. Hold and Stop work without the dead-man, because stopping should never be harder than starting; everything that starts motion still needs it. Replaces 41, and makes an exception to 43. | 2026-12-25 |
| 85 | While a move waits for the spindle to reach speed the top bar shows `WAIT SPINDLE`. It is live state from the host, off unless the `.ini` names the at-speed input. | 2026-12-25 |
| 86 | A request refused because something else is running shows `BUSY`, not `REJECTED`. | 2026-12-25 |
| 87 | The screen turns off after 5 minutes without use, and only the dead-man button wakes it; the waking press does nothing else. It stays on while the machine is running, paused or has the spindle turning. The link stays up. | 2026-12-25 |
| 88 | Size X, Size Y and Angle spacing on Probe setup step 1 mm per detent with no acceleration: probing finds the exact size, and the speed-up made one detent jump by up to 100 mm. Changes part of 72. | 2026-12-25 |
| 89 | Load probe becomes Unload probe (`M6 T0`) while T99 is in the spindle. The host refuses it for any other tool. It pauses with `Remove tool 99` until Resume, like loading. | 2026-12-25 |

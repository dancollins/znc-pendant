# ZNC Pendant

Just another CNC pendant - but with Zephyr!

Inspired by several others; jog2k, chipmagnet and fluidnc!

## Workspace setup

This repo is the west manifest (T2 topology). From an empty parent directory:

```sh
git clone git@github.com:dancollins/znc-pendant.git
python -m venv .venv && . .venv/bin/activate && pip install west
west init -l znc-pendant
west update
west packages pip --install
west blobs fetch hal_espressif
```

## Build / flash

Target is a Sunton ESP32-2432S028R "Cheap Yellow Display" (board `cyd`, defined in
`boards/sunton/cyd`).

```sh
pip install -r znc-pendant/scripts/requirements-build.txt
west build -b cyd/esp32/procpu znc-pendant/app
west flash
west espressif monitor
```

Fonts are generated at build time from `app/src/ui/fonts` with Pillow.

The normal build uses the USB serial port for the LinuxCNC link only, so
there is no console. For logs and the simulated host, build with
`-- -DEXTRA_CONF_FILE=debug.conf -DEXTRA_DTC_OVERLAY_FILE=debug.overlay`.

## Installing on LinuxCNC

The pendant talks to a small Python program on the LinuxCNC PC, which shows up
in HAL as the `znc-pendant` component. It drives the axis jog-wheel pins and
runs the pendant's buttons as MDI. Tested against LinuxCNC 2.9.

### 1. Flash the pendant

Flash the firmware from your build machine first (see [Build / flash](#build--flash)).
Settings (in the grid tab) shows the firmware's git hash.

### 2. Install the host program

On the LinuxCNC PC, as the user that runs LinuxCNC:

```sh
sudo apt install python3-serial git
git clone https://github.com/dancollins/znc-pendant.git ~/znc-pendant
sudo ln -s ~/znc-pendant/host/bin/znc-pendant /usr/local/bin/znc-pendant
sudo usermod -aG dialout $USER
```

Log out and back in so the `dialout` group applies. The host needs only
`host/` from the repo and the `hal` and `linuxcnc` modules that LinuxCNC
installs; no west or Zephyr.

To update later, run `git -C ~/znc-pendant pull` and restart LinuxCNC.

### 3. Find the serial port

Plug the pendant in and run:

```sh
ls -l /dev/serial/by-id/
```

The CYD's CH340 shows up as something like `usb-1a86_USB_Serial-if00-port0`.
Use that `/dev/serial/by-id/...` path rather than `/dev/ttyUSB0`, which can
change between boots. Check the link before involving LinuxCNC:

```sh
znc-pendant --backend sim --port /dev/serial/by-id/<your-port> -v
```

The pendant's top bar should leave OFFLINE. Stop it with Ctrl-C.

### 4. Add the HAL file

Copy the HAL file into your machine config folder (next to the `.ini`):

```sh
cp ~/znc-pendant/host/hal/znc-pendant.hal ~/linuxcnc/configs/<machine>/
```

Edit the `--port` on its `loadusr` line to the by-id path from step 3. Then add
it to the `[HAL]` section of your `.ini`, after the existing `HALFILE` lines
(it needs `servo-thread` and the `axis.*` pins to exist):

```ini
[HAL]
HALFILE = <your existing files>.hal
HALFILE = znc-pendant.hal
```

The file:

- starts the host program and waits for it (`loadusr -Wn`);
- loads a realtime `watchdog` on the component's `heartbeat`, which turns off
  `axis.L.jog-enable` within 0.1 s if the host program stalls or dies;
- smooths the wheel with a realtime `ilowpass` per axis (`znc-lp-x/y/z`), then
  links `jog-counts` and `jog-scale` for X, Y and Z, and sets velocity mode.
  Raise the filters' `gain` (0.02) for a crisper wheel, lower it for smoother.

Check for clashes before starting LinuxCNC. Each HAL pin can be linked only
once, so LinuxCNC refuses to start with a "pin already linked" or "already
loaded" error if:

- another file (an MPG, a gamepad file such as `xbox.hal`) already links
  `axis.L.jog-counts`, `jog-scale`, `jog-enable` or `jog-vel-mode`; or
- the config already loads `watchdog`.

Search with `grep -n "jog-\|watchdog" ~/linuxcnc/configs/<machine>/*.hal` and
merge or remove the clashing lines.

### 5. Show LinuxCNC's messages on the pendant (optional)

To see errors (such as a probe that found nothing) and Measure results on the
pendant, have Axis pass its messages on. In the `.ini`'s `[DISPLAY]` section:

```ini
[DISPLAY]
USER_COMMAND_FILE = ~/znc-pendant/host/axis/znc_axisrc.py
```

Axis still shows every message as before; it also sends a copy to the host on
127.0.0.1 port 47661. If you already have a `USER_COMMAND_FILE` or
`~/.axisrc`, add the file's contents to the end of yours instead (Axis reads
only one, and the `.ini` setting wins).

### 6. Try it

1. Start LinuxCNC. The pendant can be plugged in before or after, and unplugged
   and plugged back in at any time; the host reconnects within about a second.
2. Check the component is there: `halcmd show pin znc-pendant`.
3. Take the machine out of E-stop, switch it on and home it. The wheel only
   jogs in manual (teleop) mode on a homed machine.
4. Hold the dead-man (BOOT) button and turn the wheel. Nothing is sent without
   it held, including button presses.

If the watchdog trips (the host was stopped or stalled), the wheel stays off
until you switch the machine off and on again.

### Buttons and MDI

Until the machine is on and homed the pendant walks you through it: Power on
(out of E-stop, which it resets twice if the first reset doesn't take, then
machine on), then Home all. It shows a Resume button while LinuxCNC is paused,
for example at your tool change's `M0`. Tapping the state at the top opens the
machine sheet with Power off. The pendant has no E-stop; use the machine's.

The Spindle page (from the grid tab) runs the spindle CW, CCW or off at the
speed set with the wheel, within your `.ini`'s `[DISPLAY]MIN_SPINDLE_0_SPEED`
and `MAX_SPINDLE_0_SPEED`. CW and CCW do nothing with T99 (the probe) loaded.

Each other button runs one MDI command when the machine is homed and the
interpreter is idle:

| Button | Default MDI |
|--------|-------------|
| Zero axis | `G10 L20 P0 X0` (Y0, Z0) |
| Zero all | `G10 L20 P0 X0 Y0 Z0` |
| Go X0 Y0 | `G0 X0 Y0`, only with Z at the Safe Z height or above |
| Safe Z | `G53 G0 Z0` |
| Load probe | `M6 T99` (runs your M6 remap, so the machine moves) |
| Probe | The PrintNC's probe routine for the page and target: `probe_corner`, `probe_corner_in`, `probe_x`, `probe_y`, `probe_z`, `probe_boss`, `probe_hole`, `probe_web`, `probe_slot`, `probe_angle`, `probe_calibrate` or `probe_runout` (see [protocol](docs/spec/protocol.md#requests)) |
| Clear rotation | `G10 L2 P0 R0` |

Override any of them on the `loadusr` line with `--command ACTION=MDI`, for
example `--command "SAFE_Z=G53 G0 Z-5"`. Action names are `ZERO_AXIS`,
`ZERO_ALL`, `GOTO_XY0`, `SAFE_Z`, `LOAD_PROBE` and `CLEAR_ROTATION`; the probe
calls are fixed. `SAFE_Z` must be a `G53` move with a Z value: that height is
also what Go X0 Y0 checks.

Probing needs your config's probe routines on its `SUBROUTINE_PATH`.

The Probe tab opens a grid of probing pages: Outside, Inside, Top, Boss, Hole,
Angle, Web, Slot, Zero, Calibrate, Runout and Setup. Probe setup holds every
value the routines take (depth, along, step out, sizes, angle spacing and
points, pin diameter, runout angles, calibration touches), set with the wheel.
A value left at 0 uses your `.ini`'s `[PROBE]` section (`ALONG`, `DEPTH`,
`TOLERANCE`, `MAX_SEEK`, `CAL_TOUCHES`) or the routine's default. The host reads it at start-up and
exits with an error if it cannot open the INI, which stops LinuxCNC starting.

## Host development

```sh
pip install -r znc-pendant/scripts/requirements-host.txt
znc-pendant/host/bin/znc-pendant --backend sim --port /dev/ttyUSB0 -v
(cd znc-pendant/host && python -m pytest)
```

`--backend sim` runs against a simulated machine without LinuxCNC, to drive the
UI: everything works, Power on, Home all, the spindle, tool changes pause with `Load tool N` until
Resume, and probes complete with a made-up result shown as a message (Zero sets
the offset). It starts in E-stop. Add `--sim-probe-error` to make every probe end in an error
instead. To run the
pendant against a real LinuxCNC simulator in podman:

```sh
znc-pendant/host/sim/run.sh /dev/ttyUSB0
```

It starts unhomed, and M6 ends in an `M0` like the PrintNC's tool change. To
probe with your own routines against a simulated block (machine X 20 to 120,
Y 20 to 80, top at Z -20), give it your machine config folder:

```sh
ZNC_CONFIG=path/to/flexi-hal znc-pendant/host/sim/run.sh /dev/ttyUSB0
```

## Screenshots

```sh
west build -b native_sim/native/64 znc-pendant/app -d build-sim
python znc-pendant/scripts/screenshots.py
```

This writes PNGs of each screen to `docs/screenshots/`.

## Lint

```sh
pip install -r znc-pendant/scripts/requirements-lint.txt
znc-pendant/scripts/lint.sh
```

## Documentation

- [docs/decisions.md](docs/decisions.md): decisions agreed by the project owner
- [docs/spec/](docs/spec/README.md): how it works

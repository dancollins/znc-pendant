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

If a clean build (`-p`) cannot find the Zephyr SDK, run the SDK's `setup.sh -c`
once, or set `ZEPHYR_SDK_INSTALL_DIR` to its folder.

Fonts are generated at build time from `app/src/ui/fonts` with Pillow.

The normal build uses the USB serial port for the LinuxCNC link only, so
there is no console. For logs and the simulated host, build with
`-- -DEXTRA_CONF_FILE=debug.conf -DEXTRA_DTC_OVERLAY_FILE=debug.overlay`.

## Installing on LinuxCNC

The pendant talks to a small Python program on the LinuxCNC PC, which shows up
in HAL as the `znc-pendant` component. It drives the axis jog-wheel pins and
runs the pendant's buttons as MDI. Tested against LinuxCNC 2.9.

The host program and the firmware must have the same protocol version, so a
release zip holds both and its updater installs both.

### 1. Make a release

On your build machine, with everything committed and pushed to `main`:

```sh
west build -p -b cyd/esp32/procpu znc-pendant/app
python znc-pendant/scripts/release.py
```

Copy `release-out/znc-pendant-<version>.zip` to the LinuxCNC PC.

### 2. Find the serial port

On the LinuxCNC PC, as the user that runs LinuxCNC:

```sh
sudo apt install python3-serial pipx
pipx install esptool
sudo usermod -aG dialout $USER
```

Log out and back in so the `dialout` group applies. Plug the pendant in and run:

```sh
ls -l /dev/serial/by-id/
```

The CYD's CH340 shows up as something like `usb-1a86_USB_Serial-if00-port0`.
Use that `/dev/serial/by-id/...` path rather than `/dev/ttyUSB0`, which can
change between boots.

### 3. Install the release

With LinuxCNC stopped:

```sh
python3 -m zipfile -e znc-pendant-<version>.zip znc-pendant-<version>
python3 znc-pendant-<version>/update.py --port /dev/serial/by-id/<your-port>
sudo ln -sf ~/.local/share/znc-pendant/current/host/bin/znc-pendant /usr/local/bin/znc-pendant
```

This flashes the pendant and installs the host program in
`~/.local/share/znc-pendant`. The host also needs the `hal` and `linuxcnc`
modules that LinuxCNC installs; no west or Zephyr. Settings (in the grid tab)
shows the firmware's git hash.

Check the link before involving LinuxCNC:

```sh
znc-pendant --backend sim --port /dev/serial/by-id/<your-port> -v
```

The pendant's top bar should leave OFFLINE. Stop it with Ctrl-C.

### Updating

Stop LinuxCNC, extract the new zip into a new folder, run its `update.py` as in
step 3, and start LinuxCNC. If an update fails, the installed host program is
unchanged and you can run it again. To go back to the previous release:

```sh
python3 ~/.local/share/znc-pendant/current/update.py --port /dev/serial/by-id/<your-port> --rollback
```

An update never changes your machine's config. Before updating, check
[Config changes](docs/machine-setup.md#config-changes) for anything to change by
hand. See
[Releases and updates](docs/spec/release.md) for the details, including what a
web server needs to do to run updates.

### 4. Set up the machine's config

Follow [Machine setup](docs/machine-setup.md) to add the pendant to your
machine's `.ini`. An update never edits your machine's files; it does replace
the pendant's own HAL file, which is part of the release.

### 5. Try it

1. Start LinuxCNC. The pendant can be plugged in before or after, and unplugged
   and plugged back in at any time; the host reconnects within about a second.
2. Check the component is there: `halcmd show pin znc-pendant`.
3. Take the machine out of E-stop, switch it on and home it. The wheel only
   jogs in manual (teleop) mode on a homed machine.
4. Hold the dead-man (BOOT) button and turn the wheel. Only Hold and Stop
   on the Program page work without it held.

If the watchdog trips (the host was stopped or stalled), the wheel stays off
until you switch the machine off and on again.

### Buttons and MDI

Until the machine is on and homed the pendant walks you through it: Power on
(out of E-stop, which it resets twice if the first reset doesn't take, then
machine on), then Home all. It shows a Resume button while LinuxCNC is paused,
for example at your tool change's `M0`. Tapping the state at the top opens the
machine sheet with Power off. The pendant has no E-stop; use the machine's.

The Program page (from the grid tab) starts, holds, resumes and stops the loaded
program. Start and Resume need the dead-man; Hold and Stop don't. Stop is not an
E-stop.

The screen turns off after 5 minutes without use while the machine is idle. Press
the dead-man button to wake it.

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
| Unload probe | `M6 T0`, in place of Load probe while T99 is in the spindle (also runs your M6 remap) |
| Probe | The PrintNC's probe routine for the page and target: `probe_corner`, `probe_corner_in`, `probe_x`, `probe_y`, `probe_z`, `probe_boss`, `probe_hole`, `probe_web`, `probe_slot`, `probe_angle`, `probe_calibrate` or `probe_runout` (see [protocol](docs/spec/protocol.md#requests)) |
| Clear rotation | `G10 L2 P0 R0` |

Safe Z must stay a `G53` move with a Z value: that height is also what Go X0 Y0
checks. The host's `--command ACTION=MDI` option overrides a command (the probe
calls are fixed) when you run it by hand; the release's HAL file does not use it.

Probing needs your config's probe routines on its `SUBROUTINE_PATH`.

The Probe tab opens a grid of probing pages: Outside, Inside, Top, Boss, Hole,
Angle, Web, Slot, Zero, Calibrate, Runout and Setup. Probe setup holds every
value the routines take (depth, along, step out, sizes, angle spacing and
points, pin diameter, runout angles, calibration touches), set with the wheel.
A value left at 0 uses your `.ini`'s `[PROBE]` section (`ALONG`, `DEPTH`,
`TOLERANCE`, `MAX_SEEK`, `CAL_TOUCHES`) or the routine's default. The host reads it at start-up and
exits with an error if it cannot open the INI, which stops LinuxCNC starting.

## Host development

To run the host on the LinuxCNC PC from a git clone instead of a release:

```sh
git clone https://github.com/dancollins/znc-pendant.git ~/znc-pendant
sudo ln -sf ~/znc-pendant/host/bin/znc-pendant /usr/local/bin/znc-pendant
```

The host needs `host/`, `protocol/` and the git history (so not a shallow
clone), because it works out the protocol version from git. After a `git pull`,
flash firmware built from the same commit. Releases never touch the clone; to
return to them, repeat the `ln` command in step 3 of the install and run
`~/.local/share/znc-pendant/current/update.py` to flash the matching firmware.

From the workspace folder:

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
- [docs/machine-setup.md](docs/machine-setup.md): setting up a machine's HAL and INI files
- [docs/spec/](docs/spec/README.md): how it works

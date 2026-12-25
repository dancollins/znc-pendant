# Machine setup

A runbook for the parts of a pendant install that belong to the machine, not to
the release. The updater never reads or changes them. Make each change by hand,
with LinuxCNC stopped and a copy of the config folder saved first.

An agent or the web UI may show these steps and suggest a change, but the
machine's owner approves each edit.

| Setting | Where | Why it is the machine's |
|---------|-------|-------------------------|
| Serial port | `[ZNC_PENDANT]PORT` in the `.ini` | Depends on the USB adapter. The updater needs the same path in its own `--port`. |
| Other jog inputs | The machine's other HAL files | Can clash with the pendant's pins |
| Spindle at-speed input (optional) | `[SPINDLE_DRIVE]AT_SPEED` in the `.ini` | Depends on the machine's wiring |
| Load order, probe and spindle limits | The `.ini` | Different on every machine |
| Which host program runs | `/usr/local/bin/znc-pendant` | Can be a release or a git clone |

The pendant's HAL file is part of the release. The `.ini` loads it from the
installed release, so an update or rollback changes it together with the host
program. Don't edit it: an edit makes the release fail its checks, and the next
update replaces it.

## Find the port

```sh
ls -l /dev/serial/by-id/
```

Use the `/dev/serial/by-id/...` path; `/dev/ttyUSB0` can change between boots. On
a machine that already works, keep the port it has: `PORT` in the `.ini`, or, on
an install older than this file, `--port` on the `loadusr` line of the machine's
own `znc-pendant.hal`.

## Load the HAL file

In the machine's `.ini`, add the file to the `[HAL]` section, after the existing
`HALFILE` lines (it needs `servo-thread` and the `axis.*` pins to exist), and give
the port in its own section:

```ini
[HAL]
HALFILE = <your existing files>.hal
HALFILE = ~/.local/share/znc-pendant/current/host/hal/znc-pendant.hal

[ZNC_PENDANT]
PORT = /dev/serial/by-id/<port>
```

LinuxCNC does not start if `PORT` is missing. The file:

- starts the host program and waits for it (`loadusr -Wn`);
- loads a realtime `watchdog` on the component's `heartbeat`, which turns off
  `axis.L.jog-enable` within 0.1 s if the host program stalls or dies;
- smooths the wheel with a realtime `ilowpass` per axis (`znc-lp-x/y/z`), then
  links `jog-counts` and `jog-scale` for X, Y and Z, and sets velocity mode.

Check for clashes before starting LinuxCNC. Each HAL pin can be linked only
once, so LinuxCNC refuses to start with a "pin already linked" or "already
loaded" error if:

- another file (an MPG, a gamepad file such as `xbox.hal`) already links
  `axis.L.jog-counts`, `jog-scale`, `jog-enable` or `jog-vel-mode`; or
- the config already loads `watchdog`.

Search with `grep -n "jog-\|watchdog" ~/linuxcnc/configs/<machine>/*.hal` and
merge or remove the clashing lines.

## Show LinuxCNC's messages on the pendant (optional)

To see errors (such as a probe that found nothing) and Measure results on the
pendant, have Axis pass its messages on. In the `.ini`'s `[DISPLAY]` section:

```ini
[DISPLAY]
USER_COMMAND_FILE = ~/.local/share/znc-pendant/current/host/axis/znc_axisrc.py
```

Axis still shows every message as before; it also sends a copy to the host on
127.0.0.1 port 47661. If you already have a `USER_COMMAND_FILE` or
`~/.axisrc`, add the file's contents to the end of yours instead (Axis reads
only one, and the `.ini` setting wins).

## Show when a move waits for the spindle (optional)

LinuxCNC holds the first feed move after M3 until the spindle is at speed. To have
the pendant show `WAIT SPINDLE`, connect the signal that drives
`spindle.0.at-speed` to a spare digital input as well, and name its number:

```ini
[SPINDLE_DRIVE]
AT_SPEED = 4
```

for `motion.digital-in-04`. LinuxCNC only makes inputs 00 to 03 unless `num_dio`
on its `motmod` line is higher, so input 04 needs `num_dio=5` or more. Without the
setting the pendant shows no waits.

## Move from a git clone to releases

Once, after installing the first release:

1. See what the command runs now, and note it:

   ```sh
   readlink -f /usr/local/bin/znc-pendant
   ```

2. Point it at the current release:

   ```sh
   sudo ln -sf ~/.local/share/znc-pendant/current/host/bin/znc-pendant /usr/local/bin/znc-pendant
   ```

3. If the machine's HAL file or a service gives the host's full path, change
   that instead.
4. If the `.ini` uses `znc_axisrc.py`, change its path to
   `~/.local/share/znc-pendant/current/host/axis/znc_axisrc.py`.

Until step 2 is done LinuxCNC starts the old host, and the pendant shows
OFFLINE. To go back, point the command at the noted path and flash the firmware
that matches it. Later releases need none of this.

## Config changes

Add a row here in the same commit as any change that needs an edit to a machine's
config, such as a new HAL pin or INI setting. After an update, do the rows newer
than the release you had. For a rollback, undo them.

| Date | Change to make |
|------|----------------|
| 2026-12-25 | First release (`49a344b`, a test build): [move from a git clone](#move-from-a-git-clone-to-releases). |
| 2026-12-25 | The HAL file now comes from the release. Install the release **first**, then, before starting LinuxCNC, replace the `.ini`'s `HALFILE` line for the machine's own `znc-pendant.hal` with the two settings in [Load the HAL file](#load-the-hal-file), using the port from the old file. Loading both stops LinuxCNC starting. Rolling back to `49a344b` needs the old `HALFILE` line back, because that release's HAL file always uses `/dev/ttyUSB0`. |
| 2026-12-25 | Optional: [show when a move waits for the spindle](#show-when-a-move-waits-for-the-spindle-optional). |

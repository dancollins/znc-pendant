# Protocol

Built: firmware `src/comms/`; host
component in `host/`. Agreed points are decisions 26 to 29 in
[decisions.md](../decisions.md); field layouts, periods and rates below are
implementation choices.

## Link

- UART0 through the CH340 USB-serial chip. The host sees `/dev/ttyUSB*` (Linux
  `ch341` driver).
- 921600 baud, 8N1, no flow control.
- The CH340 has bulk USB endpoints only; there is no isochronous option.
  Real-time behaviour comes from the protocol instead (below).
- The board's DTR/RTS lines drive the ESP32 reset and boot pins through the
  usual two-transistor auto-reset circuit. Linux asserts both on open, which
  leaves the ESP32 running. The host then releases RTS before DTR: releasing
  DTR first pulls EN low and resets the pendant. Closing the port may still
  reset it.

## Principles

- Both sides send one fixed-size frame per period, built from live state at send
  time. Each frame is a complete snapshot of the sender's real-time state.
- Nothing is queued. A lost, corrupted or late frame is ignored; the next frame
  replaces it.
- The receiver drains everything available and uses only the newest valid
  frame.
- Counters are running totals, never deltas, so skipped frames lose nothing.
- Either side treats about 100 ms without a valid frame as link lost.

## Framing

Each frame is `COBS(payload || CRC-16)` followed by a `0x00` delimiter. The
CRC is CRC-16/CCITT-FALSE (polynomial 0x1021, initial value 0xFFFF; Zephyr
`crc16_itu_t(0xFFFF, ...)`), stored little-endian. Bytes
that do not decode to a frame with a valid CRC and a known type and length are
discarded. This also skips the ESP32 boot ROM output after a reset.

The pendant sends nothing but frames on UART0. Console and log output go to
UART0 only in a debug build.

## Pendant to host

Every 10 ms, from the comms thread. Little-endian, 33 bytes.

| Field | Type | Meaning |
|-------|------|---------|
| type | u8 | Frame type |
| seq | u8 | Rolling frame counter |
| flags | u8 | Bit 0 dead-man held; bit 1 Jog page shown; bit 2 spindle speed being edited |
| axis | u8 | Selected axis |
| step | u8 | Selected step index |
| jog_count | s32 | Running total of MPG detents, wrapping |
| action_id | u16 | Id of the latest one-off request; 0 for none |
| action | u8 | Request type (zero axis, zero all, go X0 Y0, safe Z, load probe, probe, home all, resume, power on, power off, spindle, clear rotation) |
| arg | u8 | Request argument (axis, probe target and mode, or spindle direction) |
| spindle_rpm | u16 | Speed on the Spindle page, RPM |
| spindle_override | u16 | Spindle override on the Spindle page, percent |
| params | 4 x s32 | Probe parameters for the latest request, below |

The UART is interrupt driven. The pendant holds one frame slot: if the previous
frame has not yet been moved into the 128-byte hardware FIFO, the new frame is
skipped. Received bytes go into a 512-byte ring buffer; each comms pass decodes
everything available and uses the newest valid host frame.

Field values: `axis` 0-2 is X, Y, Z. `step` 0-2 is 0.01, 0.1, 1 mm (the pendant
offers 0.1 and 1). `action`: 1 zero axis (`arg` = axis), 2 zero all, 3 go X0 Y0,
4 safe Z, 5 load probe, 6 probe (`arg` = target, plus 0x80 for Zero, Rotate
or Run; without it the routine only measures), 7 home all, 8 resume,
9 power on, 10 power off, 11 spindle (`arg` 0 off, 1 CW, 2 CCW, at
`spindle_rpm`), 12 clear rotation. Machine `state`: 0 offline, 1 idle, 2 jog, 3 run, 4 hold,
5 probe, 6 alarm (unused), 7 MDI, 8 homing, 9 E-stop, 10 off (out of E-stop,
machine off). `action_result`: 0 pending, 1 done, 2 rejected, 3 failed.

Probe targets: 0-8 outside the stock and 9-17 inside a pocket, each row-major
from back-left (back-left, back, back-right, left, top or floor, right,
front-left, front, front-right); 18 boss, 19 hole, 20 web along X, 21 web
along Y, 22 slot along X, 23 slot along Y; 24-27 angle on the front, left,
back or right face; 28 calibrate; 29 runout. A target of 30 or more is
rejected.

`params` carry the Probe setup values with the request. Lengths are in µm;
0 means the INI or routine default.

| Targets | p0 | p1 | p2 | p3 |
|---------|----|----|----|----|
| Corners | along | depth | | |
| Faces | step out | depth | | |
| Top, floor | | | | |
| Boss, hole | size X | size Y | depth | |
| Web, slot | width | depth | | |
| Angle | step out | depth | spacing (signed) | points |
| Calibrate | pin diameter | depth | touches | |
| Runout | pin diameter | angles | depth | touches |

### One-off requests

Everything except the action fields is plain state (dead-man, page, axis, step,
`jog_count`, the spindle fields) and is never acknowledged. Only one-off
requests are: zero axis, zero all, go X0 Y0, safe Z, load probe, probe, home
all, resume, power on, power off, spindle and clear rotation. `params` belong
to the request: they repeat with it and are read only with it.

The spindle fields are state too. While the spindle edit flag and the dead-man
are both set, the host applies a change in `spindle_rpm` as the new speed of a
running spindle, and a change in `spindle_override` as the spindle override,
at most every 100 ms. A value already there when the flags are set changes
nothing; only a change while they are held does.

A button press sets a new `action_id` with its `action` and `arg`. The pendant
repeats them in every frame until the host acknowledges that id; a newer press
replaces an unacknowledged one. The host acts on each id once, and only when
the dead-man flag is set in the same frame; otherwise it acknowledges with
`rejected`. Ids start from a random value at boot and never use 0, so a
restarted pendant does not repeat ids the host has already handled.

## Host to pendant

Every 20 ms. Little-endian, 75 bytes.

| Field | Type | Meaning |
|-------|------|---------|
| type | u8 | Frame type |
| seq | u8 | Rolling frame counter |
| state | u8 | Machine state (idle, jog, running, paused, MDI, probing, homing, E-stop, off, offline) |
| pos | 3 x s32 | X, Y, Z position in µm |
| action_ack | u16 | Last `action_id` acted on |
| action_result | u8 | Result of that request |
| line | u32 | Current program line |
| lines | u32 | Program line count |
| feed_override | u16 | Percent |
| spindle_override | u16 | Percent |
| spindle_rpm | u16 | Spindle speed |
| feed | u16 | Feed rate, mm/min |
| tool | u16 | Tool number |
| run_time | u32 | Elapsed program time, s |
| limits | u8 | Axis at a soft limit: bit 2n at min, bit 2n+1 at max, for X, Y, Z |
| machine | u8 | Bit 0 every joint is homed; bit 1 spindle turning CW; bit 2 spindle turning CCW; bit 3 homed with Z at the safe height or above |
| page | u8 | Index of the slow page below |
| page_data | 32 x u8 | Slow page contents |

### Slow pages

Longer, rarely changing data rotates through `page_data`, one page per frame,
so the frame size stays fixed. A full refresh takes a few frames.

| Page | Contents |
|------|----------|
| 0 | Program file name (text) |
| 1 | Current line text |
| 2 | Active work offset, for example `G54` |
| 3 | Probe settings: four u16 in hundredths of a mm (along, depth, step-out, max seek), u8 calibration touches, s32 XY rotation in thousandths of a degree |
| 4 | Pause prompt (text), for example `Load tool 1`; empty unless paused |
| 5, 6, 7 | Message: id (u8), kind (u8: 0 info, 1 error), then 30 bytes of text each, 90 in all |
| 8 | Spindle limits: five u16 (min RPM, max RPM, default RPM, min override %, max override %) |

A message is shown once the pendant has all three parts with the same id, and
stays until it is tapped away. Id 0 means no message. The host gives each new
message the next id (1 to 255) and stops sending it (id 0) after 60 s, so a
pendant that restarts later doesn't show it again. An info message does not
replace an error posted less than 2 s before, so the error isn't hidden by
the `on_abort` handler's `Abort Parameter` line that follows it.

#### Messages

LinuxCNC's error channel is a queue: each message goes to whichever reader
polls first, so the host doesn't read it, or Axis would lose messages (tested:
two readers each got a different share). Instead `host/axis/znc_axisrc.py` runs
inside Axis (as `[DISPLAY]USER_COMMAND_FILE`) and wraps Axis's own error poll,
so Axis still gets every message and each one is also sent as a UDP datagram
(`<kind> <text>`) to 127.0.0.1:47661, where the host listens. Sending never
blocks Axis and does nothing when the host isn't running.

The host forwards every error (`NML_ERROR`, `OPERATOR_ERROR`: aborts and
`(abort, ...)`) to the pendant, and info messages (`(DEBUG, ...)`, `(MSG, ...)`)
only while a pendant request that isn't a tool change is running, and for 1 s
after: so Measure shows the routine's result, such as `probe_z: surface at
Z-20.000`, while a program's messages and the tool change's own prompt stay in
Axis.

Before sending, the host replaces each INI reference in the text, such as
`[PROBE]MAX_SEEK`, with its value from the INI, followed by its unit when the key
is in the host's table (`INI_UNITS` in `machine.py`: mm for the `[PROBE]`,
`[TOOLSENSOR]` and `[CHANGE_POSITION]` distances, mm/min for their feeds, s for
dwells). So `probe: no contact within [PROBE]MAX_SEEK` shows as `probe: no
contact within 10 mm`. A key not in the table shows its bare value, and a
reference not in the INI is left as it is.

The pause prompt is `Load tool N`, from the tool at `pocket_prepped`, while
paused with a different tool in the spindle.

At start-up the host reads the probe distances from the INI named by
`INI_FILE_NAME` (set by LinuxCNC), and exits if it cannot open it: `[PROBE]DEPTH`,
`[PROBE]MAX_SEEK`, `[PROBE]TOLERANCE` (how far the face routines step out),
`[PROBE]CAL_TOUCHES`, and optionally `[PROBE]ALONG` (default 5 mm, the
`probe_corner` default). A missing value is sent as 0, which the pendant shows
as `-- mm`. The rotation is `rotation_xy` from the status, read every loop.

## LinuxCNC side

`host/` is a Python userspace HAL component (`host/bin/znc-pendant`, which runs
`python3 -m znc_pendant_host`).

| Module | Role |
|--------|------|
| `protocol.py` | Framing and frame layouts. No LinuxCNC imports. |
| `component.py` | The loop: newest-frame decoding, link timeout, jog counts, request handling, host frames on 20 ms deadlines. |
| `transport.py` | Serial port that never queues: writes are skipped while more than 64 bytes are waiting. Reopens the port after an unplug. |
| `machine.py` | Interface the component drives. |
| `linuxcnc_backend.py` | HAL pins and the `linuxcnc` status and command API. |
| `sim_backend.py` | Simulated machine for testing without LinuxCNC, using the PrintNC's INI values: per-axis top speed and acceleration, soft limits, and probe distances. MDI moves beyond the soft limits fail. |
| `commands.py` | MDI text for each request; override with `--command ACTION=TEXT`. |
| `emulator.py` | Python pendant used by the tests. |

### Unplugging

The component runs with or without the pendant. A thread in `transport.py`
opens the port, retrying every 0.5 s while it is missing, and closes one that
has failed, so a slow open or close never holds up the loop, the heartbeat or
the watchdog. It logs the loss, one line while it waits, and the reconnection.

Unplugging sends nothing to the machine: jogging stops as for any lost link,
and a program or a request already running carries on. When the link comes back,
the first frame only sets the baseline for the jog count and the spindle
fields, and an unhandled request in it is rejected, because it was made before
the link came up. Press the button again to run it.

The port should be a `/dev/serial/by-id/` path; the `ttyUSB` number can change
on a replug.

### Jogging

- Each axis has its own count pin, `jog-counts-x/y/z`. A change in the
  pendant's `jog_count` is added to the selected axis's pin only while the link
  is up, the dead-man is held and the Jog page is shown; the other pins do not
  change. The first frame after the link comes up only sets the baseline.
- The count pins move 100 counts per detent and `jog-scale` is the selected
  step in mm divided by 100, shared by all axes. The finer counts let the
  filter below move the target in 1/100 steps.
- `host/hal/znc-pendant.hal` passes each count pin through a realtime
  `ilowpass` (`znc-lp-x/y/z`, `scale` 1, `gain` 0.02) to `axis.L.jog-counts`,
  and `jog-scale` to `axis.L.jog-scale`, with `axis.L.jog-vel-mode` true.
  Without the filter each detent reaches the planner as a step, which
  accelerates and brakes for every one. `gain` is the fraction of the remaining
  distance covered each servo period: 0.02 at 1 kHz is about a 50 ms time
  constant. Raise it for a crisper, choppier wheel, lower it for smoother.
- Wheel jogging only works in teleop (manual) mode on a homed machine.
- In velocity mode LinuxCNC drops any wheel distance more than one stopping
  distance, `max_velocity^2 / (2 * max_acceleration)`, ahead of the commanded
  position (`axis_handle_jogwheels()` in `src/emc/motion/axis.c`, 2.9). When
  the wheel stops, the axis stops within that distance. A step larger than the
  stopping distance is cut short: on the simulator config (30.48 mm/s,
  508 mm/s^2, 0.91 mm) six 1 mm detents moved 1.97 mm.

### Watchdog

The component toggles `heartbeat` on every loop. The stock realtime `watchdog`
component (timeout 0.1 s) drives every `axis.L.jog-enable` from `ok-out`, so a
stalled or killed component disables wheel jogging in realtime. No other
realtime component is needed, so the file does not clash with configs that
already load `and2`. The watchdog latches: it re-arms on a rising edge of
`enable-in`, which the example wires to `motion.motion-enabled`, so after a trip
the machine must be switched off and on. Configs that already load `watchdog`
must merge these lines.

### Requests

Requests run through `linuxcnc.command()` on a worker thread, so the loop and
heartbeat never block; a request while the worker is busy is rejected. Most
are MDI: the machine must be on, homed, not paused and the interpreter idle,
or the request is rejected. The worker switches to MDI mode, sends the command,
reports `pending` until the interpreter is idle and not paused, then reports
`done` or `failed` and switches back to manual mode so the wheel works again.
While LinuxCNC is paused (an `M0` in an M6 remap) the 600 s timeout does not
run. An `M0` from MDI sets `task_paused` but leaves `interp_state` idle, so the
worker checks both; switching mode while paused would end the pause.

Home all switches to manual and joint mode, calls `home(-1)`, waits up to 180 s
for every joint to home, then switches to teleop so the wheel works. It fails if
no joint starts homing within 2 s.

Resume does not use the worker, so it works while the paused request is still
pending: when LinuxCNC is paused it sends `auto(AUTO_RESUME)` and reports
`done`; otherwise `rejected`.

The component reads the machine's result for the latest request on every
loop. The pendant stops repeating a request once it is acknowledged, so a
result that arrives later still reaches it.

| Request | Default MDI |
|---------|-------------|
| Zero axis | `G10 L20 P0 X0` (Y0, Z0) |
| Zero all | `G10 L20 P0 X0 Y0 Z0` |
| Go X0 Y0 | `G0 X0 Y0` |
| Safe Z | `G53 G0 Z0` |
| Load probe | `M6 T99` |
| Probe | The PrintNC routine for the target, below |
| Home all | `home(-1)`, not MDI |
| Resume | `auto(AUTO_RESUME)`, not MDI |
| Power on | `state()` sequence below, not MDI |
| Power off | `state(STATE_OFF)`, not MDI |
| Spindle | `spindle()` in manual mode, not MDI |
| Clear rotation | `G10 L2 P0 R0` |

The safe height is the Z of the Safe Z command. Go X0 Y0 is rejected while the
machine Z is more than 0.01 mm below it, whatever the pendant shows. Tested
against the simulator: rejected with Z low and after an aborted Safe Z, accepted
once Safe Z had finished.

Power on runs on the worker: while LinuxCNC is in E-stop it sends
`state(STATE_ESTOP_RESET)` and waits up to 1.5 s for it to leave E-stop,
up to three times, because the PrintNC's E-stop latch only resets once the
Remora link is up, which the first reset starts. Then it sends
`state(STATE_ON)`. If the machine stays in E-stop or does not come on, the
request fails and the pendant shows an error message saying which. Power off
switches the machine off and leaves E-stop alone; the pendant has no E-stop
button.

Spindle is rejected unless the machine is on, the interpreter idle and not
paused; CW and CCW are also rejected with tool 99 (the probe) in the spindle.
The speed is clamped to `[DISPLAY]MIN_SPINDLE_0_SPEED` and
`MAX_SPINDLE_0_SPEED`. A live speed change is only applied in manual mode with
the interpreter idle and the spindle turning; a live override change is applied
whenever the machine is on, clamped to `[DISPLAY]MIN_SPINDLE_0_OVERRIDE` and
`MAX_SPINDLE_0_OVERRIDE`. These limits and `DEFAULT_SPINDLE_0_SPEED` go to the
pendant as slow page 8.

Probe calls the PrintNC config's routines, with `report` 1 for Measure (the
routine only reports) and 0 for Zero (it sets that axis's zero in the active
work offset, or for an angle the offset's rotation). A parameter of 0 falls
back: `along` to `[PROBE]ALONG` (default 5), `step_out` to
`[PROBE]TOLERANCE`, and the rest to the routine's own default from the INI.
A face is refused while it has no step out. The host refuses a negative
length, a boss or web with no size, an angle with no spacing, points outside
2-20, a calibration with no pin, and runout angles outside 2-36; the pendant
checks the same before it sends. An inside wall negates the step out, because
the routines take its sign as the side the material is on.

| Target | MDI |
|--------|-----|
| Outside corner (FL, BL, BR, FR) | `o<probe_corner> call [0/1/2/3] [along] [depth] [report]` |
| Inside corner | `o<probe_corner_in> call [0/1/2/3] [along] [depth] [report]` |
| Left, right face | `o<probe_x> call [-step / step] [depth] [report]` (sign flipped inside) |
| Back, front face | `o<probe_y> call [step / -step] [depth] [report]` (sign flipped inside) |
| Top, floor | `o<probe_z> call [0] [report]` |
| Boss, hole | `o<probe_boss> call [sx] [sy] [depth] [report]`, `o<probe_hole>` the same |
| Web, slot | `o<probe_web> call [0 X / 1 Y] [width] [depth] [report]`, `o<probe_slot>` the same |
| Angle | `o<probe_angle> call [face] [step] [depth] [spacing] [points] [report]` |
| Calibrate | `o<probe_calibrate> call [pin] [depth] [touches]` |
| Runout | `o<probe_runout> call [pin] [angles] [depth] [touches]` |

Boss and hole size Y 0 means the same as X; a hole with size X 0 is probed
without a known size. Angle spacing is signed: its sign sets which way along
the face the points step. Runout pauses with `M0` at each angle, and the
pendant's Resume continues it.

### Status

The host frame comes from `linuxcnc.stat()`. Work position is
`actual_position - g5x_offset - tool_offset`, rotated by `-rotation_xy`, minus
`g92_offset`. This follows the AXIS GUI and is not stated in the LinuxCNC docs.
Program line count and line text come from reading the loaded file. Run time is
counted by the component while the program runs.

### Simulator

`host/sim/run.sh [port]` runs LinuxCNC 2.9 (Debian trixie packages) in a podman
container with the pendant's serial port passed in. It uses the stock `sim/axis`
millimetre config with `host/hal/znc-pendant.hal` added, a pass-through tool
change and `host/sim/headless.py` in place of the GUI, which turns the machine
on and leaves it unhomed, and reads the error channel through
`host/axis/znc_axisrc.py` as Axis would. Like the PrintNC, M6 is remapped
(`host/sim/znc_toolchange.ngc`): `M0`, then the built-in tool change, so Load
probe pauses (with the prompt `Load tool 99`) until Resume. T99 (2 mm stylus) is added to the tool table.

With `ZNC_CONFIG=<machine config folder>` the folder is mounted read-only and
its `subroutines` join `SUBROUTINE_PATH`, with its `[PROBE]` section,
`FEATURES = 30` and its `on_abort` handler, so the Probe page runs the real
routines. `host/sim/probe.hal` then simulates the probe: it reads as touching
while the tip (the joint position) is inside a 100 x 60 mm block, machine
X 20 to 120, Y 20 to 80, top at Z -20, enlarged by the stylus radius. It uses
`wcomp` and `logic`, because the sim config already loads `and2`.

Tested with an emulated pendant and the PrintNC routines: Zero on every corner
set X0 Y0 on the block's edges (20 or 120, 20 or 80), every face set its
own axis, the top set Z0 at -20, and Measure left G54 unchanged. Messages: the
prompt was `Load tool 99` and cleared on Resume, a corner probe started 37 mm
too high reached the pendant as the error `probe: no contact within
[PROBE]MAX_SEEK`, Measure on the top as `probe_z: surface at Z-20.000`, an
`(abort, ...)` from an MDI outside the pendant as an error, and a `(DEBUG, ...)`
from outside the pendant not at all. LinuxCNC runs as root in the container
(your user on the host under rootless podman) with `RTAPI_UID` set, because
setuid `rtapi_app` cannot run as a normal user there.

Tested with the real pendant: per-axis jogging, zero axis, go X0 Y0 and the
return to manual mode, and the watchdog tripping when the component was frozen
for 0.3, 5 and 30 s, staying tripped after it resumed, and re-arming on machine
off and on.

Tested with an emulated pendant on a pseudo-terminal against the same container,
the machine on but not homed: MDI rejected before homing, home all reporting
HOMING then homed and in teleop, an `M0` (as Load probe) holding HOLD for 2 s
with the request pending, resume, and resume rejected when not paused.
Fifteen 1 mm detents 80 ms apart moved 13.65 mm at 0.8-21.4 mm/s without the
filter (`gain` 1) and 15.000 mm at 8.0-16.2 mm/s with it.

### Tests

`host/tests` run without LinuxCNC (`pip install -r scripts/requirements-host.txt`,
then `python -m pytest` in `host/`): framing, corruption and resync, count
wrap, dropped frames, link loss, request deduplication and dead-man rejection,
skipped sends, and a loopback through a pseudo-terminal.

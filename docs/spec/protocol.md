# Protocol

Status: designed, not yet built. The firmware still uses the simulated host in
`src/host_sim.c`. Agreed points are decisions 26 to 29 in
[decisions.md](../decisions.md); field layouts, periods and rates below are
implementation choices.

## Link

- UART0 through the CH340 USB-serial chip. The host sees `/dev/ttyUSB*` (Linux
  `ch341` driver).
- 921600 baud, 8N1, no flow control.
- The CH340 has bulk USB endpoints only; there is no isochronous option.
  Real-time behaviour comes from the protocol instead (below).
- The board's DTR/RTS lines drive the ESP32 reset and boot pins. The host must
  open the port with DTR and RTS deasserted, or opening it resets the pendant.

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

Each frame is `COBS(payload || CRC-16)` followed by a `0x00` delimiter. Bytes
that do not decode to a frame with a valid CRC and a known type and length are
discarded. This also skips the ESP32 boot ROM output after a reset.

The pendant sends nothing but frames on UART0. Console and log output go to
UART0 only in a debug build.

## Pendant to host

Every 10 ms, from the comms thread. Little-endian.

| Field | Type | Meaning |
|-------|------|---------|
| type | u8 | Frame type |
| seq | u8 | Rolling frame counter |
| flags | u8 | Dead-man held; Jog page shown |
| axis | u8 | Selected axis |
| step | u8 | Selected step index |
| jog_count | s32 | Running total of MPG detents, wrapping |
| action_id | u16 | Id of the latest one-off request; 0 for none |
| action | u8 | Request type (zero axis, zero all, go X0 Y0, safe Z, load probe, probe) |
| arg | u8 | Request argument (axis, or probe target and mode) |

The pendant writes the frame straight into the UART hardware FIFO (128 bytes)
when there is room, and skips the period otherwise. There is no software
transmit buffer.

### One-off requests

Everything except the action fields is plain state (dead-man, page, axis, step,
`jog_count`) and is never acknowledged. Only one-off requests are: zero axis,
zero all, go X0 Y0, safe Z, load probe and probe.

A button press sets a new `action_id` with its `action` and `arg`. The pendant
repeats them in every frame until the host acknowledges that id; a newer press
replaces an unacknowledged one. The host acts on each id once, and only when
the dead-man flag is set in the same frame.

## Host to pendant

Every 20 ms. Real-time fields:

| Field | Type | Meaning |
|-------|------|---------|
| type | u8 | Frame type |
| seq | u8 | Rolling frame counter |
| state | u8 | Machine state (idle, jog, running, paused, MDI, probing, alarm, offline) |
| pos | 3 x s32 | X, Y, Z position in µm |
| action_ack | u16 | Last `action_id` acted on |
| action_result | u8 | Result of that request |
| line | u32 | Current program line |
| lines | u32 | Program line count |
| feed_override | u8 | Percent |
| spindle_override | u8 | Percent |
| spindle_rpm | u16 | Spindle speed |
| feed | u16 | Feed rate, mm/min |
| tool | u16 | Tool number |
| run_time | u32 | Elapsed program time, s |
| page | u8 | Index of the slow page below |
| page_data | 32 x u8 | Slow page contents |

### Slow pages

Longer, rarely changing data rotates through `page_data`, one page per frame,
so the frame size stays fixed: program file name, current line text, active
work offset. A full refresh takes a few frames.

## LinuxCNC side

A Python userspace HAL component started by `loadusr`:

- Drives `axis.L.jog-counts` from `jog_count`, `axis.L.jog-scale` from `step`,
  and `axis.L.jog-enable` for the selected axis from the dead-man flag, with
  `axis.L.jog-vel-mode` true so the axis stops when the wheel stops.
- Clears `jog-enable` when the link is lost.
- Runs one-off requests as `halui` MDI commands defined in the INI file.
- Fills the host frame from LinuxCNC status.

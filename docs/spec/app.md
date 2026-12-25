# Application

`app/` is the pendant firmware. The UI is described in [ui.md](ui.md).

## Threads

| Context | Thread | Priority | Does |
|---------|--------|----------|------|
| Encoder | Zephyr input thread | 2 | Dead-man and MPG callbacks: atomic flag and detent counter. Touch filter. High enough priority that no detent is missed. |
| Comms | `comms` (`src/comms`) | 5 | Every 10 ms: reads `controls_chan` and `request_chan`, builds the pendant frame, sends it, and publishes the newest host state on `machine_chan`. The only code that talks to the machine. |
| UI | `main` (`src/ui`) | 14 (lowest) | Every 5 ms: takes the detents and dead-man from the encoder context and publishes them with the touch selections on `controls_chan`, publishes button presses on `request_chan`, and redraws when `machine_chan` or `power_chan` change. |

Lower numbers are higher priority. The encoder only runs when an input
changes, and comms does a short, fixed amount of work every 10 ms, so the UI
gets the rest of the CPU even at the lowest priority. Detents are never lost:
they wait in the encoder's counter until the UI thread takes them. Because the
UI thread publishes them, a slow redraw delays a jog by up to one UI loop.

## Structure

`src/` has one folder per concern. `main.c` starts input, the UI and comms, and
then runs the UI loop. `fw_id.c` holds the version block
([image.md](image.md)).

| Folder | Role |
|--------|------|
| `bus/` | zbus channels and their message types, plus shared types (axes, machine states, actions, step sizes). Knows nothing about who publishes or observes. |
| `input/` | Dead-man, MPG and touch input (`input.c`); raw XPT2046 sampler (`touch_raw.c`). |
| `comms/` | Comms thread (`comms.c`), framing (`wire.c`; layouts are generated from the [protocol](protocol.md) definition), link UART (`link_uart.c`) and the simulated host (`host_sim.c`). |
| `ui/` | UI loop and page switching (`ui.c`), top bar with messages, strip (file name or mini DRO), theme, widgets and text formatting. |
| `ui/pages/` | Jog, Probe, Zero and Setup pages. |
| `ui/symbols/` | One file per drawn symbol: battery, axis stripe, probe key arrows, the 3D probe view, and the line, arrow and dot helpers they draw with. |
| `ui/fonts/` | Font sources and licence, `fonts.cmake`, and one header per generated font. |

### Channels

| Channel | Message | Published by | Read by |
|---------|---------|--------------|---------|
| `controls_chan` | dead-man, Jog page shown, axis, step, running detent count | UI | comms, every period |
| `request_chan` | id, action and its axis, target and mode | UI, on a button press | comms, every period |
| `machine_chan` | link up, a host with another protocol version, machine state, positions, request ack and result, program details | comms | UI (listener) |
| `power_chan` | battery percentage, or none | nothing yet; the screenshot run | UI (listener) |

Each channel holds only its latest message, like the protocol frames: comms
reads `controls_chan` and `request_chan` when it builds a frame rather than
queueing changes. The UI's listener only sets a flag; the UI thread reads the
channels on its next loop.

### State machines

Zephyr SMF runs every state machine:

| Machine | States | File |
|---------|--------|------|
| Link | down, up (up while a host frame arrived in the last 100 ms) | `comms/comms.c` |
| Page | Jog, Probe, Zero, Setup | `ui/ui.c` |
| Top bar | state, message | `ui/top_bar.c` |
| Sleep | awake, asleep, waking (until the button is released) | `ui/sleep.c` |
| Simulated host | idle, busy | `comms/host_sim.c` |

## Commands and the dead-man

A button press calls `ui_send()`, which refuses it with `HOLD BUTTON` in the
top bar if the dead-man is released, and otherwise publishes it on
`request_chan` with a new id. A newer press replaces it. Comms puts the latest
request in every frame until the host acknowledges its id. The host acts on it
only if the dead-man flag is set in the same frame. Hold and Stop use
`ui_send_any()`, which skips the dead-man check. A `rejected`, `busy` or `failed`
result for the UI's latest request shows in the top bar.

While the link is down `ui_send()` drops every press without a message, and the
wheel shows no `HOLD BUTTON`. When the link goes down, comms also drops the
request it was sending, so nothing pressed before or during an outage runs when
the link comes back.

Jogging is state, not a command: the frame carries the running detent count,
the selected axis and step, the dead-man and whether the Jog page is shown.

## Link

`APP_LINK_UART` (default on when the devicetree has a `znc-link-uart` chosen
node) runs the [protocol](protocol.md) on that UART. The CYD overlay chooses
`uart0` at 921600 baud, and `boards/cyd_procpu.conf` turns off logging, printk,
the boot banner and the UART console so the port carries only frames. Without
it, comms exchanges state with `host_sim.c` in-process.

When the link goes down, comms publishes the machine state as OFFLINE, which the
top bar shows. While it is down and a host with another protocol version is
talking, comms publishes that too (`mismatch`, `host_protocol`), and the UI shows
the `UPDATE NEEDED` panel.

## Input

Pendant wiring is in the app overlay `boards/cyd_procpu.overlay`, not the board:

- Alias `deadman` points at the BOOT button (GPIO0, `gpio-keys`). Pressed means
  held.
- Alias `mpg` is a `gpio-qdec` on GPIO 22 and 27 with pull-ups, 4 steps per
  detent, reporting `INPUT_REL_WHEEL`. It samples every 200 µs while moving (2 ms dropped
  steps at about 100 detents/s) and waits on pin interrupts when idle.

The input queue holds 64 events. MPG detents are added to an atomic counter
only while the dead-man is held; detents while it is released are discarded and
only flag the jog as blocked, which the UI shows as `HOLD BUTTON` on the Jog
page.
Each UI loop takes the whole count and, if the Jog page is shown, adds it to
the running count on `controls_chan`.

While asleep `input_mute()` drops wheel and touch input and reports the dead-man as
released. `CONFIG_APP_SLEEP_S` sets the time, 300 s.

Touch does not use Zephyr's LVGL pointer glue
(`CONFIG_LV_Z_POINTER_FROM_CHOSEN_TOUCH=n`). `input/input.c` takes the XPT2046 input
events, keeps a median of the last 5 samples of a press, and feeds an LVGL
pointer device. This removes most of the settling error at the start of a tap.

## Memory

RAM is sized with headroom rather than tightly: main (UI) stack 16 KB; comms,
input, system workqueue and log thread 4 KB each; LVGL heap 64 KB, LVGL draw buffer
25 % of the screen. `CONFIG_STACK_SENTINEL` is on. The CYD build uses about
118 KB of the 192 KB DRAM segment.

## Build options

| Option | Use |
|--------|-----|
| `CONFIG_APP_LINK_UART` | Protocol on the link UART; off means simulated host. |
| `CONFIG_APP_TOUCH_RAW` | Raw touch sampler (`touch-raw.conf`). Replaces the XPT2046 driver. |
| `CONFIG_APP_SCREENSHOTS` | native_sim screenshot run (on by default in `boards/native_sim_native_64.conf`). |

## Debug build

`debug.conf` and `debug.overlay` turn the link off, use the simulated host, and
put logging back on UART0 at 115200 baud:

```sh
west build -b cyd/esp32/procpu znc-pendant/app -- -DEXTRA_CONF_FILE=debug.conf -DEXTRA_DTC_OVERLAY_FILE=debug.overlay
```

## Raw touch mode

`touch-raw.conf` sets `CONFIG_APP_TOUCH_RAW=y` and disables the XPT2046 input
driver. `src/input/touch_raw.c` then polls the controller every 10 ms and, while
PENIRQ is asserted, prints:

```
raw press
raw <ms> x <x> y <y> z1 <z1> z2 <z2> z <z1 + 4096 - z2>
raw release
```

Each read is one 9-byte transfer using 16 clocks per conversion, with commands
interleaved with results (Z1, Z2, X, Y). The final command powers the ADC down,
which re-enables PENIRQ.

```sh
west build -b cyd/esp32/procpu znc-pendant/app -- -DEXTRA_CONF_FILE=touch-raw.conf
```

## Screenshots

The `native_sim/native/64` build uses a `zephyr,dummy-dc` 240x320 display with
32-bit colour, and no SDL display or touch. `ui/screenshots.c` steps through fixed
states, takes `lv_snapshot_take()` of each screen as RGB888 and prints it as
base64 between `SHOT-BEGIN <name> <w> <h>` and `SHOT-END <name>`, then exits.
`scripts/screenshots.py` runs the executable and writes PNGs at 2x.

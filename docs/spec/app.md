# Application

`app/` is the pendant firmware. The UI is described in [ui.md](ui.md).

## Threads

| Context | Thread | Priority | Does |
|---------|--------|----------|------|
| Encoder | Zephyr input thread | 2 | Dead-man and MPG callbacks: atomic flag and detent counter. Touch filter. |
| Comms | `comms` (`src/comms.c`) | 5 | Every 10 ms: reads the dead-man, adds detents to the running jog count, builds the pendant frame from live state, sends it and applies the newest host frame. The only code that talks to the machine. |
| UI | `main` | 14 (lowest) | Snapshots the model, redraws with LVGL, queues commands. Never sends. |

Lower numbers are higher priority. The encoder only runs when an input
changes, and comms does a short, fixed amount of work every 10 ms, so the UI
gets the rest of the CPU even at the lowest priority. A slow redraw delays the
screen, never a jog.

## Structure

| File | Role |
|------|------|
| `src/main.c` | Starts the display and backlight, then runs the UI loop every 5 ms: `ui_update()`, `lv_timer_handler()`. |
| `src/model.c`, `model.h` | Shared pendant state behind a spinlock: machine state, positions (integer µm), selected axis and step, whether jogging is enabled (Jog page shown), dead-man, link, battery. The UI redraws from a snapshot when the version counter changes. |
| `src/comms.c`, `comms.h` | Comms thread. |
| `src/wire.c`, `wire.h` | Frame format ([protocol](protocol.md)). |
| `src/link_uart.c` | Interrupt-driven link UART: one transmit slot, receive ring buffer. |
| `src/host_sim.c` | Simulated host: the host side of the same exchange, used on native_sim and in the debug build. |
| `src/input.c` | Dead-man, MPG and touch input. |
| `src/ui*.c` | LVGL screens. |
| `src/screenshots.c` | native_sim only: renders each screen to the console. |
| `src/touch_raw.c` | Raw XPT2046 sampler for calibration. |

## Commands and the dead-man

The UI never sends. A button press calls `ui_send()`, which refuses it with a
"Hold dead-man to send" toast if the dead-man is released, and otherwise
latches it as the model's single pending request with a new id. A newer press
replaces it. Comms puts the pending request in every frame until the host
acknowledges its id. The host acts on it only if the dead-man flag is set in
the same frame. A `rejected` or `failed` result shows as a toast.

Jogging is state, not a command: the frame carries the running detent count,
the selected axis and step, the dead-man and whether the Jog page is shown.

## Link

`APP_LINK_UART` (default on when the devicetree has a `znc-link-uart` chosen
node) runs the [protocol](protocol.md) on that UART. The CYD overlay chooses
`uart0` at 921600 baud, and `boards/cyd_procpu.conf` turns off logging, printk,
the boot banner and the UART console so the port carries only frames. Without
it, comms exchanges state with `host_sim.c` in-process.

The link is up while a valid host frame has arrived in the last 100 ms;
otherwise the state shows OFFLINE. Signal bars come from the share of expected
host frames received in each 500 ms window.

## Input

Pendant wiring is in the app overlay `boards/cyd_procpu.overlay`, not the board:

- Alias `deadman` points at the BOOT button (GPIO0, `gpio-keys`). Pressed means
  held.
- Alias `mpg` is a `gpio-qdec` on GPIO 22 and 27 with pull-ups, 4 steps per
  detent, reporting `INPUT_REL_WHEEL`. It samples every 200 µs while moving (2 ms dropped
  steps at about 100 detents/s) and waits on pin interrupts when idle.

The input queue holds 64 events. MPG detents are added to an atomic counter
only while the dead-man is held; detents while it is released are discarded and
only flag the jog as blocked, which the UI shows as a toast on the Jog page.
Each comms pass takes the whole count and, if the Jog page is shown, sends it
as one jog of `detents x step`.

Touch does not use Zephyr's LVGL pointer glue
(`CONFIG_LV_Z_POINTER_FROM_CHOSEN_TOUCH=n`). `input.c` takes the XPT2046 input
events, keeps a median of the last 5 samples of a press, and feeds an LVGL
pointer device. This removes most of the settling error at the start of a tap.

## Memory

RAM is sized with headroom rather than tightly: main (UI) stack 16 KB; comms,
input, system workqueue and log thread 4 KB each; LVGL heap 64 KB, LVGL draw buffer
25 % of the screen. `CONFIG_STACK_SENTINEL` is on. This uses about 152 KB of
the 196 KB DRAM segment.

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
driver. `src/touch_raw.c` then polls the controller every 10 ms and, while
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
32-bit colour, and no SDL display or touch. `screenshots.c` steps through fixed
states, takes `lv_snapshot_take()` of each screen as RGB888 and prints it as
base64 between `SHOT-BEGIN <name> <w> <h>` and `SHOT-END <name>`, then exits.
`scripts/screenshots.py` runs the executable and writes PNGs at 2x.

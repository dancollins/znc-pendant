# Application

`app/` is the pendant firmware. The UI is described in [ui.md](ui.md).

## Threads

| Context | Thread | Priority | Does |
|---------|--------|----------|------|
| Encoder | Zephyr input thread | 2 | Dead-man and MPG callbacks: atomic flag and detent counter. Touch filter. |
| Comms | `comms` (`src/comms.c`) | 5 | Every 10 ms: reads the dead-man, turns detents into a jog, sends queued UI commands, runs the host link. The only code that sends to the machine. |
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
| `src/comms.c`, `comms.h` | Comms thread and command queue. |
| `src/host_sim.c` | Simulated LinuxCNC host, run by the comms thread. Stands in for the USB link until the protocol exists. |
| `src/input.c` | Dead-man, MPG and touch input. |
| `src/ui*.c` | LVGL screens. |
| `src/screenshots.c` | native_sim only: renders each screen to the console. |
| `src/touch_raw.c` | Raw XPT2046 sampler for calibration. |

## Commands and the dead-man

Every machine command is a `struct cmd`. The UI queues it with
`comms_submit()`, which refuses it (and the UI shows a "Hold dead-man" toast)
if the dead-man is released. The comms thread checks the dead-man again
immediately before sending and drops the command if it has been released since.
This applies to every command type, stop included. Menu navigation, axis and
step selection, and probe target selection are local and always work.

Command types: jog (axis, signed distance), zero axis, zero all, go to X0 Y0,
safe Z, load probe (`M6 T99`), and probe (target, measure or zero).

The simulated host logs each command, applies jogs and zeroing to the
positions, and shows JOG, RUN or PROBE state briefly before returning to IDLE.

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
| `CONFIG_APP_TOUCH_RAW` | Raw touch sampler (`touch-raw.conf`). Replaces the XPT2046 driver. |
| `CONFIG_APP_SCREENSHOTS` | native_sim screenshot run (on by default in `boards/native_sim_native_64.conf`). |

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

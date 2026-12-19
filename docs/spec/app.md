# Application

`app/` is a bring-up application.

## Behaviour

1. Draws an orientation and colour pattern: red, green and blue bands from the
   top, black below, and a white 40x40 square in the top-left corner.
2. Turns on the backlight.
3. After 2 s, clears to black and draws five white crosshair targets at
   (20, 20), (220, 20), (20, 300), (220, 300) and (120, 160), logging each.
4. Logs touch events as `touch down at x,y` / `touch up at x,y`.

Pixel data is written in the byte order the display reports in
`current_pixel_format` (`RGB_565X` is big-endian).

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

Build it with:

```sh
west build -b cyd/esp32/procpu znc-pendant/app -- -DEXTRA_CONF_FILE=touch-raw.conf
```

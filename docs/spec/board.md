# Board: `cyd`

Out-of-tree board for the Sunton ESP32-2432S028R "Cheap Yellow Display",
resistive touch with an ILI9341 panel. Build target `cyd/esp32/procpu`. Only
the PROCPU core is defined.

Pinout was taken from FluidDial's `Hardware2432.cpp` and confirmed on
hardware for the display and touch.

## Pinout

| Function | Pins | Notes |
|----------|------|-------|
| TFT ILI9341 (HSPI, `spi2`) | SCLK 14, MOSI 13, MISO 12, CS 15, DC 2 | RST is tied to EN |
| Backlight | GPIO 21 | `gpio-leds`, alias `backlight`, active high |
| Touch XPT2046 (VSPI, `spi3`) | SCLK 25, MOSI 32, MISO 39, CS 33, IRQ 36 | VSPI routed through the GPIO matrix |
| RGB LED | R 4, G 16, B 17 | active low, aliases `led0`..`led2` |
| BOOT button | GPIO 0 | `gpio-keys`, alias `sw0` |
| LDR | GPIO 34 (ADC1 ch6) | not configured |
| Speaker amp | GPIO 26 (DAC2) | not configured |
| micro-SD (VSPI) | SCLK 18, MOSI 23, MISO 19, CS 5 | unused (decision 11): VSPI is used for touch |
| P3 header | GPIO 35 (input only), 22, 21 | 21 is shared with the backlight |
| CN1 header | GPIO 22, 27 | |

GPIO 6-11 are reserved for the SPI flash. The module has 4 MiB flash and no
PSRAM. Flash uses `partitions_0x1000_default_4M.dtsi`.

## Display

ILI9341 behind `zephyr,mipi-dbi-spi`, chosen as `zephyr,display`.

| Setting | Value | Reason |
|---------|-------|--------|
| `use-iomux`, `half-duplex` on `spi2` | set | The ESP32 SPI driver rejects 40 MHz in full-duplex mode. Pins 12-15 are the native HSPI IOMUX pins, and the display is write-only. |
| `write-only` | set | Display reads are not used. |
| `mipi-max-frequency` | 40 MHz | |
| `width` / `height` | 240 / 320 | The driver expects native portrait dimensions and swaps them itself for 90/270 rotation. |
| `rotation` | 0 | Portrait, as agreed in decisions.md. |
| `pixel-format` | `PANEL_PIXEL_FORMAT_RGB_565X` | The driver sends the frame buffer as-is. `RGB_565` is CPU-endian (little-endian) and arrives byte-swapped; the panel wants big-endian. |
| `red-blue-swap` | set | The driver sets MADCTL BGR by default; this panel is RGB. |

With `RGB_565` and no `red-blue-swap`, red shows correctly but green and blue
appear swapped, because both faults combine. A read of register `0xDA`
returned 0, which identifies an ILI9341 (ST7789 variants return non-zero).

## Touch

XPT2046 on `spi3` at 2 MHz, chosen as `zephyr,touch`, reporting 240x320
screen coordinates with `inverted-y`.

Calibration, from raw samples on one unit (stylus and finger, five targets):

| Property | Value |
|----------|-------|
| `min-x` / `max-x` | 270 / 3817 |
| `min-y` / `max-y` | 152 / 3746 |
| `screen-width` / `screen-height` | 240 / 320 (required by `inverted-y`) |

The fit is within a few pixels of every target when the touch has settled.

### Pressure threshold

The driver's pressure value is `z = z1 + 4096 - z2`. It varies strongly with
position: the top-left corner reads lowest (stylus median about 940, finger
about 2100). The driver samples on the PENIRQ edge and gives up if that first
sample is below the threshold, so at 400 the top-left corner often failed to
register. `z-threshold` is 200 and `reads` is 5.

### Settling error

Raw samples are unstable for roughly the first 100 ms of a press and the last
few samples before release, and these outliers do not have low `z`. A
threshold cannot remove them. The driver samples sparsely from the start of a
press, so short taps can report 20-30 px off. Filtering (discard the first
tens of milliseconds, report a median) has to happen above the driver.

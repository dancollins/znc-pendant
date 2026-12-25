# Workspace

## Layout

```
west-pendant/
├── .venv/            Python environment (west, Zephyr and lint requirements)
├── znc-pendant/      this repository, the west manifest repository
├── zephyr/           Zephyr v4.5.1
└── modules/
    ├── hal/espressif
    └── lib/gui/lvgl
```

## Manifest

`west.yml` imports Zephyr at `v4.5.1` with a `name-allowlist`:

| Module | Why |
|--------|-----|
| `hal_espressif` | ESP32 SoC support. Its Wi-Fi/Bluetooth binary blobs are fetched with `west blobs fetch hal_espressif`. |
| `lvgl` | GUI library for the display (decision 9). Not used yet. |

`zephyr/module.yml` registers this repository as a Zephyr module with
`board_root: .`, so the out-of-tree board in `boards/` is found.

## Boot

ESP32 boards in Zephyr default to MCUboot under sysbuild. The `cyd` board
sets `BOOTLOADER_NONE` in `Kconfig.sysbuild` (decision 10), so the build uses
ESP "simple boot": a single image flashed at `0x1000`, with no second-stage bootloader
and no OTA slots. This avoids importing MCUboot.

## Toolchain

Zephyr SDK 1.0.1 (`xtensa-espressif_esp32_zephyr-elf`). Python packages come
from `west packages pip --install`, which includes `esptool` from
`hal_espressif`.

## Generated files

Every build regenerates two headers in `build/generated/`, rewriting them only
when they change: `git_version.h` (the short git hash) and `protocol_def.h`, from
`protocol/protocol.toml` by `scripts/gen_protocol.py`. A build with an
uncommitted `protocol.toml` works but prints a warning: its protocol version is
unknown, so it will not connect to any host (see [protocol.md](protocol.md)).

After linking, `scripts/image.py` checks the version block and writes
`build/zephyr/znc-pendant.bin` (see [image.md](image.md)).

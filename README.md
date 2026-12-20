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

Fonts are generated at build time from `app/src/ui/fonts` with Pillow.

The normal build uses the USB serial port for the LinuxCNC link only, so
there is no console. For logs and the simulated host, build with
`-- -DEXTRA_CONF_FILE=debug.conf -DEXTRA_DTC_OVERLAY_FILE=debug.overlay`.

## LinuxCNC component

```sh
pip install -r znc-pendant/scripts/requirements-host.txt
znc-pendant/host/bin/znc-pendant --backend sim --port /dev/ttyUSB0 -v
(cd znc-pendant/host && python -m pytest)
```

`--backend sim` runs against a simulated machine without LinuxCNC. On a
LinuxCNC machine, add `host/hal/znc-pendant.hal` to the config's HAL files.

To run the pendant against a real LinuxCNC simulator in podman:

```sh
znc-pendant/host/sim/run.sh /dev/ttyUSB0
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
- [docs/spec/](docs/spec/README.md): how it works

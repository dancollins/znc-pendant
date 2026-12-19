# Decisions

Decisions the project owner has explicitly agreed to. Anything not listed here
is an implementation choice described in [the spec](spec/) and can change
without discussion.

| #  | Decision | Agreed |
|----|----------|--------|
| 1  | Firmware is built on the latest Zephyr release (v4.5.1 at bootstrap). | 2026-12-20 |
| 2  | West workspace is `west-pendant`, T2 topology, with `west.yml` in this repository (`znc-pendant`). | 2026-12-20 |
| 3  | Imports from the Zephyr manifest are kept to a minimum. | 2026-12-20 |
| 4  | Target hardware is the ESP32 "Cheap Yellow Display" (CYD). | 2026-12-20 |
| 5  | The display is used in portrait, in the orientation confirmed on hardware with the test pattern (devicetree `rotation = <0>`). | 2026-12-20 |
| 6  | C formatting uses the project's own `.clang-format` (Google-based, 4-space indent, Mozilla braces), not upstream Zephyr's. | 2026-12-20 |
| 7  | Lint bans comments in source files, using an AST-based tool (ast-grep / tree-sitter) where one exists. | 2026-12-20 |
| 8  | All documentation lives in Markdown: this file for agreed decisions, and spec files describing how the system works. | 2026-12-20 |
| 9  | LVGL is imported from the Zephyr manifest for the GUI. | 2026-12-20 |
| 10 | No MCUboot: the board boots with ESP "simple boot" (`BOOTLOADER_NONE`), a single image with no OTA slots. | 2026-12-20 |
| 11 | The micro-SD slot is unused; its VSPI controller drives the touch controller. | 2026-12-20 |
| 12 | The project is licensed Apache-2.0, via the `LICENSE` file. Source files carry no licence headers. | 2026-12-20 |
| 13 | Kconfig `help` text is not a comment and is kept in Kconfig files. | 2026-12-20 |

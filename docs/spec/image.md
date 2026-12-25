# Firmware image

The build writes two images to `build/zephyr/`:

| File | Use |
|------|-----|
| `zephyr.bin` | What `west flash` writes. |
| `znc-pendant.bin` | The one to distribute: `zephyr.bin`, padded with 0xFF to a multiple of 4 bytes, then the SHA-256 of everything before it (32 bytes). |

Both are flashed at 0x1000. The SHA-256 is past the end of the program, so
nothing reads it when booting. It finds damage; it is not a signature and does
not show who made the file.

## Version block

64 bytes at a fixed place, little-endian. Text is ASCII, zero-padded.

| Offset | Type | Contents |
|--------|------|----------|
| 0 | 8 x char | `ZNC-FWID` |
| 8 | u16 | Block format, 1 |
| 10 | u16 | [Protocol version](protocol.md), 0 if unknown |
| 12 | u32 | Flash offset of the image, 0x1000 |
| 16 | 16 x char | Git hash: 7 digits, with `+` for uncommitted changes, or `unknown` |
| 32 | 32 x char | Board, `cyd/esp32/procpu` |

The block's place in the file (0xF000) and this layout (format 1) are a contract
with the web UI, which reads them directly and refuses files it doesn't
recognise. Don't change either without changing linuxcnc-web first.

| Where | Address |
|-------|---------|
| In either file | 0xF000 |
| In flash | 0x10000 |
| In memory | 0x400D0000 |

The pendant's own git hash, on the Settings page and in the version frame, is
read from this block. The ESP32 can only read this memory 32 bits at a time, so
`fw_id.c` copies the block to RAM at start-up.

## How it stays there

The block is the first thing in `.text`, the flash code segment. It is not in
`.flash.rodata`: `esptool` writes the code first and the read-only data after it,
so the data moves in the file whenever the code grows past a 64 KB boundary.

Zephyr's linker script has no hook at the start of `.text`, so `fw_id.c` uses the
section name `.fini.literal`, which that script places first and nothing else in
the firmware uses. Three checks guard this, and each one stops the build:

- `fw_id.ld` asserts the memory address when linking.
- `fw_id.c` asserts the flash offset against the board's partition table.
- `scripts/image.py` checks that the block is at 0xF000 in `zephyr.bin` and is
  format 1, before it writes `znc-pendant.bin`.

The file offset assumes the parts loaded into RAM, which come first, stay under
about 60 KB. They are 45 KB now. If they outgrow it, `esptool` would put the block
64 KB later, so the last check stops the build and no `znc-pendant.bin` is
written.

from __future__ import annotations

import argparse
import hashlib
import os
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

MAGIC = b"ZNC-FWID"
FORMAT = 1
BLOCK = struct.Struct("<8sHHI16s32s")
BLOCK_OFFSET = 0xF000
FLASH_OFFSET = 0x1000
BOARD = "cyd/esp32/procpu"
ALIGN = 4
HASH_LEN = hashlib.sha256().digest_size


class ImageError(ValueError):
    pass


@dataclass
class Block:
    protocol: int
    flash_offset: int
    git: str
    board: str


def padded_text(raw: bytes, name: str) -> str:
    text, _, rest = raw.partition(b"\0")
    if not text or rest.strip(b"\0") or not text.isascii():
        raise ImageError(f"version block has a bad {name}")
    return text.decode("ascii")


def read_block(data: bytes) -> Block:
    if len(data) < BLOCK_OFFSET + BLOCK.size:
        raise ImageError("image is too short to hold the version block")
    magic, layout, protocol, offset, git, board = BLOCK.unpack_from(data, BLOCK_OFFSET)
    if magic != MAGIC:
        found = data.find(MAGIC)
        where = f"found at 0x{found:x}" if found >= 0 else "not in the image"
        raise ImageError(f"no version block at 0x{BLOCK_OFFSET:x} ({where})")
    if layout != FORMAT:
        raise ImageError(f"version block format {layout}, expected {FORMAT}")
    if offset != FLASH_OFFSET:
        raise ImageError(f"version block flash offset 0x{offset:x}, expected 0x{FLASH_OFFSET:x}")
    block = Block(protocol, offset, padded_text(git, "git version"), padded_text(board, "board"))
    if block.board != BOARD:
        raise ImageError(f"image is for {block.board}, expected {BOARD}")
    return block


def seal(data: bytes) -> bytes:
    read_block(data)
    body = data + b"\xff" * (-len(data) % ALIGN)
    return body + hashlib.sha256(body).digest()


def check(data: bytes) -> Block:
    if len(data) % ALIGN or len(data) <= HASH_LEN:
        raise ImageError("image has a bad length")
    if hashlib.sha256(data[:-HASH_LEN]).digest() != data[-HASH_LEN:]:
        raise ImageError("image is damaged: its SHA-256 does not match")
    return read_block(data[:-HASH_LEN])


def main() -> int:
    ap = argparse.ArgumentParser(description="Check zephyr.bin and add the SHA-256 trailer")
    ap.add_argument("source", type=Path)
    ap.add_argument("out", type=Path)
    a = ap.parse_args()
    a.out.unlink(missing_ok=True)
    try:
        image = seal(a.source.read_bytes())
        block = check(image)
    except (ImageError, OSError) as exc:
        print(f"error: {a.source}: {exc}", file=sys.stderr)
        return 1
    part = a.out.with_name(a.out.name + ".part")
    part.write_bytes(image)
    os.replace(part, a.out)
    print(f"{a.out.name}: git {block.git}, protocol {block.protocol or 'unknown'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

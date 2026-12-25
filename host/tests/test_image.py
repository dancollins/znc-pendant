import hashlib
import importlib.util
import struct
import subprocess
import sys
from pathlib import Path

import pytest

SCRIPT = Path(__file__).resolve().parents[2] / "scripts" / "image.py"

spec = importlib.util.spec_from_file_location("image", SCRIPT)
image = importlib.util.module_from_spec(spec)
sys.modules["image"] = image
spec.loader.exec_module(image)


def block(layout=1, protocol=5, offset=0x1000, git=b"49185c5", board=b"cyd/esp32/procpu"):
    return struct.pack("<8sHHI16s32s", b"ZNC-FWID", layout, protocol, offset, git, board)


def firmware(at=0xF000, tail=1001, **fields):
    return b"\xe9" + bytes(at - 1) + block(**fields) + b"\x55" * tail


def run(tmp_path, data):
    source, out = tmp_path / "zephyr.bin", tmp_path / "znc-pendant.bin"
    source.write_bytes(data)
    out.write_bytes(b"old")
    done = subprocess.run([sys.executable, SCRIPT, source, out], capture_output=True, text=True)
    assert source.read_bytes() == data
    return done, out


def test_contract_with_the_web_ui():
    sealed = image.seal(firmware())
    assert sealed[0xF000:0xF040] == (
        b"ZNC-FWID" + b"\x01\x00" + b"\x05\x00" + b"\x00\x10\x00\x00"
        + b"49185c5".ljust(16, b"\0") + b"cyd/esp32/procpu".ljust(32, b"\0")
    )
    assert image.check(sealed) == image.Block(5, 0x1000, "49185c5", "cyd/esp32/procpu")


@pytest.mark.parametrize("tail", [0, 1, 2, 3])
def test_trailer_is_padding_then_sha256(tail):
    data = firmware(tail=tail)
    sealed = image.seal(data)
    body = data + b"\xff" * (-len(data) % 4)
    assert sealed == body + hashlib.sha256(body).digest()
    assert len(sealed) % 4 == 0


@pytest.mark.parametrize("at", [0, 100, 0xF000, 0xF00A, -33, -1])
def test_any_damaged_byte_is_found(at):
    sealed = bytearray(image.seal(firmware()))
    sealed[at] ^= 1
    with pytest.raises(image.ImageError, match="damaged"):
        image.check(bytes(sealed))


@pytest.mark.parametrize("keep", [0, 10, 32, 0xF000, 0xF040, -32, -4, -1])
def test_truncated_file_is_refused(keep):
    with pytest.raises(image.ImageError):
        image.check(image.seal(firmware())[:keep])


@pytest.mark.parametrize(
    "data,message",
    [
        (bytes(0x20000), "not in the image"),
        (firmware(at=0x1F000), "found at 0x1f000"),
        (firmware(at=0xF004), "found at 0xf004"),
        (firmware(layout=2), "format 2"),
        (firmware(offset=0x10000), "flash offset"),
        (firmware(board=b"other"), "for other"),
        (firmware(git=b""), "git version"),
        (bytes(100), "too short"),
    ],
)
def test_build_step_fails_and_leaves_no_file(tmp_path, data, message):
    done, out = run(tmp_path, data)
    assert done.returncode != 0
    assert message in done.stderr
    assert not out.exists()


def test_build_step_writes_the_sealed_file(tmp_path):
    done, out = run(tmp_path, firmware())
    assert done.returncode == 0
    assert out.read_bytes() == image.seal(firmware())

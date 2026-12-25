import shutil
import subprocess
import sys
from pathlib import Path

import pytest

from znc_pendant_host.protocol import (
    HEADER,
    PAGES,
    TYPES,
    Action,
    HostFrame,
    Page,
    PendantFrame,
    ProbeTarget,
    Result,
    SpindleDir,
    State,
    StreamDecoder,
    VersionFrame,
    frame,
)

from .fakes import PROTOCOL

ROOT = Path(__file__).resolve().parents[2]
C = Path(__file__).resolve().parent / "c"

pytestmark = pytest.mark.skipif(shutil.which("gcc") is None, reason="needs gcc")


def build(folder, protocol):
    header = folder / "protocol_def.h"
    gen = ROOT / "scripts" / "gen_protocol.py"
    subprocess.run([sys.executable, gen, header, "--protocol", str(protocol)], check=True)
    exe = folder / "wire_check"
    subprocess.run(
        [
            "gcc", "-Wall", "-Wextra", "-Werror",
            f"-I{folder}", f"-I{C}", f"-I{ROOT / 'app' / 'src' / 'comms'}",
            C / "wire_check.c", ROOT / "app" / "src" / "comms" / "wire.c", "-o", exe,
        ],
        check=True,
    )
    return exe


def check(exe, data=b""):
    return subprocess.run(
        [exe], input=data, capture_output=True, check=True
    ).stdout.decode().splitlines()


@pytest.fixture(scope="module")
def exe(tmp_path_factory):
    return build(tmp_path_factory.mktemp("wire"), PROTOCOL)


HOST = HostFrame(
    seq=200, state=State.RUN, pos_um=[123456, -20500, -2_000_000_000], action_ack=40009,
    action_result=Result.FAILED, line=70000, lines=1_200_000, feed_override=120,
    spindle_override=95, spindle_rpm=18000, feed=800, tool=99, run_time=360000, limits=0x21,
    homed=True, at_safe_z=True, spindle_wait=True, spindle_dir=SpindleDir.CCW, page=Page.PROBE,
    page_data=PAGES["probe"].pack(
        along_cmm=500, depth_cmm=300, step_out_cmm=200, max_seek_cmm=65535, cal_touches=3,
        rotation_mdeg=-1250,
    ).ljust(32, b"\x00"),
)


def test_host_reads_what_the_firmware_sends(exe):
    pendant, version = (bytes.fromhex(line) for line in check(exe)[:2])
    out = list(StreamDecoder(PROTOCOL).feed(pendant + version))
    assert out == [
        PendantFrame(
            seq=7, deadman=True, jog_page=False, axis=2, step=1, jog_count=-123456,
            action_id=513, action=Action.PROBE, arg=ProbeTarget.HOLE | 0x80, spindle_edit=True,
            spindle_rpm=18200, spindle_override=135, params=[50000, -80000, 3, 2_000_000_000],
        ),
        VersionFrame("49185c5+", PROTOCOL),
    ]


def test_firmware_reads_what_the_host_sends(exe):
    lines = check(exe, frame(HOST.pack(PROTOCOL)))[2:]
    assert lines == [
        "host 200 3 123456 -20500 -2000000000 40009 3 70000 1200000 120 95 18000 800 99 360000 "
        f"33 29 3 {HOST.page_data.hex()}",
        "probe 500 300 200 65535 3 -1250",
        HOST.page_data.hex(),
        "bad 0",
    ]


def test_firmware_refuses_other_protocols(exe):
    header = HEADER.pack(TYPES["host"], PROTOCOL + 1)
    stream = (
        frame(HOST.pack(PROTOCOL + 1))
        + frame(HOST.pack(0))
        + frame(header)
        + frame(header + bytes(range(1, 110)))
        + frame(header + bytes(range(1, 200)))
        + frame(b"\x21" + bytes(74))
        + frame(HEADER.pack(TYPES["host"], PROTOCOL) + b"\x01")
    )
    other = f"other {PROTOCOL + 1}"
    assert check(exe, stream)[2:] == [other, "other 0", other, other, "bad 3"]


def test_firmware_with_an_unknown_protocol_talks_to_nothing(tmp_path):
    exe = build(tmp_path, 0)
    stream = frame(HOST.pack(0)) + frame(HOST.pack(1))
    assert check(exe, stream)[2:] == ["other 0", "other 1", "bad 0"]

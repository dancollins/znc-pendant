import random

import pytest

from znc_pendant_host.protocol import (
    FRAMES,
    Action,
    HostFrame,
    OtherProtocol,
    PendantFrame,
    Result,
    SpindleDir,
    State,
    StreamDecoder,
    VersionFrame,
    cobs_decode,
    cobs_encode,
    crc16,
    frame,
    jog_delta,
    wrap_s32,
)

from .fakes import PROTOCOL


def test_crc16_ccitt_false_check_value():
    assert crc16(b"123456789") == 0x29B1


@pytest.mark.parametrize(
    "data",
    [b"", b"\x00", b"\x00\x00", b"\x11\x22\x00\x33", bytes(range(1, 255)), bytes(300)],
)
def test_cobs_round_trip(data):
    encoded = cobs_encode(data)
    assert 0 not in encoded
    assert cobs_decode(encoded) == data


def test_cobs_random_round_trip():
    rng = random.Random(1)
    for _ in range(500):
        data = bytes(rng.randrange(256) for _ in range(rng.randrange(120)))
        assert cobs_decode(cobs_encode(data)) == data


def test_frame_sizes():
    assert FRAMES["pendant"].size == 32
    assert FRAMES["host"].size == 74
    assert FRAMES["version"].size == 16


def test_pendant_round_trip():
    f = PendantFrame(
        seq=7, deadman=True, jog_page=True, axis=2, step=1,
        jog_count=-123456, action_id=513, action=Action.PROBE, arg=0x16,
        spindle_edit=True, spindle_rpm=18200, spindle_override=135,
        params=[50000, -80000, 3, 2_000_000_000],
    )
    (out,) = StreamDecoder(PROTOCOL).feed(frame(f.pack(PROTOCOL)))
    assert out == f


@pytest.mark.parametrize("version", ["49185c5", "49185c5+", "unknown", "0123456789abcdef"])
def test_version_round_trip(version):
    (out,) = StreamDecoder(PROTOCOL).feed(frame(VersionFrame(version, 3).pack()))
    assert out == VersionFrame(version, 3)


def test_host_round_trip():
    f = HostFrame(
        seq=200, state=State.RUN, pos_um=[123456, -20500, 5000],
        action_ack=9, action_result=Result.DONE, line=42, lines=1200,
        feed_override=120, spindle_override=95, spindle_rpm=18000, feed=800,
        tool=99, run_time=3600, page=1, page_data=b"G1 X10".ljust(32, b"\x00"),
        homed=True, spindle_dir=SpindleDir.CCW,
    )
    (out,) = StreamDecoder(PROTOCOL).feed(frame(f.pack(PROTOCOL)))
    assert out == f


def test_decoder_skips_garbage_and_resyncs():
    good = frame(PendantFrame(jog_count=5).pack(PROTOCOL))
    stream = b"ets Jul 29 2019 boot garbage\r\n\x00" + good[:5] + b"\x00" + good + good
    d = StreamDecoder(PROTOCOL)
    out = list(d.feed(stream))
    assert [f.jog_count for f in out] == [5, 5]
    assert d.bad == 2


def test_decoder_rejects_bad_crc():
    payload = PendantFrame(jog_count=5).pack(PROTOCOL)
    raw = bytearray(frame(payload))
    raw[2] ^= 0x01
    d = StreamDecoder(PROTOCOL)
    assert list(d.feed(bytes(raw))) == []
    assert d.bad >= 1


def test_decoder_handles_split_reads():
    data = frame(PendantFrame(jog_count=9).pack(PROTOCOL)) * 3
    d = StreamDecoder(PROTOCOL)
    out = []
    for i in range(len(data)):
        out += list(d.feed(data[i : i + 1]))
    assert [f.jog_count for f in out] == [9, 9, 9]


def test_jog_delta_wraps():
    assert jog_delta(wrap_s32(0x7FFFFFFF + 3), 0x7FFFFFFF) == 3
    assert jog_delta(-0x80000000, 0x7FFFFFFF) == 1
    assert jog_delta(10, 20) == -10

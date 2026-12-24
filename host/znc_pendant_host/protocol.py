from __future__ import annotations

import struct
from dataclasses import dataclass, field
from enum import IntEnum
from typing import Iterator, List, Optional, Union

BAUD = 921600
PENDANT_PERIOD_S = 0.010
HOST_PERIOD_S = 0.020
LINK_TIMEOUT_S = 0.100
PAGE_SIZE = 32
MAX_FRAME = 128

PENDANT_TYPE = 0x11
HOST_TYPE = 0x21

FLAG_DEADMAN = 0x01
FLAG_JOG_PAGE = 0x02
FLAG_SPINDLE_EDIT = 0x04

MACHINE_HOMED = 0x01
SPINDLE_CW_FLAG = 0x02
SPINDLE_CCW_FLAG = 0x04
AT_SAFE_Z_FLAG = 0x08

STEPS_MM = (0.01, 0.1, 1.0)
PARAM_COUNT = 4
PROBE_ZERO_FLAG = 0x80


class Action(IntEnum):
    NONE = 0
    ZERO_AXIS = 1
    ZERO_ALL = 2
    GOTO_XY0 = 3
    SAFE_Z = 4
    LOAD_PROBE = 5
    PROBE = 6
    HOME_ALL = 7
    RESUME = 8
    POWER_ON = 9
    POWER_OFF = 10
    SPINDLE = 11
    CLEAR_ROTATION = 12


class SpindleDir(IntEnum):
    OFF = 0
    CW = 1
    CCW = 2


class Result(IntEnum):
    PENDING = 0
    DONE = 1
    REJECTED = 2
    FAILED = 3


class State(IntEnum):
    OFFLINE = 0
    IDLE = 1
    JOG = 2
    RUN = 3
    HOLD = 4
    PROBE = 5
    ALARM = 6
    MDI = 7
    HOMING = 8
    ESTOP = 9
    OFF = 10


class Page(IntEnum):
    FILE = 0
    LINE_TEXT = 1
    WORK_OFFSET = 2
    PROBE = 3
    PROMPT = 4
    MESSAGE_0 = 5
    MESSAGE_1 = 6
    MESSAGE_2 = 7
    SPINDLE = 8


PAGE_COUNT = len(Page)
MESSAGE_HEADER = 2
MESSAGE_CHUNK = 30
MESSAGE_PARTS = 3
MESSAGE_MAX = MESSAGE_CHUNK * MESSAGE_PARTS


class MessageKind(IntEnum):
    INFO = 0
    ERROR = 1

PENDANT_FMT = struct.Struct("<BBBBBiHBBHH4i")
HOST_FMT = struct.Struct("<BBB3iHBIIHHHHHIBBB32s")


def crc16(data: bytes, crc: int = 0xFFFF) -> int:
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) if crc & 0x8000 else (crc << 1)
            crc &= 0xFFFF
    return crc


def cobs_encode(data: bytes) -> bytes:
    out = bytearray()
    block = bytearray()
    for byte in data:
        if byte == 0:
            out.append(len(block) + 1)
            out += block
            block.clear()
        else:
            block.append(byte)
            if len(block) == 254:
                out.append(255)
                out += block
                block.clear()
    out.append(len(block) + 1)
    out += block
    return bytes(out)


def cobs_decode(data: bytes) -> Optional[bytes]:
    out = bytearray()
    i = 0
    while i < len(data):
        code = data[i]
        end = i + code
        if code == 0 or end > len(data):
            return None
        out += data[i + 1 : end]
        i = end
        if code < 255 and i < len(data):
            out.append(0)
    return bytes(out)


def frame(payload: bytes) -> bytes:
    return cobs_encode(payload + struct.pack("<H", crc16(payload))) + b"\x00"


def wrap_s32(value: int) -> int:
    return (value + 0x80000000) % 0x100000000 - 0x80000000


@dataclass
class PendantFrame:
    seq: int = 0
    deadman: bool = False
    jog_page: bool = False
    axis: int = 0
    step: int = 1
    jog_count: int = 0
    action_id: int = 0
    action: Action = Action.NONE
    arg: int = 0
    spindle_edit: bool = False
    spindle_rpm: int = 0
    spindle_override: int = 100
    params: List[int] = field(default_factory=lambda: [0] * PARAM_COUNT)

    def pack(self) -> bytes:
        flags = (
            (FLAG_DEADMAN if self.deadman else 0)
            | (FLAG_JOG_PAGE if self.jog_page else 0)
            | (FLAG_SPINDLE_EDIT if self.spindle_edit else 0)
        )
        return PENDANT_FMT.pack(
            PENDANT_TYPE,
            self.seq & 0xFF,
            flags,
            self.axis,
            self.step,
            wrap_s32(self.jog_count),
            self.action_id & 0xFFFF,
            int(self.action),
            self.arg,
            clamp_u16(self.spindle_rpm),
            clamp_u16(self.spindle_override),
            *(wrap_s32(v) for v in self.params),
        )

    @classmethod
    def unpack(cls, payload: bytes) -> "PendantFrame":
        (
            _,
            seq,
            flags,
            axis,
            step,
            count,
            aid,
            action,
            arg,
            rpm,
            override,
            *params,
        ) = PENDANT_FMT.unpack(payload)
        return cls(
            seq=seq,
            deadman=bool(flags & FLAG_DEADMAN),
            jog_page=bool(flags & FLAG_JOG_PAGE),
            axis=axis,
            step=step,
            jog_count=count,
            action_id=aid,
            action=Action(action) if action in Action._value2member_map_ else Action.NONE,
            arg=arg,
            spindle_edit=bool(flags & FLAG_SPINDLE_EDIT),
            spindle_rpm=rpm,
            spindle_override=override,
            params=list(params),
        )


@dataclass
class HostFrame:
    seq: int = 0
    state: State = State.OFFLINE
    pos_um: List[int] = field(default_factory=lambda: [0, 0, 0])
    action_ack: int = 0
    action_result: Result = Result.PENDING
    line: int = 0
    lines: int = 0
    feed_override: int = 100
    spindle_override: int = 100
    spindle_rpm: int = 0
    feed: int = 0
    tool: int = 0
    run_time: int = 0
    limits: int = 0
    homed: bool = False
    at_safe_z: bool = False
    spindle_dir: SpindleDir = SpindleDir.OFF
    page: int = 0
    page_data: bytes = b""

    def flags(self) -> int:
        spindle = {SpindleDir.CW: SPINDLE_CW_FLAG, SpindleDir.CCW: SPINDLE_CCW_FLAG}
        return (
            (MACHINE_HOMED if self.homed else 0)
            | (AT_SAFE_Z_FLAG if self.at_safe_z else 0)
            | spindle.get(self.spindle_dir, 0)
        )

    def pack(self) -> bytes:
        return HOST_FMT.pack(
            HOST_TYPE,
            self.seq & 0xFF,
            int(self.state),
            *[wrap_s32(p) for p in self.pos_um],
            self.action_ack & 0xFFFF,
            int(self.action_result),
            self.line & 0xFFFFFFFF,
            self.lines & 0xFFFFFFFF,
            clamp_u16(self.feed_override),
            clamp_u16(self.spindle_override),
            clamp_u16(self.spindle_rpm),
            clamp_u16(self.feed),
            clamp_u16(self.tool),
            self.run_time & 0xFFFFFFFF,
            self.limits & 0xFF,
            self.flags(),
            self.page,
            self.page_data[:PAGE_SIZE].ljust(PAGE_SIZE, b"\x00"),
        )

    @classmethod
    def unpack(cls, payload: bytes) -> "HostFrame":
        v = HOST_FMT.unpack(payload)
        return cls(
            seq=v[1],
            state=State(v[2]) if v[2] in State._value2member_map_ else State.OFFLINE,
            pos_um=list(v[3:6]),
            action_ack=v[6],
            action_result=Result(v[7]) if v[7] in Result._value2member_map_ else Result.FAILED,
            line=v[8],
            lines=v[9],
            feed_override=v[10],
            spindle_override=v[11],
            spindle_rpm=v[12],
            feed=v[13],
            tool=v[14],
            run_time=v[15],
            limits=v[16],
            homed=bool(v[17] & MACHINE_HOMED),
            at_safe_z=bool(v[17] & AT_SAFE_Z_FLAG),
            spindle_dir=spindle_dir_from_flags(v[17]),
            page=v[18],
            page_data=v[19],
        )


def spindle_dir_from_flags(flags: int) -> SpindleDir:
    if flags & SPINDLE_CW_FLAG:
        return SpindleDir.CW
    if flags & SPINDLE_CCW_FLAG:
        return SpindleDir.CCW
    return SpindleDir.OFF


def clamp_u16(value: int) -> int:
    return max(0, min(0xFFFF, int(value)))


Decoded = Union[PendantFrame, HostFrame]

_LAYOUT = {PENDANT_TYPE: (PENDANT_FMT.size, PendantFrame), HOST_TYPE: (HOST_FMT.size, HostFrame)}


def decode_payload(raw: bytes) -> Optional[Decoded]:
    if len(raw) < 3:
        return None
    payload, crc = raw[:-2], struct.unpack("<H", raw[-2:])[0]
    if crc16(payload) != crc:
        return None
    layout = _LAYOUT.get(payload[0])
    if layout is None or layout[0] != len(payload):
        return None
    return layout[1].unpack(payload)


class StreamDecoder:
    def __init__(self) -> None:
        self._buf = bytearray()
        self.bad = 0

    def feed(self, data: bytes) -> Iterator[Decoded]:
        self._buf += data
        while True:
            end = self._buf.find(0)
            if end < 0:
                if len(self._buf) > MAX_FRAME * 2:
                    self._buf.clear()
                    self.bad += 1
                return
            chunk = bytes(self._buf[:end])
            del self._buf[: end + 1]
            if not chunk:
                continue
            raw = cobs_decode(chunk)
            decoded = decode_payload(raw) if raw is not None else None
            if decoded is None:
                self.bad += 1
                continue
            yield decoded


def jog_delta(new: int, old: int) -> int:
    return wrap_s32(new - old)

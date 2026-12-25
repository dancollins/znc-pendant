from __future__ import annotations

import struct
from dataclasses import dataclass, field
from enum import IntEnum
from typing import Any, Dict, Iterator, List, Optional, Union

from .definition import DEFINITION, UNKNOWN_PROTOCOL, Field

BAUD = DEFINITION.link["baud"]
PENDANT_PERIOD_S = DEFINITION.link["pendant_period_ms"] / 1000.0
VERSION_PERIOD_S = DEFINITION.link["version_period_ms"] / 1000.0
HOST_PERIOD_S = DEFINITION.link["host_period_ms"] / 1000.0
LINK_TIMEOUT_S = DEFINITION.link["timeout_ms"] / 1000.0
PAGE_SIZE = DEFINITION.constants["PAGE_SIZE"]
MAX_ENCODED = DEFINITION.constants["MAX_ENCODED"]
PARAM_COUNT = DEFINITION.constants["PARAM_COUNT"]
PROBE_ZERO_FLAG = DEFINITION.constants["PROBE_ZERO"]
PROBE_TOOL = DEFINITION.constants["PROBE_TOOL"]
MESSAGE_PARTS = DEFINITION.constants["MESSAGE_PARTS"]
MESSAGE_CHUNK = DEFINITION.constants["MESSAGE_CHUNK"]
MESSAGE_MAX = MESSAGE_CHUNK * MESSAGE_PARTS
STEPS_MM = tuple(um / 1000.0 for um in DEFINITION.jog_steps_um)

FLAG_DEADMAN = DEFINITION.flags["pendant"]["DEADMAN"]
FLAG_JOG_PAGE = DEFINITION.flags["pendant"]["JOG_PAGE"]
FLAG_SPINDLE_EDIT = DEFINITION.flags["pendant"]["SPINDLE_EDIT"]
MACHINE_HOMED = DEFINITION.flags["machine"]["HOMED"]
SPINDLE_CW_FLAG = DEFINITION.flags["machine"]["SPINDLE_CW"]
SPINDLE_CCW_FLAG = DEFINITION.flags["machine"]["SPINDLE_CCW"]
AT_SAFE_Z_FLAG = DEFINITION.flags["machine"]["AT_SAFE_Z"]
SPINDLE_WAIT_FLAG = DEFINITION.flags["machine"]["SPINDLE_WAIT"]

Action = IntEnum("Action", DEFINITION.enums["action"], module=__name__)
SpindleDir = IntEnum("SpindleDir", DEFINITION.enums["spindle_dir"], module=__name__)
Result = IntEnum("Result", DEFINITION.enums["result"], module=__name__)
State = IntEnum("State", DEFINITION.enums["machine_state"], module=__name__)
Page = IntEnum("Page", DEFINITION.enums["page"], module=__name__)
MessageKind = IntEnum("MessageKind", DEFINITION.enums["message_kind"], module=__name__)
ProbeTarget = IntEnum("ProbeTarget", DEFINITION.enums["probe_target"], module=__name__)
PAGE_COUNT = len(Page)

HEADER = struct.Struct("<BH")
CRC = struct.Struct("<H")


class Layout:
    def __init__(self, fields: List[Field]) -> None:
        self._fields = fields
        self._struct = struct.Struct("<" + "".join(f.code for f in fields))
        self.size = self._struct.size

    def pack(self, **values: Any) -> bytes:
        flat: List[Any] = []
        for f in self._fields:
            value = values.pop(f.name)
            if f.count is None or f.is_bytes:
                flat.append(value)
            elif len(value) != f.count:
                raise ValueError(f"{f.name} needs {f.count} values")
            else:
                flat += value
        if values:
            raise ValueError(f"no such fields: {', '.join(values)}")
        return self._struct.pack(*flat)

    def unpack(self, data: bytes) -> Dict[str, Any]:
        flat = iter(self._struct.unpack(data))
        return {
            f.name: next(flat)
            if f.count is None or f.is_bytes
            else [next(flat) for _ in range(f.count)]
            for f in self._fields
        }


FRAMES = {name: Layout(fields) for name, fields in DEFINITION.frames.items()}
PAGES = {name: Layout(fields) for name, fields in DEFINITION.pages.items()}
TYPES = DEFINITION.frame_types


def with_header(name: str, protocol: int, body: bytes) -> bytes:
    return HEADER.pack(TYPES[name], protocol) + body


def crc16(data: bytes, crc: int = DEFINITION.link["crc_seed"]) -> int:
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
    return cobs_encode(payload + CRC.pack(crc16(payload))) + b"\x00"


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

    def pack(self, protocol: int) -> bytes:
        body = FRAMES["pendant"].pack(
            seq=self.seq & 0xFF,
            flags=(FLAG_DEADMAN if self.deadman else 0)
            | (FLAG_JOG_PAGE if self.jog_page else 0)
            | (FLAG_SPINDLE_EDIT if self.spindle_edit else 0),
            axis=self.axis,
            step=self.step,
            jog_count=wrap_s32(self.jog_count),
            action_id=self.action_id & 0xFFFF,
            action=int(self.action),
            arg=self.arg,
            spindle_rpm=clamp_u16(self.spindle_rpm),
            spindle_override=clamp_u16(self.spindle_override),
            params=[wrap_s32(v) for v in self.params],
        )
        return with_header("pendant", protocol, body)

    @classmethod
    def unpack(cls, body: bytes) -> "PendantFrame":
        v = FRAMES["pendant"].unpack(body)
        flags = v.pop("flags")
        action = v.pop("action")
        return cls(
            **v,
            deadman=bool(flags & FLAG_DEADMAN),
            jog_page=bool(flags & FLAG_JOG_PAGE),
            spindle_edit=bool(flags & FLAG_SPINDLE_EDIT),
            action=Action(action) if action in Action._value2member_map_ else Action.NONE,
        )


@dataclass
class VersionFrame:
    version: str = ""
    protocol: int = UNKNOWN_PROTOCOL

    def pack(self) -> bytes:
        body = FRAMES["version"].pack(version=self.version.encode("ascii"))
        return with_header("version", self.protocol, body)

    @classmethod
    def unpack(cls, body: bytes, protocol: int) -> "VersionFrame":
        text = FRAMES["version"].unpack(body)["version"].split(b"\0")[0]
        return cls(version=text.decode("ascii", "replace"), protocol=protocol)


@dataclass
class OtherProtocol:
    frame_type: int
    protocol: int

    @property
    def from_pendant(self) -> bool:
        return self.frame_type == TYPES["pendant"]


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
    spindle_wait: bool = False
    spindle_dir: SpindleDir = SpindleDir.OFF
    page: int = 0
    page_data: bytes = b""

    def flags(self) -> int:
        spindle = {SpindleDir.CW: SPINDLE_CW_FLAG, SpindleDir.CCW: SPINDLE_CCW_FLAG}
        return (
            (MACHINE_HOMED if self.homed else 0)
            | (AT_SAFE_Z_FLAG if self.at_safe_z else 0)
            | (SPINDLE_WAIT_FLAG if self.spindle_wait else 0)
            | spindle.get(self.spindle_dir, 0)
        )

    def pack(self, protocol: int) -> bytes:
        body = FRAMES["host"].pack(
            seq=self.seq & 0xFF,
            state=int(self.state),
            pos_um=[wrap_s32(p) for p in self.pos_um],
            action_ack=self.action_ack & 0xFFFF,
            action_result=int(self.action_result),
            line=self.line & 0xFFFFFFFF,
            lines=self.lines & 0xFFFFFFFF,
            feed_override=clamp_u16(self.feed_override),
            spindle_override=clamp_u16(self.spindle_override),
            spindle_rpm=clamp_u16(self.spindle_rpm),
            feed=clamp_u16(self.feed),
            tool=clamp_u16(self.tool),
            run_time=self.run_time & 0xFFFFFFFF,
            limits=self.limits & 0xFF,
            flags=self.flags(),
            page=self.page,
            page_data=self.page_data[:PAGE_SIZE],
        )
        return with_header("host", protocol, body)

    @classmethod
    def unpack(cls, body: bytes) -> "HostFrame":
        v = FRAMES["host"].unpack(body)
        flags, state, result = v.pop("flags"), v.pop("state"), v.pop("action_result")
        return cls(
            **v,
            state=State(state) if state in State._value2member_map_ else State.OFFLINE,
            action_result=Result(result)
            if result in Result._value2member_map_
            else Result.FAILED,
            homed=bool(flags & MACHINE_HOMED),
            at_safe_z=bool(flags & AT_SAFE_Z_FLAG),
            spindle_wait=bool(flags & SPINDLE_WAIT_FLAG),
            spindle_dir=spindle_dir_from_flags(flags),
        )


def spindle_dir_from_flags(flags: int) -> SpindleDir:
    if flags & SPINDLE_CW_FLAG:
        return SpindleDir.CW
    if flags & SPINDLE_CCW_FLAG:
        return SpindleDir.CCW
    return SpindleDir.OFF


def clamp_u16(value: int) -> int:
    return max(0, min(0xFFFF, int(value)))


Decoded = Union[PendantFrame, VersionFrame, HostFrame, OtherProtocol]

FRAME_CLASSES = {"pendant": PendantFrame, "host": HostFrame}


def protocols_match(ours: int, theirs: int) -> bool:
    return ours == theirs and ours != UNKNOWN_PROTOCOL


def decode_payload(raw: bytes, ours: int) -> Optional[Decoded]:
    if len(raw) < HEADER.size + CRC.size:
        return None
    payload, crc = raw[: -CRC.size], CRC.unpack(raw[-CRC.size :])[0]
    if crc16(payload) != crc:
        return None
    frame_type, protocol = HEADER.unpack_from(payload)
    body = payload[HEADER.size :]
    if frame_type == TYPES["version"]:
        good = len(body) == FRAMES["version"].size
        return VersionFrame.unpack(body, protocol) if good else None
    for name, frame_class in FRAME_CLASSES.items():
        if frame_type == TYPES[name]:
            if not protocols_match(ours, protocol):
                return OtherProtocol(frame_type, protocol)
            return frame_class.unpack(body) if len(body) == FRAMES[name].size else None
    return None


class StreamDecoder:
    def __init__(self, protocol: int) -> None:
        self._protocol = protocol
        self._buf = bytearray()
        self.bad = 0

    def feed(self, data: bytes) -> Iterator[Decoded]:
        self._buf += data
        while True:
            end = self._buf.find(0)
            if end < 0:
                if len(self._buf) > MAX_ENCODED * 2:
                    self._buf.clear()
                    self.bad += 1
                return
            chunk = bytes(self._buf[:end])
            del self._buf[: end + 1]
            if not chunk:
                continue
            raw = cobs_decode(chunk) if len(chunk) <= MAX_ENCODED else None
            decoded = decode_payload(raw, self._protocol) if raw is not None else None
            if decoded is None:
                self.bad += 1
                continue
            yield decoded


def jog_delta(new: int, old: int) -> int:
    return wrap_s32(new - old)

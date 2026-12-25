from __future__ import annotations

import re
from abc import ABC, abstractmethod
from dataclasses import dataclass, field
from typing import Callable, List, Optional

from .protocol import MessageKind, Result, SpindleDir, State


@dataclass
class ProbeSettings:
    along_mm: float = 0.0
    depth_mm: float = 0.0
    step_out_mm: float = 0.0
    max_seek_mm: float = 0.0
    cal_touches: int = 0


@dataclass
class SpindleSettings:
    min_rpm: int = 0
    max_rpm: int = 0
    default_rpm: int = 0
    min_override: int = 100
    max_override: int = 100


INI_REF = re.compile(r"\[([A-Za-z0-9_]+)\]([A-Za-z0-9_]+)")
MM = "mm"
MM_MIN = "mm/min"
INI_UNITS = {
    ("PROBE", "MAX_SEEK"): MM,
    ("PROBE", "MAX_SPREAD"): MM,
    ("PROBE", "RELEASE"): MM,
    ("PROBE", "BACKOFF"): MM,
    ("PROBE", "DEPTH"): MM,
    ("PROBE", "TOLERANCE"): MM,
    ("PROBE", "ALONG"): MM,
    ("PROBE", "FAST_FEED"): MM_MIN,
    ("PROBE", "SLOW_FEED"): MM_MIN,
    ("PROBE", "MOVE_FEED"): MM_MIN,
    ("TOOLSENSOR", "X"): MM,
    ("TOOLSENSOR", "Y"): MM,
    ("TOOLSENSOR", "Z_LIMIT"): MM,
    ("TOOLSENSOR", "PROBE_CHECK"): MM,
    ("TOOLSENSOR", "TLO_CORRECTION"): MM,
    ("TOOLSENSOR", "FAST_FEED"): MM_MIN,
    ("TOOLSENSOR", "SLOW_FEED"): MM_MIN,
    ("TOOLSENSOR", "BLAST_TIME"): "s",
    ("CHANGE_POSITION", "X"): MM,
    ("CHANGE_POSITION", "Y"): MM,
    ("CHANGE_POSITION", "SPINDLE_STOP_DWELL"): "s",
}


def fill_ini(text: str, find: Callable[[str, str], Optional[str]]) -> str:
    def value(match: re.Match) -> str:
        section, key = match.group(1).upper(), match.group(2).upper()
        found = find(section, key)
        if not found or not found.strip():
            return match.group(0)
        unit = INI_UNITS.get((section, key))
        return f"{found.strip()} {unit}" if unit else found.strip()

    return INI_REF.sub(value, text)


@dataclass
class Message:
    kind: MessageKind
    text: str


@dataclass
class Status:
    state: State = State.OFFLINE
    pos_mm: List[float] = field(default_factory=lambda: [0.0, 0.0, 0.0])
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
    spindle_wait: bool = False
    file: str = ""
    line_text: str = ""
    work_offset: str = ""
    prompt: str = ""
    probe: ProbeSettings = field(default_factory=ProbeSettings)
    rotation_deg: float = 0.0
    spindle_dir: SpindleDir = SpindleDir.OFF
    spindle: SpindleSettings = field(default_factory=SpindleSettings)


class Machine(ABC):
    @abstractmethod
    def set_jog(self, counts: int, scale_mm: float, axis: int, enabled: bool) -> None:
        ...

    @abstractmethod
    def set_link(self, link_ok: bool, deadman: bool) -> None:
        ...

    @abstractmethod
    def heartbeat(self) -> None:
        ...

    @abstractmethod
    def mdi(self, request_id: int, text: str) -> None:
        ...

    @abstractmethod
    def z_at_or_above(self, lift: str) -> bool:
        ...

    @abstractmethod
    def home_all(self, request_id: int) -> None:
        ...

    @abstractmethod
    def resume(self, request_id: int) -> None:
        ...

    @abstractmethod
    def start_program(self, request_id: int) -> None:
        ...

    @abstractmethod
    def hold(self, request_id: int) -> None:
        ...

    @abstractmethod
    def stop(self, request_id: int) -> None:
        ...

    @abstractmethod
    def power(self, request_id: int, on: bool) -> None:
        ...

    @abstractmethod
    def spindle(self, request_id: int, direction: SpindleDir, rpm: int) -> None:
        ...

    @abstractmethod
    def spindle_speed(self, rpm: int) -> None:
        ...

    @abstractmethod
    def spindle_override(self, percent: int) -> None:
        ...

    @abstractmethod
    def result(self, request_id: int) -> Result:
        ...

    @abstractmethod
    def status(self) -> Status:
        ...

    def messages(self) -> List[Message]:
        return []

    def close(self) -> None:
        pass

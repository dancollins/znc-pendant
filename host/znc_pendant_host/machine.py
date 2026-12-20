from __future__ import annotations

from abc import ABC, abstractmethod
from dataclasses import dataclass, field
from typing import List

from .protocol import Result, State


@dataclass
class ProbeSettings:
    along_mm: float = 0.0
    depth_mm: float = 0.0
    step_out_mm: float = 0.0
    max_seek_mm: float = 0.0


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
    file: str = ""
    line_text: str = ""
    work_offset: str = ""
    probe: ProbeSettings = field(default_factory=ProbeSettings)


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
    def home_all(self, request_id: int) -> None:
        ...

    @abstractmethod
    def resume(self, request_id: int) -> None:
        ...

    @abstractmethod
    def result(self, request_id: int) -> Result:
        ...

    @abstractmethod
    def status(self) -> Status:
        ...

    def close(self) -> None:
        pass

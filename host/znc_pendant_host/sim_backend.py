from __future__ import annotations

import logging
import time
from typing import Callable, Dict, Optional

from .machine import Machine, Status
from .protocol import Result, State

log = logging.getLogger("znc_pendant.sim")

MAX_VEL_MM_S = 66.0
VEL_MODE_HORIZON_S = 0.05
SAFE_Z_MM = 25.0
PROGRAM_LINES = 1200


class SimMachine(Machine):
    def __init__(
        self,
        clock: Callable[[], float] = time.monotonic,
        program: bool = False,
    ) -> None:
        self._clock = clock
        self._last = clock()
        self._machine_mm = [123.456, -20.5, 5.0]
        self._offset_mm = [0.0, 0.0, 0.0]
        self._pending_mm = [0.0, 0.0, 0.0]
        self._counts: Optional[int] = None
        self._busy_until = 0.0
        self._busy_state = State.IDLE
        self._results: Dict[int, Result] = {}
        self._program = program
        self._run_start = clock()
        self.mdi_log = []
        self.heartbeats = 0
        self.link_ok = False
        self.deadman = False

    def set_jog(self, counts: int, scale_mm: float, axis: int, enabled: bool) -> None:
        self._advance()
        if self._counts is not None and enabled and 0 <= axis < 3:
            delta = counts - self._counts
            horizon = MAX_VEL_MM_S * VEL_MODE_HORIZON_S
            pending = self._pending_mm[axis] + delta * scale_mm
            self._pending_mm[axis] = max(-horizon, min(horizon, pending))
        if not enabled:
            self._pending_mm = [0.0, 0.0, 0.0]
        self._counts = counts

    def set_link(self, link_ok: bool, deadman: bool) -> None:
        self.link_ok = link_ok
        self.deadman = deadman

    def heartbeat(self) -> None:
        self.heartbeats += 1

    def mdi(self, request_id: int, text: str) -> None:
        log.info("mdi %d: %s", request_id, text)
        self.mdi_log.append(text)
        words = text.upper().split()
        if words[:3] == ["G10", "L20", "P0"]:
            for word in words[3:]:
                axis = "XYZ".find(word[0])
                if axis >= 0:
                    self._offset_mm[axis] = self._machine_mm[axis] - float(word[1:])
        elif words == ["G0", "X0", "Y0"]:
            self._machine_mm[0] = self._offset_mm[0]
            self._machine_mm[1] = self._offset_mm[1]
        elif words == ["G53", "G0", "Z0"]:
            self._machine_mm[2] = SAFE_Z_MM
        self._busy_state = State.PROBE if "probe" in text else State.MDI
        self._busy_until = self._clock() + (1.5 if self._busy_state == State.PROBE else 0.3)
        self._results[request_id] = Result.DONE

    def result(self, request_id: int) -> Result:
        return self._results.get(request_id, Result.PENDING)

    def status(self) -> Status:
        self._advance()
        now = self._clock()
        moving = any(abs(p) > 1e-9 for p in self._pending_mm)
        if now < self._busy_until:
            state = self._busy_state
        elif moving:
            state = State.JOG
        elif self._program:
            state = State.RUN
        else:
            state = State.IDLE
        run_time = int(now - self._run_start) if self._program else 0
        line = (run_time * 7) % PROGRAM_LINES + 1 if self._program else 0
        return Status(
            state=state,
            pos_mm=[m - o for m, o in zip(self._machine_mm, self._offset_mm)],
            line=line,
            lines=PROGRAM_LINES if self._program else 0,
            spindle_rpm=12000 if self._program else 0,
            feed=800 if self._program else 0,
            tool=99 if "M6 T99" in self.mdi_log else 1,
            run_time=run_time,
            file="sim.ngc" if self._program else "",
            line_text=f"G1 X{line % 50} Y{line % 30} F800" if self._program else "",
            work_offset="G54",
        )

    def _advance(self) -> None:
        now = self._clock()
        dt = max(0.0, now - self._last)
        self._last = now
        step = MAX_VEL_MM_S * dt
        for axis in range(3):
            pending = self._pending_mm[axis]
            move = max(-step, min(step, pending))
            self._machine_mm[axis] += move
            self._pending_mm[axis] = pending - move

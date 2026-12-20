from __future__ import annotations

import logging
import time
from typing import Callable, Dict, Optional

from .machine import Machine, ProbeSettings, Status
from .protocol import Result, State

log = logging.getLogger("znc_pendant.sim")

AXIS_MAX_VEL_MM_S = (133.3, 83.3, 83.3)
AXIS_MAX_ACCEL_MM_S2 = (1000.0, 1000.0, 1000.0)
AXIS_LIMITS_MM = ((-356.0, 0.0), (-596.0, 0.0), (-200.0, 0.001))
LIMIT_EPS_MM = 0.001
START_MACHINE_MM = (-180.0, -300.0, -50.0)
START_WORK_MM = (123.456, -20.5, 5.0)
PROGRAM_LINES = 1200
JOG_SHOW_S = 0.3
HOME_S = 1.5
SIM_PROBE = ProbeSettings(along_mm=5.0, depth_mm=5.0, step_out_mm=5.0, max_seek_mm=10.0)


def stop_distance_mm(axis: int) -> float:
    v = AXIS_MAX_VEL_MM_S[axis]
    return v * v / (2.0 * AXIS_MAX_ACCEL_MM_S2[axis])


def limit_bits(machine_mm) -> int:
    bits = 0
    for axis, (lo, hi) in enumerate(AXIS_LIMITS_MM):
        if machine_mm[axis] <= lo + LIMIT_EPS_MM:
            bits |= 1 << (2 * axis)
        if machine_mm[axis] >= hi - LIMIT_EPS_MM:
            bits |= 1 << (2 * axis + 1)
    return bits


class SimMachine(Machine):
    def __init__(
        self,
        clock: Callable[[], float] = time.monotonic,
        program: bool = False,
        homed: bool = False,
    ) -> None:
        self._clock = clock
        self._last = clock()
        self._machine_mm = list(START_MACHINE_MM)
        self._offset_mm = [m - w for m, w in zip(START_MACHINE_MM, START_WORK_MM)]
        self._pending_mm = [0.0, 0.0, 0.0]
        self._counts: Optional[int] = None
        self._busy_until = 0.0
        self._last_move = float("-inf")
        self._busy_state = State.IDLE
        self._results: Dict[int, Result] = {}
        self._program = program
        self._homed = homed
        self._paused_id: Optional[int] = None
        self._run_start = clock()
        self.mdi_log = []
        self.heartbeats = 0
        self.link_ok = False
        self.deadman = False

    def set_jog(self, counts: int, scale_mm: float, axis: int, enabled: bool) -> None:
        self._advance()
        if self._counts is not None and enabled and self._homed and 0 <= axis < 3:
            delta = counts - self._counts
            horizon = stop_distance_mm(axis)
            pending = self._pending_mm[axis] + delta * scale_mm
            pending = max(-horizon, min(horizon, pending))
            lo, hi = AXIS_LIMITS_MM[axis]
            target = min(hi, max(lo, self._machine_mm[axis] + pending))
            self._pending_mm[axis] = target - self._machine_mm[axis]
        if not enabled:
            self._pending_mm = [0.0, 0.0, 0.0]
        self._counts = counts

    def set_link(self, link_ok: bool, deadman: bool) -> None:
        self.link_ok = link_ok
        self.deadman = deadman

    def heartbeat(self) -> None:
        self.heartbeats += 1

    def home_all(self, request_id: int) -> None:
        log.info("home all %d", request_id)
        self._busy_state = State.HOMING
        self._busy_until = self._clock() + HOME_S
        self._homed = True
        self._results[request_id] = Result.DONE

    def resume(self, request_id: int) -> None:
        if self._paused_id is None:
            self._results[request_id] = Result.REJECTED
            return
        log.info("resume %d", request_id)
        self._results[self._paused_id] = Result.DONE
        self._results[request_id] = Result.DONE
        self._paused_id = None
        self._busy_state = State.MDI
        self._busy_until = self._clock() + 0.3

    def mdi(self, request_id: int, text: str) -> None:
        log.info("mdi %d: %s", request_id, text)
        if not self._homed:
            log.info("mdi %d: not homed", request_id)
            self._results[request_id] = Result.REJECTED
            return
        self.mdi_log.append(text)
        words = text.upper().split()
        if words and words[0] == "M6":
            self._paused_id = request_id
            return
        self._busy_state = State.PROBE if "probe" in text else State.MDI
        self._busy_until = self._clock() + (1.5 if self._busy_state == State.PROBE else 0.3)
        target = list(self._machine_mm)
        if words[:3] == ["G10", "L20", "P0"]:
            for word in words[3:]:
                axis = "XYZ".find(word[0])
                if axis >= 0:
                    self._offset_mm[axis] = self._machine_mm[axis] - float(word[1:])
        elif words == ["G0", "X0", "Y0"]:
            target[0] = self._offset_mm[0]
            target[1] = self._offset_mm[1]
        elif words == ["G53", "G0", "Z0"]:
            target[2] = 0.0
        if not all(lo <= p <= hi for p, (lo, hi) in zip(target, AXIS_LIMITS_MM)):
            log.info("mdi %d: beyond the soft limits", request_id)
            self._results[request_id] = Result.FAILED
            return
        self._machine_mm = target
        self._results[request_id] = Result.DONE

    def result(self, request_id: int) -> Result:
        return self._results.get(request_id, Result.PENDING)

    def status(self) -> Status:
        self._advance()
        now = self._clock()
        moving = any(abs(p) > 1e-9 for p in self._pending_mm)
        if moving:
            self._last_move = now
        moving = now - self._last_move < JOG_SHOW_S
        if self._paused_id is not None:
            state = State.HOLD
        elif now < self._busy_until:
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
            probe=SIM_PROBE,
            limits=limit_bits(self._machine_mm),
            homed=self._homed and not (
                self._busy_state == State.HOMING and now < self._busy_until
            ),
        )

    def _advance(self) -> None:
        now = self._clock()
        dt = max(0.0, now - self._last)
        self._last = now
        for axis in range(3):
            step = AXIS_MAX_VEL_MM_S[axis] * dt
            pending = self._pending_mm[axis]
            move = max(-step, min(step, pending))
            self._machine_mm[axis] += move
            self._pending_mm[axis] = pending - move

from __future__ import annotations

import logging
import re
import time
from typing import Callable, Dict, List, Optional, Tuple

from .commands import lift_height
from .machine import Machine, Message, ProbeSettings, SpindleSettings, Status, fill_ini
from .protocol import PROBE_TOOL, MessageKind, Result, SpindleDir, State

log = logging.getLogger("znc_pendant.sim")

AXIS_MAX_VEL_MM_S = (133.3, 83.3, 83.3)
AXIS_MAX_ACCEL_MM_S2 = (1000.0, 1000.0, 1000.0)
AXIS_LIMITS_MM = ((-356.0, 0.0), (-596.0, 0.0), (-200.0, 0.001))
LIMIT_EPS_MM = 0.001
LIFT_EPS_MM = 0.01
START_MACHINE_MM = (-180.0, -300.0, -50.0)
START_WORK_MM = (123.456, -20.5, 5.0)
PROGRAM_LINES = 1200
JOG_SHOW_S = 0.3
HOME_S = 1.5
PROBE_S = 1.5
MDI_S = 0.3
POWER_S = 0.5
SIM_SPINDLE = SpindleSettings(
    min_rpm=6000, max_rpm=24000, default_rpm=6000, min_override=50, max_override=200
)
PROGRAM_RPM = 12000
PROGRAM_FILE = "sim.ngc"
SPINDLE_UP_S = 2.0
SIM_PROBE = ProbeSettings(
    along_mm=5.0, depth_mm=5.0, step_out_mm=5.0, max_seek_mm=10.0, cal_touches=3
)
SIM_ANGLE_DEG = 1.25
ROTATION = re.compile(r"^G10\s+L2\s+P0\s+R\s*([-+0-9.]+)$", re.IGNORECASE)
EDGE_MM = 1.0
SURFACE_MM = 2.0
CORNER_SIGNS = ((-1, -1), (-1, 1), (1, 1), (1, -1))
PROBE_NAMES = "corner_in|corner|x|y|z|boss|hole|web|slot|angle|calibrate|runout"
PROBE_CALL = re.compile(
    r"o<probe_(" + PROBE_NAMES + r")>\s+call((?:\s*\[[^\]]*\])*)",
    re.IGNORECASE,
)
TOOL_CHANGE = re.compile(r"\bM0*6\s*T(\d+)|\bT(\d+)\s*M0*6\b", re.IGNORECASE)
PROBE_ERROR = "probe: no contact within [PROBE]MAX_SEEK"


def sim_ini(section: str, key: str) -> Optional[str]:
    if (section, key) == ("PROBE", "MAX_SEEK"):
        return f"{SIM_PROBE.max_seek_mm:g}"
    return None


def clamp(value: int, lo: int, hi: int) -> int:
    return max(lo, min(hi, int(value)))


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
        probe_error: bool = False,
        powered: bool = True,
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
        self._held = False
        self._spindle_up = 0.0
        self._homed = homed
        self._paused_id: Optional[int] = None
        self._tool = 1
        self._next_tool: Optional[int] = None
        self._probe_error = probe_error
        self._powered = powered
        self._spindle_dir = SpindleDir.OFF
        self._spindle_rpm = SIM_SPINDLE.default_rpm
        self._override = 100
        self._rotation_deg = 0.0
        self._messages: List[Tuple[float, Message]] = []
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

    def power(self, request_id: int, on: bool) -> None:
        log.info("power %s %d", "on" if on else "off", request_id)
        self._powered = on
        if on:
            self._busy_state = State.OFF
            self._busy_until = self._clock() + POWER_S
        else:
            self._stop()
        self._results[request_id] = Result.DONE

    def spindle(self, request_id: int, direction: SpindleDir, rpm: int) -> None:
        if not self._powered:
            self._results[request_id] = Result.REJECTED
            return
        if self._program or self._paused_id is not None:
            self._results[request_id] = Result.BUSY
            return
        if direction != SpindleDir.OFF and self._tool == PROBE_TOOL:
            log.info("spindle %d: the probe is loaded", request_id)
            self._results[request_id] = Result.REJECTED
            return
        self._spindle_dir = direction
        if direction != SpindleDir.OFF:
            self._spindle_rpm = clamp(rpm, SIM_SPINDLE.min_rpm, SIM_SPINDLE.max_rpm)
        log.info("spindle %d: %s at %d rpm", request_id, direction.name, self._spindle_rpm)
        self._results[request_id] = Result.DONE

    def spindle_speed(self, rpm: int) -> None:
        if self._powered and not self._program and self._spindle_dir != SpindleDir.OFF:
            self._spindle_rpm = clamp(rpm, SIM_SPINDLE.min_rpm, SIM_SPINDLE.max_rpm)

    def spindle_override(self, percent: int) -> None:
        if self._powered:
            self._override = clamp(percent, SIM_SPINDLE.min_override, SIM_SPINDLE.max_override)

    def home_all(self, request_id: int) -> None:
        if not self._powered:
            self._results[request_id] = Result.REJECTED
            return
        log.info("home all %d", request_id)
        self._busy_state = State.HOMING
        self._busy_until = self._clock() + HOME_S
        self._homed = True
        self._results[request_id] = Result.DONE

    def start_program(self, request_id: int) -> None:
        now = self._clock()
        if not self._powered or not self._homed:
            self._results[request_id] = Result.REJECTED
            return
        if self._program or self._paused_id is not None or now < self._busy_until:
            self._results[request_id] = Result.BUSY
            return
        log.info("start %d", request_id)
        self._program = True
        self._run_start = now
        self._spindle_up = now + SPINDLE_UP_S
        self._results[request_id] = Result.DONE

    def hold(self, request_id: int) -> None:
        if not self._powered or not self._program or self._held:
            self._results[request_id] = Result.REJECTED
            return
        log.info("hold %d", request_id)
        self._held = True
        self._results[request_id] = Result.DONE

    def stop(self, request_id: int) -> None:
        log.info("stop %d", request_id)
        self._stop()
        self._results[request_id] = Result.DONE

    def _stop(self) -> None:
        if self._paused_id is not None:
            self._results[self._paused_id] = Result.FAILED
        self._paused_id = None
        self._next_tool = None
        self._program = False
        self._held = False
        self._spindle_dir = SpindleDir.OFF
        self._busy_until = 0.0
        self._pending_mm = [0.0, 0.0, 0.0]

    def resume(self, request_id: int) -> None:
        if self._held:
            log.info("resume %d", request_id)
            self._held = False
            self._results[request_id] = Result.DONE
            return
        if self._paused_id is None:
            self._results[request_id] = Result.REJECTED
            return
        log.info("resume %d", request_id)
        self._results[self._paused_id] = Result.DONE
        self._results[request_id] = Result.DONE
        self._paused_id = None
        if self._next_tool is not None:
            self._tool = self._next_tool
            self._next_tool = None
        self._busy_state = State.MDI
        self._busy_until = self._clock() + MDI_S

    def _prompt(self) -> str:
        if self._next_tool is None:
            return ""
        if self._next_tool == 0:
            return f"Remove tool {self._tool}" if self._tool > 0 else ""
        return f"Load tool {self._next_tool}"

    def messages(self) -> List[Message]:
        now = self._clock()
        due = [m for at, m in self._messages if at <= now]
        self._messages = [(at, m) for at, m in self._messages if at > now]
        return due

    def mdi(self, request_id: int, text: str) -> None:
        log.info("mdi %d: %s", request_id, text)
        if not self._powered or not self._homed:
            log.info("mdi %d: not homed", request_id)
            self._results[request_id] = Result.REJECTED
            return
        if self._program or self._paused_id is not None:
            log.info("mdi %d: busy", request_id)
            self._results[request_id] = Result.BUSY
            return
        self.mdi_log.append(text)
        change = TOOL_CHANGE.search(text)
        if change:
            self._next_tool = int(change.group(1) or change.group(2))
            self._paused_id = request_id
            return
        probe = PROBE_CALL.search(text)
        if probe:
            self._busy_state = State.PROBE
            self._busy_until = self._clock() + PROBE_S
            self._results[request_id] = self._run_probe(probe.group(1).lower(), probe.group(2))
            return
        rotation = ROTATION.match(text.strip())
        if rotation:
            self._rotation_deg = float(rotation.group(1))
            self._busy_state = State.MDI
            self._busy_until = self._clock() + MDI_S
            self._results[request_id] = Result.DONE
            return
        words = text.upper().split()
        self._busy_state = State.MDI
        self._busy_until = self._clock() + MDI_S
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
            self._post(MessageKind.ERROR, f"{text}: the move goes beyond the soft limits")
            self._results[request_id] = Result.FAILED
            return
        self._machine_mm = target
        self._results[request_id] = Result.DONE

    def z_at_or_above(self, lift: str) -> bool:
        height = lift_height(lift)
        return height is not None and self._machine_mm[2] >= height - LIFT_EPS_MM

    def _post(self, kind: MessageKind, text: str) -> None:
        self._messages.append((max(self._clock(), self._busy_until), Message(kind, text)))

    def _run_probe(self, routine: str, args: str) -> Result:
        values = [float(v) for v in re.findall(r"\[\s*([-+0-9.]+)\s*\]", args)]
        if self._probe_error:
            self._post(MessageKind.ERROR, fill_ini(PROBE_ERROR, sim_ini))
            return Result.DONE
        other = self._probe_other(routine, values)
        if other is not None:
            self._post(MessageKind.INFO, other)
            return Result.DONE
        report = bool(values[-1]) if values else True
        edges = self._probe_edges(routine, values)
        if edges is None:
            self._post(MessageKind.ERROR, f"probe_{routine}: bad arguments")
            return Result.DONE
        work = {axis: mm - self._offset_mm[axis] for axis, mm in edges}
        found = " ".join(f"{'XYZ'[axis]}{v:.3f}" for axis, v in work.items())
        if report:
            what = {
                "corner": "corner",
                "corner_in": "corner",
                "z": "surface",
                "boss": "centre",
                "hole": "centre",
                "web": "centre",
                "slot": "centre",
            }.get(routine, "face")
            self._post(MessageKind.INFO, f"probe_{routine}: {what} at {found}")
            return Result.DONE
        for axis, mm in edges:
            self._offset_mm[axis] = mm
        names = "".join(f"{'XYZ'[axis]}0 " for axis, _ in edges).strip()
        self._post(MessageKind.INFO, f"probe_{routine}: {names} set, was {found}")
        return Result.DONE

    def _probe_other(self, routine: str, values: List[float]) -> Optional[str]:
        if routine == "angle":
            if values and values[-1]:
                return f"probe_angle: face at {SIM_ANGLE_DEG:.3f} deg, straight to 0.002"
            self._rotation_deg = SIM_ANGLE_DEG
            return f"probe_angle: rotation set to {SIM_ANGLE_DEG:.3f}"
        if routine == "calibrate":
            return "probe_calibrate: stylus X 1.987, Y 1.991"
        if routine == "runout":
            return "probe_runout: runout 0.004"
        return None

    def _probe_edges(self, routine: str, values: List[float]) -> Optional[List[Tuple[int, float]]]:
        m = self._machine_mm
        if routine in ("boss", "hole"):
            return [(0, m[0]), (1, m[1])]
        if routine in ("web", "slot") and values and int(values[0]) in (0, 1):
            axis = int(values[0])
            return [(axis, m[axis])]
        if routine == "corner_in" and values and int(values[0]) in range(len(CORNER_SIGNS)):
            sx, sy = CORNER_SIGNS[int(values[0])]
            return [(0, m[0] + sx * EDGE_MM), (1, m[1] + sy * EDGE_MM)]
        if routine == "z":
            return [(2, m[2] - SURFACE_MM)]
        if routine in ("x", "y") and values and values[0] != 0:
            axis = "xyz".index(routine)
            sign = 1 if values[0] > 0 else -1
            return [(axis, m[axis] + sign * EDGE_MM)]
        if routine == "corner" and values and int(values[0]) in range(len(CORNER_SIGNS)):
            sx, sy = CORNER_SIGNS[int(values[0])]
            return [(0, m[0] + sx * EDGE_MM), (1, m[1] + sy * EDGE_MM)]
        return None

    def result(self, request_id: int) -> Result:
        return self._results.get(request_id, Result.PENDING)

    def status(self) -> Status:
        self._advance()
        now = self._clock()
        moving = any(abs(p) > 1e-9 for p in self._pending_mm)
        if moving:
            self._last_move = now
        moving = now - self._last_move < JOG_SHOW_S
        if not self._powered:
            state = State.ESTOP
        elif self._paused_id is not None or self._held:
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
            spindle_rpm=PROGRAM_RPM if self._program else self._spindle_rpm,
            spindle_override=self._override,
            spindle_dir=SpindleDir.CW if self._program else self._spindle_dir,
            spindle=SIM_SPINDLE,
            rotation_deg=self._rotation_deg,
            feed=800 if self._program else 0,
            tool=self._tool,
            prompt=self._prompt(),
            run_time=run_time,
            file=PROGRAM_FILE,
            spindle_wait=state == State.RUN and now < self._spindle_up,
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

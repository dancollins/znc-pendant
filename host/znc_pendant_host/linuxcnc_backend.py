from __future__ import annotations

import logging
import math
import os
import re
import socket
import threading
import time
from typing import Callable, Dict, List, Optional

from .commands import lift_height
from .machine import Machine, Message, ProbeSettings, SpindleSettings, Status, fill_ini
from .protocol import PROBE_TOOL, MessageKind, Result, SpindleDir, State, wrap_s32

DEFAULT_ALONG_MM = 5.0
LIMIT_EPS_MM = 0.001
LIFT_EPS_MM = 0.01
MM_PER_INCH = 25.4
G20_ACTIVE = 200

log = logging.getLogger("znc_pendant.linuxcnc")

MODE_TIMEOUT_S = 2.0
MDI_TIMEOUT_S = 600.0
HOME_TIMEOUT_S = 180.0
HOME_START_S = 2.0
POLL_S = 0.05
AXES = "xyz"
JOG_SUBDIV = 100
MESSAGE_ADDR = ("127.0.0.1", 47661)
MESSAGE_GRACE_S = 1.0
MESSAGE_BYTES = 4096
TOOL_CHANGE = re.compile(r"\bM0*6\b", re.IGNORECASE)
POWER_RESETS = 3
POWER_WAIT_S = 1.5
ESTOP_STUCK = (
    "Power on failed: still in E-stop. Check the E-stop is out and the contactor is on."
)
NOT_ON = "Power on failed: the machine did not switch on."
SPINDLE_WAIT_S = 0.5
DIGITAL_INPUTS = 64
RUN_START_S = 0.2
RUN_SEEN_S = 1.0
WAIT_SLICE_S = 0.01
STOP_S = 2.0


class SpindleWait:
    def __init__(self, at_speed_input: Optional[int]) -> None:
        self._input = at_speed_input
        self._since: Optional[float] = None

    def update(self, stat, held: Callable[[], bool], now: float) -> bool:
        if self._input is None or not self._waiting(stat) or held():
            self._since = None
            return False
        if self._since is None:
            self._since = now
        return now - self._since >= SPINDLE_WAIT_S

    def _waiting(self, stat) -> bool:
        spindle = stat.spindle[0] if stat.spindle else {}
        return (
            not stat.din[self._input]
            and bool(spindle.get("enabled"))
            and stat.queue > 0
            and stat.current_vel == 0
            and not stat.paused
            and not stat.task_paused
            and stat.feedrate > 0
        )


def read_at_speed_input(ini) -> Optional[int]:
    value = ini.find("SPINDLE_DRIVE", "AT_SPEED")
    if value is None:
        return None
    if value.strip().isdecimal() and int(value) < DIGITAL_INPUTS:
        return int(value)
    log.warning("[SPINDLE_DRIVE]AT_SPEED is not a digital input number: %r", value)
    return None


def z_reached(stat, lift: str) -> bool:
    height = lift_height(lift)
    if height is None:
        return False
    if G20_ACTIVE in stat.gcodes:
        height *= MM_PER_INCH
    return stat.position[2] >= (height - LIFT_EPS_MM) * stat.linear_units


class LinuxCNCMachine(Machine):
    def __init__(self, name: str = "znc-pendant") -> None:
        import hal
        import linuxcnc

        self._lc = linuxcnc
        self._probe = load_probe_settings(linuxcnc, os.environ.get("INI_FILE_NAME"))
        self._ini = linuxcnc.ini(os.environ["INI_FILE_NAME"])
        self._hal = hal.component(name)
        self._hal_value = hal.get_value
        self._spindle_wait = SpindleWait(read_at_speed_input(self._ini))
        h = self._hal
        for axis in AXES:
            h.newpin(f"jog-counts-{axis}", hal.HAL_S32, hal.HAL_OUT)
        h.newpin("jog-scale", hal.HAL_FLOAT, hal.HAL_OUT)
        h.newpin("heartbeat", hal.HAL_BIT, hal.HAL_OUT)
        h.newpin("link-ok", hal.HAL_BIT, hal.HAL_OUT)
        h.newpin("deadman", hal.HAL_BIT, hal.HAL_OUT)
        h.ready()

        self._stat = linuxcnc.stat()
        self._cmd = linuxcnc.command()
        self._resume_cmd = linuxcnc.command()
        self._live_cmd = linuxcnc.command()
        self._live_stat = linuxcnc.stat()
        self._spindle = read_spindle_settings(self._ini)
        self._own_messages: List[Message] = []
        self._beat = False
        self._last_counts: Optional[int] = None
        self._axis_counts = [0] * len(AXES)
        self._results: Dict[int, Result] = {}
        self._lock = threading.Lock()
        self._worker: Optional[threading.Thread] = None
        self._file = ""
        self._lines: List[str] = []
        self._run_start: Optional[float] = None
        self._run_time = 0.0
        self._info_until = 0.0
        self._messages = open_message_socket()

    def set_jog(self, counts: int, scale_mm: float, axis: int, enabled: bool) -> None:
        h = self._hal
        delta = 0 if self._last_counts is None else wrap_s32(counts - self._last_counts)
        self._last_counts = counts
        h["jog-scale"] = scale_mm / JOG_SUBDIV
        if enabled and 0 <= axis < len(AXES):
            self._axis_counts[axis] = wrap_s32(self._axis_counts[axis] + delta * JOG_SUBDIV)
        for i, name in enumerate(AXES):
            h[f"jog-counts-{name}"] = self._axis_counts[i]

    def set_link(self, link_ok: bool, deadman: bool) -> None:
        self._hal["link-ok"] = link_ok
        self._hal["deadman"] = deadman

    def heartbeat(self) -> None:
        self._beat = not self._beat
        self._hal["heartbeat"] = self._beat

    def mdi(self, request_id: int, text: str) -> None:
        self._start(request_id, self._run_mdi, text)

    def z_at_or_above(self, lift: str) -> bool:
        try:
            self._stat.poll()
        except self._lc.error:
            return False
        return z_reached(self._stat, lift)

    def home_all(self, request_id: int) -> None:
        self._start(request_id, self._run_home)

    def resume(self, request_id: int) -> None:
        lc = self._lc
        stat = lc.stat()
        result = Result.REJECTED
        try:
            stat.poll()
            if stat.task_state == lc.STATE_ON and (
                stat.task_paused or stat.interp_state == lc.INTERP_PAUSED
            ):
                self._resume_cmd.auto(lc.AUTO_RESUME)
                result = Result.DONE
        except Exception as exc:
            log.error("resume failed: %s", exc)
            result = Result.FAILED
        with self._lock:
            self._results[request_id] = result

    def start_program(self, request_id: int) -> None:
        self._start(request_id, self._run_program)

    def _run_program(self, request_id: int) -> None:
        lc = self._lc
        stat = lc.stat()
        result = Result.FAILED
        started = False
        try:
            stat.poll()
            if stat.task_state != lc.STATE_ON or not all_homed(stat) or not stat.file:
                result = Result.REJECTED
            elif running(lc, stat):
                result = Result.BUSY
            else:
                self._set_mode(stat, lc.MODE_AUTO)
                started = True
                self._cmd.auto(lc.AUTO_RUN, 0)
                if self._wait(RUN_START_S) != lc.RCS_ERROR:
                    result = Result.DONE
        except Exception as exc:
            log.error("start failed: %s", exc)
        with self._lock:
            self._results[request_id] = result
        if started:
            self._leave_auto(stat)

    def _leave_auto(self, stat) -> None:
        lc = self._lc
        idle_ends = time.monotonic() + RUN_SEEN_S
        try:
            while True:
                time.sleep(POLL_S)
                stat.poll()
                if stat.task_state != lc.STATE_ON or stat.task_mode != lc.MODE_AUTO:
                    return
                if running(lc, stat) or stat.queue > 0:
                    idle_ends = 0.0
                elif time.monotonic() >= idle_ends:
                    self._set_mode(stat, lc.MODE_MANUAL)
                    return
        except Exception as exc:
            log.error("returning to manual mode failed: %s", exc)

    def hold(self, request_id: int) -> None:
        lc = self._lc
        stat = lc.stat()
        result = Result.REJECTED
        try:
            stat.poll()
            idle = stat.interp_state in (lc.INTERP_IDLE, lc.INTERP_PAUSED)
            if stat.task_state == lc.STATE_ON and not idle and not stat.task_paused:
                self._live_cmd.auto(lc.AUTO_PAUSE)
                result = Result.DONE
        except Exception as exc:
            log.error("hold failed: %s", exc)
            result = Result.FAILED
        with self._lock:
            self._results[request_id] = result

    def stop(self, request_id: int) -> None:
        result = Result.FAILED
        try:
            self._live_cmd.abort()
            result = Result.DONE
        except Exception as exc:
            log.error("stop failed: %s", exc)
        with self._lock:
            self._results[request_id] = result
            if self._worker is None or not self._worker.is_alive():
                self._worker = threading.Thread(target=self._after_stop, daemon=True)
                self._worker.start()

    def _after_stop(self) -> None:
        lc = self._lc
        stat = lc.stat()
        deadline = time.monotonic() + STOP_S
        try:
            while time.monotonic() < deadline:
                stat.poll()
                if stat.task_state != lc.STATE_ON or stat.task_mode == lc.MODE_MANUAL:
                    return
                if not running(lc, stat):
                    self._set_mode(stat, lc.MODE_MANUAL)
                    return
                time.sleep(POLL_S)
        except Exception as exc:
            log.error("returning to manual mode failed: %s", exc)

    def _feed_held(self) -> bool:
        if self._hal_value("motion.feed-inhibit"):
            return True
        return bool(self._stat.feed_hold_enabled and self._hal_value("motion.feed-hold"))

    def power(self, request_id: int, on: bool) -> None:
        if on:
            self._start(request_id, self._run_power_on)
            return
        lc = self._lc
        result = Result.FAILED
        try:
            self._live_cmd.state(lc.STATE_OFF)
            result = Result.DONE
        except Exception as exc:
            log.error("power off failed: %s", exc)
        with self._lock:
            self._results[request_id] = result

    def spindle(self, request_id: int, direction: SpindleDir, rpm: int) -> None:
        self._start(request_id, self._run_spindle, direction, rpm)

    def spindle_speed(self, rpm: int) -> None:
        lc = self._lc
        s = self._live_stat
        try:
            s.poll()
            spindle = s.spindle[0] if s.spindle else {}
            direction = spindle.get("direction", 0)
            if (
                s.task_state != lc.STATE_ON
                or s.task_mode != lc.MODE_MANUAL
                or s.interp_state != lc.INTERP_IDLE
                or direction == 0
            ):
                return
            rpm = clamp_rpm(rpm, self._spindle)
            forward = lc.SPINDLE_FORWARD if direction > 0 else lc.SPINDLE_REVERSE
            self._live_cmd.spindle(forward, float(rpm), 0)
        except Exception as exc:
            log.error("spindle speed failed: %s", exc)

    def spindle_override(self, percent: int) -> None:
        lc = self._lc
        s = self._live_stat
        sp = self._spindle
        try:
            s.poll()
            if s.task_state != lc.STATE_ON:
                return
            percent = max(sp.min_override, min(sp.max_override, percent))
            self._live_cmd.spindleoverride(percent / 100.0, 0)
        except Exception as exc:
            log.error("spindle override failed: %s", exc)

    def _post(self, kind: MessageKind, text: str) -> None:
        with self._lock:
            self._own_messages.append(Message(kind, text))

    def _run_power_on(self, request_id: int) -> None:
        lc = self._lc
        stat = lc.stat()
        result = Result.FAILED
        try:
            stat.poll()
            for _ in range(POWER_RESETS):
                if stat.task_state != lc.STATE_ESTOP:
                    break
                self._cmd.state(lc.STATE_ESTOP_RESET)
                self._wait(MODE_TIMEOUT_S)
                self._wait_state(stat, lambda st: st != lc.STATE_ESTOP)
            if stat.task_state == lc.STATE_ESTOP:
                self._post(MessageKind.ERROR, ESTOP_STUCK)
            else:
                if stat.task_state != lc.STATE_ON:
                    self._cmd.state(lc.STATE_ON)
                    self._wait(MODE_TIMEOUT_S)
                    self._wait_state(stat, lambda st: st == lc.STATE_ON)
                if stat.task_state == lc.STATE_ON:
                    result = Result.DONE
                else:
                    self._post(MessageKind.ERROR, NOT_ON)
        except Exception as exc:
            log.error("power on failed: %s", exc)
        with self._lock:
            self._results[request_id] = result

    def _wait_state(self, stat, done) -> None:
        deadline = time.monotonic() + POWER_WAIT_S
        while time.monotonic() < deadline:
            stat.poll()
            if done(stat.task_state):
                return
            time.sleep(POLL_S)

    def _run_spindle(self, request_id: int, direction: SpindleDir, rpm: int) -> None:
        lc = self._lc
        stat = lc.stat()
        result = Result.FAILED
        try:
            stat.poll()
            if stat.task_state == lc.STATE_ON and running(lc, stat):
                result = Result.BUSY
            elif (
                stat.task_state != lc.STATE_ON
                or (direction != SpindleDir.OFF and stat.tool_in_spindle == PROBE_TOOL)
            ):
                result = Result.REJECTED
            else:
                self._set_mode(stat, lc.MODE_MANUAL)
                if direction == SpindleDir.OFF:
                    self._cmd.spindle(lc.SPINDLE_OFF, 0.0, 0)
                else:
                    forward = (
                        lc.SPINDLE_FORWARD if direction == SpindleDir.CW else lc.SPINDLE_REVERSE
                    )
                    self._cmd.spindle(forward, float(clamp_rpm(rpm, self._spindle)), 0)
                self._wait(MODE_TIMEOUT_S)
                result = Result.DONE
        except Exception as exc:
            log.error("spindle %s failed: %s", direction.name, exc)
        with self._lock:
            self._results[request_id] = result

    def messages(self) -> List[Message]:
        with self._lock:
            out, self._own_messages = self._own_messages, []
        while self._messages is not None:
            try:
                data = self._messages.recv(MESSAGE_BYTES)
            except OSError:
                break
            message = parse_message(self._lc, data)
            if message is None:
                continue
            message.text = fill_ini(message.text, self._ini.find)
            if message.kind == MessageKind.INFO and time.monotonic() > self._info_until:
                log.debug("info message not for the pendant: %s", message.text)
                continue
            out.append(message)
        return out

    def close(self) -> None:
        if self._messages is not None:
            self._messages.close()

    def _start(self, request_id: int, target, *args) -> None:
        with self._lock:
            busy = self._worker is not None and self._worker.is_alive()
            if busy:
                self._results[request_id] = Result.BUSY
                return
            self._results[request_id] = Result.PENDING
            self._worker = threading.Thread(
                target=target, args=(request_id, *args), daemon=True
            )
            self._worker.start()

    def _run_home(self, request_id: int) -> None:
        lc = self._lc
        stat = lc.stat()
        result = Result.FAILED
        try:
            stat.poll()
            if stat.task_state != lc.STATE_ON:
                result = Result.REJECTED
            elif stat.interp_state != lc.INTERP_IDLE:
                result = Result.BUSY
            else:
                self._set_mode(stat, lc.MODE_MANUAL)
                self._cmd.teleop_enable(0)
                self._wait(MODE_TIMEOUT_S)
                self._cmd.home(-1)
                self._wait(MODE_TIMEOUT_S)
                result = self._wait_homed(stat)
                if result == Result.DONE:
                    self._cmd.teleop_enable(1)
                    self._wait(MODE_TIMEOUT_S)
        except Exception as exc:
            log.error("home all failed: %s", exc)
        with self._lock:
            self._results[request_id] = result

    def _wait_homed(self, stat) -> Result:
        lc = self._lc
        start = time.monotonic()
        while time.monotonic() - start < HOME_TIMEOUT_S:
            time.sleep(POLL_S)
            stat.poll()
            if stat.task_state != lc.STATE_ON:
                return Result.FAILED
            if all_homed(stat):
                return Result.DONE
            if not any_homing(stat) and time.monotonic() - start > HOME_START_S:
                return Result.FAILED
        return Result.FAILED

    def _wait(self, timeout: float) -> int:
        deadline = time.monotonic() + timeout
        while True:
            done = self._cmd.wait_complete(WAIT_SLICE_S)
            if done != -1 or time.monotonic() >= deadline:
                return done
            time.sleep(WAIT_SLICE_S)

    def _set_mode(self, stat, mode) -> None:
        if stat.task_mode != mode:
            self._cmd.mode(mode)
            if self._wait(MODE_TIMEOUT_S) == -1:
                raise RuntimeError("timed out changing mode")

    def result(self, request_id: int) -> Result:
        with self._lock:
            return self._results.get(request_id, Result.PENDING)

    def _run_mdi(self, request_id: int, text: str) -> None:
        lc = self._lc
        stat = lc.stat()
        result = Result.FAILED
        try:
            stat.poll()
            if stat.task_state != lc.STATE_ON or not all_homed(stat):
                result = Result.REJECTED
            elif running(lc, stat):
                result = Result.BUSY
            else:
                if stat.task_mode != lc.MODE_MDI:
                    self._cmd.mode(lc.MODE_MDI)
                    if self._wait(MODE_TIMEOUT_S) == -1:
                        raise RuntimeError("timed out entering MDI mode")
                if not TOOL_CHANGE.search(text):
                    self._info_until = math.inf
                self._cmd.mdi(text)
                result = self._wait_idle(stat)
                self._cmd.mode(lc.MODE_MANUAL)
                self._wait(MODE_TIMEOUT_S)
        except Exception as exc:
            log.error("mdi %r failed: %s", text, exc)
        self._info_until = min(self._info_until, time.monotonic() + MESSAGE_GRACE_S)
        with self._lock:
            self._results[request_id] = result

    def _wait_idle(self, stat) -> Result:
        lc = self._lc
        deadline = time.monotonic() + MDI_TIMEOUT_S
        time.sleep(POLL_S)
        while time.monotonic() < deadline:
            stat.poll()
            if stat.task_state != lc.STATE_ON:
                return Result.FAILED
            if stat.task_paused or stat.interp_state == lc.INTERP_PAUSED:
                deadline = time.monotonic() + MDI_TIMEOUT_S
            elif stat.interp_state == lc.INTERP_IDLE:
                return Result.DONE
            time.sleep(POLL_S)
        return Result.FAILED

    def status(self) -> Status:
        lc = self._lc
        try:
            self._stat.poll()
        except lc.error as exc:
            log.debug("stat poll failed: %s", exc)
            return Status(state=State.OFFLINE)
        s = self._stat
        state = self._state(s)
        self._track_run_time(state)
        self._load_file(s.file)
        in_program = state in (State.RUN, State.HOLD) and s.task_mode == lc.MODE_AUTO
        line = (s.motion_line or s.current_line) if in_program else 0
        spindle = s.spindle[0] if s.spindle else {}
        return Status(
            state=state,
            pos_mm=work_position(s),
            line=line,
            lines=len(self._lines),
            feed_override=int(round(s.feedrate * 100)),
            spindle_override=int(round(spindle.get("override", 1.0) * 100)),
            spindle_rpm=int(abs(spindle.get("speed", 0.0))),
            feed=int(round(s.current_vel * 60.0)),
            tool=s.tool_in_spindle,
            run_time=int(self._run_time),
            file=s.file,
            line_text=self._lines[line - 1] if 0 < line <= len(self._lines) else "",
            work_offset=work_offset_name(s.g5x_index),
            probe=self._probe,
            rotation_deg=s.rotation_xy,
            prompt=tool_prompt(s) if state == State.HOLD else "",
            spindle_dir=spindle_dir(spindle.get("direction", 0)),
            spindle=self._spindle,
            limits=limit_bits(s),
            homed=all_homed(s),
            spindle_wait=self._spindle_wait.update(s, self._feed_held, time.monotonic()),
        )

    def _state(self, s) -> State:
        lc = self._lc
        if s.task_state == lc.STATE_ESTOP:
            return State.ESTOP
        if s.task_state != lc.STATE_ON:
            return State.OFF
        if any_homing(s):
            return State.HOMING
        if getattr(s, "probing", False):
            return State.PROBE
        if s.interp_state == lc.INTERP_PAUSED or s.task_paused:
            return State.HOLD
        if s.interp_state != lc.INTERP_IDLE:
            return State.RUN if s.task_mode == lc.MODE_AUTO else State.MDI
        if s.current_vel > 1e-6:
            return State.JOG
        return State.IDLE

    def _track_run_time(self, state: State) -> None:
        now = time.monotonic()
        if state in (State.RUN, State.HOLD):
            if self._run_start is None:
                self._run_start = now - self._run_time
            self._run_time = now - self._run_start
        elif state == State.IDLE:
            self._run_start = None

    def _load_file(self, path: str) -> None:
        if path == self._file:
            return
        self._file = path
        self._run_time = 0.0
        try:
            with open(path, encoding="utf-8", errors="replace") as f:
                self._lines = f.read().splitlines()
        except OSError:
            self._lines = []


def running(lc, stat) -> bool:
    return stat.interp_state != lc.INTERP_IDLE or bool(stat.task_paused)


def open_message_socket() -> Optional[socket.socket]:
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.bind(MESSAGE_ADDR)
    except OSError as exc:
        log.warning("no LinuxCNC messages on the pendant: %s", exc)
        sock.close()
        return None
    sock.setblocking(False)
    return sock


def parse_message(lc, data: bytes) -> Optional[Message]:
    kind, _, text = data.decode("utf-8", "replace").partition(" ")
    text = text.strip()
    if not kind.isdigit() or not text:
        return None
    errors = (lc.NML_ERROR, lc.OPERATOR_ERROR)
    return Message(MessageKind.ERROR if int(kind) in errors else MessageKind.INFO, text)


def tool_prompt(s) -> str:
    pocket = getattr(s, "pocket_prepped", -1)
    if pocket is None or not 0 <= pocket < len(s.tool_table):
        return ""
    if pocket == 0:
        return f"Remove tool {s.tool_in_spindle}" if s.tool_in_spindle > 0 else ""
    tool = s.tool_table[pocket].id
    if tool <= 0 or tool == s.tool_in_spindle:
        return ""
    return f"Load tool {tool}"


def spindle_dir(direction: int) -> SpindleDir:
    if direction > 0:
        return SpindleDir.CW
    if direction < 0:
        return SpindleDir.CCW
    return SpindleDir.OFF


def clamp_rpm(rpm: int, settings: SpindleSettings) -> int:
    hi = settings.max_rpm or rpm
    return max(settings.min_rpm, min(hi, int(rpm)))


def read_spindle_settings(ini) -> SpindleSettings:
    def get(names, default: float) -> float:
        for section, key in names:
            value = ini.find(section, key)
            if value is None:
                continue
            try:
                return float(value)
            except ValueError:
                log.warning("[%s]%s is not a number: %r", section, key, value)
        return default

    max_rpm = get((("DISPLAY", "MAX_SPINDLE_0_SPEED"), ("SPINDLE_0", "MAX_FORWARD_VELOCITY")), 0)
    min_rpm = get((("DISPLAY", "MIN_SPINDLE_0_SPEED"), ("SPINDLE_0", "MIN_FORWARD_VELOCITY")), 0)
    default_rpm = get(
        (("DISPLAY", "DEFAULT_SPINDLE_0_SPEED"), ("DISPLAY", "DEFAULT_SPINDLE_SPEED")), min_rpm
    )
    min_override = get(
        (("DISPLAY", "MIN_SPINDLE_0_OVERRIDE"), ("DISPLAY", "MIN_SPINDLE_OVERRIDE")), 1
    )
    max_override = get(
        (("DISPLAY", "MAX_SPINDLE_0_OVERRIDE"), ("DISPLAY", "MAX_SPINDLE_OVERRIDE")), 1
    )
    settings = SpindleSettings(
        min_rpm=int(min_rpm),
        max_rpm=int(max_rpm),
        default_rpm=int(default_rpm),
        min_override=int(round(min_override * 100)),
        max_override=int(round(max_override * 100)),
    )
    log.info("spindle settings: %s", settings)
    return settings


def work_position(s) -> List[float]:
    pos = [
        s.actual_position[i] - s.g5x_offset[i] - s.tool_offset[i] for i in range(3)
    ]
    angle = math.radians(-s.rotation_xy)
    if angle:
        x, y = pos[0], pos[1]
        pos[0] = x * math.cos(angle) - y * math.sin(angle)
        pos[1] = x * math.sin(angle) + y * math.cos(angle)
    return [pos[i] - s.g92_offset[i] for i in range(3)]


def limit_bits(s) -> int:
    bits = 0
    for i in range(3):
        axis = s.axis[i]
        pos = s.actual_position[i]
        if pos <= axis["min_position_limit"] + LIMIT_EPS_MM:
            bits |= 1 << (2 * i)
        if pos >= axis["max_position_limit"] - LIMIT_EPS_MM:
            bits |= 1 << (2 * i + 1)
    return bits


def all_homed(s) -> bool:
    joints = s.joints
    return joints > 0 and all(s.homed[i] for i in range(joints))


def any_homing(s) -> bool:
    return any(s.joint[i]["homing"] for i in range(s.joints))


def work_offset_name(index: int) -> str:
    names = ["G53", "G54", "G55", "G56", "G57", "G58", "G59", "G59.1", "G59.2", "G59.3"]
    return names[index] if 0 <= index < len(names) else ""


def load_probe_settings(lc, ini_path: Optional[str]) -> ProbeSettings:
    if not ini_path:
        raise SystemExit("INI_FILE_NAME is not set: start znc-pendant from the machine's HAL file")
    try:
        ini = lc.ini(ini_path)
    except lc.error as exc:
        raise SystemExit(f"cannot open INI file {ini_path!r}: {exc}") from exc
    settings = read_probe_settings(ini)
    log.info("probe settings from %s: %s", ini_path, settings)
    return settings


def read_probe_settings(ini) -> ProbeSettings:
    def get(name: str, default: float) -> float:
        value = ini.find("PROBE", name)
        try:
            return float(value) if value is not None else default
        except ValueError:
            log.warning("[PROBE]%s is not a number: %r", name, value)
            return default

    return ProbeSettings(
        along_mm=get("ALONG", DEFAULT_ALONG_MM),
        depth_mm=get("DEPTH", 0.0),
        step_out_mm=get("TOLERANCE", 0.0),
        max_seek_mm=get("MAX_SEEK", 0.0),
        cal_touches=int(get("CAL_TOUCHES", 0)),
    )

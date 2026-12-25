from __future__ import annotations

import re
from typing import Dict, Optional, Sequence

from .machine import ProbeSettings
from .protocol import (
    PARAM_COUNT,
    PROBE_TOOL,
    PROBE_ZERO_FLAG,
    Action,
    ProbeTarget,
    SpindleDir,
)

AXES = "XYZ"
LIFT = re.compile(r"\bG53(?![\d.]).*?Z\s*([-+]?(?:\d+\.?\d*|\.\d+))", re.IGNORECASE)

DEFAULT_COMMANDS: Dict[Action, str] = {
    Action.ZERO_AXIS: "G10 L20 P0 {axis}0",
    Action.ZERO_ALL: "G10 L20 P0 X0 Y0 Z0",
    Action.GOTO_XY0: "G0 X0 Y0",
    Action.SAFE_Z: "G53 G0 Z0",
    Action.LOAD_PROBE: f"M6 T{PROBE_TOOL}",
    Action.UNLOAD_PROBE: "M6 T0",
    Action.CLEAR_ROTATION: "G10 L2 P0 R0",
}

BUILT_IN = {
    Action.HOME_ALL: "home all",
    Action.RESUME: "resume",
    Action.POWER_ON: "power on",
    Action.POWER_OFF: "power off",
    Action.START: "start the program",
    Action.HOLD: "hold",
    Action.STOP: "stop",
}
SPINDLE_NAMES = {
    SpindleDir.OFF: "spindle off",
    SpindleDir.CW: "spindle CW",
    SpindleDir.CCW: "spindle CCW",
}

PROBE_MEASURE = 0
PROBE_ZERO = 1

INSIDE = ProbeTarget.IN_BACK_LEFT
GRID = int(INSIDE)
BOSS, HOLE = ProbeTarget.BOSS, ProbeTarget.HOLE
WEB_X, WEB_Y = ProbeTarget.WEB_X, ProbeTarget.WEB_Y
SLOT_X, SLOT_Y = ProbeTarget.SLOT_X, ProbeTarget.SLOT_Y
ANGLE_FRONT, ANGLE_RIGHT = ProbeTarget.ANGLE_FRONT, ProbeTarget.ANGLE_RIGHT
CALIBRATE = ProbeTarget.CALIBRATE
TARGET_COUNT = len(ProbeTarget)

PROBE_CORNERS = {
    ProbeTarget.FRONT_LEFT: 0,
    ProbeTarget.BACK_LEFT: 1,
    ProbeTarget.BACK_RIGHT: 2,
    ProbeTarget.FRONT_RIGHT: 3,
}
PROBE_FACES = {
    ProbeTarget.LEFT: ("x", -1),
    ProbeTarget.RIGHT: ("x", 1),
    ProbeTarget.BACK: ("y", 1),
    ProbeTarget.FRONT: ("y", -1),
}
ANGLE_POINTS = range(2, 21)
RUNOUT_ANGLES = range(2, 37)


def lift_height(text: str) -> Optional[float]:
    match = LIFT.search(text)
    return float(match.group(1)) if match else None


def probe_arg(target: int, mode: int) -> int:
    return (target & ~PROBE_ZERO_FLAG) | (PROBE_ZERO_FLAG if mode == PROBE_ZERO else 0)


def mm(value: float) -> str:
    return f"{value:.3f}".rstrip("0").rstrip(".")


def um(value: int) -> str:
    return mm(value / 1000.0)


def call(name: str, *args) -> str:
    return f"o<{name}> call " + " ".join(f"[{a}]" for a in args)


def grid_command(target: int, report: int, p, probe: ProbeSettings) -> Optional[str]:
    inside = target >= INSIDE
    cell = target % GRID
    if p[0] < 0 or p[1] < 0:
        return None
    if cell in PROBE_CORNERS:
        along = um(p[0]) if p[0] else mm(probe.along_mm)
        name = "probe_corner_in" if inside else "probe_corner"
        return call(name, PROBE_CORNERS[cell], along, um(p[1]), report)
    if cell in PROBE_FACES:
        step = p[0] / 1000.0 if p[0] else probe.step_out_mm
        if step <= 0:
            return None
        axis, sign = PROBE_FACES[cell]
        if inside:
            sign = -sign
        return call(f"probe_{axis}", mm(sign * step), um(p[1]), report)
    return call("probe_z", 0, report)


def feature_command(target: int, report: int, p) -> Optional[str]:
    if target in (BOSS, HOLE):
        if min(p[0], p[1], p[2]) < 0 or (target == BOSS and p[0] == 0):
            return None
        name = "probe_boss" if target == BOSS else "probe_hole"
        return call(name, um(p[0]), um(p[1]), um(p[2]), report)
    if min(p[0], p[1]) < 0:
        return None
    if target in (WEB_X, WEB_Y):
        if p[0] == 0:
            return None
        return call("probe_web", target - WEB_X, um(p[0]), um(p[1]), report)
    return call("probe_slot", target - SLOT_X, um(p[0]), um(p[1]), report)


def angle_command(target: int, report: int, p) -> Optional[str]:
    if p[0] < 0 or p[1] < 0 or p[2] == 0 or (p[3] and p[3] not in ANGLE_POINTS):
        return None
    return call("probe_angle", target - ANGLE_FRONT, um(p[0]), um(p[1]), um(p[2]), p[3], report)


def calibration_command(target: int, p) -> Optional[str]:
    if p[0] <= 0 or min(p[1], p[2], p[3]) < 0:
        return None
    if target == CALIBRATE:
        return call("probe_calibrate", um(p[0]), um(p[1]), p[2])
    if p[1] and p[1] not in RUNOUT_ANGLES:
        return None
    return call("probe_runout", um(p[0]), p[1], um(p[2]), p[3])


def probe_command(
    arg: int, probe: ProbeSettings, params: Optional[Sequence[int]] = None
) -> Optional[str]:
    target = arg & ~PROBE_ZERO_FLAG
    report = 0 if arg & PROBE_ZERO_FLAG else 1
    p = list(params or [0] * PARAM_COUNT)
    if target < INSIDE + GRID:
        return grid_command(target, report, p, probe)
    if target <= SLOT_Y:
        return feature_command(target, report, p)
    if target <= ANGLE_RIGHT:
        return angle_command(target, report, p)
    if target < TARGET_COUNT:
        return calibration_command(target, p)
    return None


def render(
    commands: Dict[Action, str],
    action: Action,
    arg: int,
    probe: Optional[ProbeSettings] = None,
    params: Optional[Sequence[int]] = None,
) -> Optional[str]:
    if action in BUILT_IN:
        return BUILT_IN[action]
    if action == Action.PROBE:
        return probe_command(arg, probe or ProbeSettings(), params)
    if action == Action.SPINDLE:
        return SPINDLE_NAMES.get(arg)
    template = commands.get(action)
    if template is None:
        return None
    if action == Action.ZERO_AXIS:
        if arg >= len(AXES):
            return None
        return template.format(axis=AXES[arg])
    return template


def parse_overrides(items) -> Dict[Action, str]:
    commands = dict(DEFAULT_COMMANDS)
    for item in items or []:
        name, _, text = item.partition("=")
        action = Action[name.strip().upper()]
        if action not in DEFAULT_COMMANDS:
            raise SystemExit(f"--command {action.name}: only MDI requests can be changed")
        if action == Action.SAFE_Z and lift_height(text) is None:
            raise SystemExit("--command SAFE_Z: must be a G53 move with a Z value")
        commands[action] = text.strip()
    return commands

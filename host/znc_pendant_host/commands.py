from __future__ import annotations

from typing import Dict, Optional

from .machine import ProbeSettings
from .protocol import Action

AXES = "XYZ"

DEFAULT_COMMANDS: Dict[Action, str] = {
    Action.ZERO_AXIS: "G10 L20 P0 {axis}0",
    Action.ZERO_ALL: "G10 L20 P0 X0 Y0 Z0",
    Action.GOTO_XY0: "G0 X0 Y0",
    Action.SAFE_Z: "G53 G0 Z0",
    Action.LOAD_PROBE: "M6 T99",
}

BUILT_IN = {Action.HOME_ALL: "home all", Action.RESUME: "resume"}

PROBE_MEASURE = 0
PROBE_ZERO = 1

PROBE_CORNERS = {6: 0, 0: 1, 2: 2, 8: 3}
PROBE_FACES = {3: ("x", -1), 5: ("x", 1), 1: ("y", 1), 7: ("y", -1)}
PROBE_TOP = 4


def probe_arg(target: int, mode: int) -> int:
    return (target & 0x0F) | ((mode & 0x0F) << 4)


def mm(value: float) -> str:
    return f"{value:.3f}".rstrip("0").rstrip(".")


def probe_command(target: int, mode: int, probe: ProbeSettings) -> Optional[str]:
    if mode not in (PROBE_MEASURE, PROBE_ZERO):
        return None
    report = 1 if mode == PROBE_MEASURE else 0
    if target in PROBE_CORNERS:
        corner = PROBE_CORNERS[target]
        return f"o<probe_corner> call [{corner}] [{mm(probe.along_mm)}] [0] [{report}]"
    if target in PROBE_FACES:
        if probe.step_out_mm <= 0:
            return None
        axis, sign = PROBE_FACES[target]
        return f"o<probe_{axis}> call [{mm(sign * probe.step_out_mm)}] [0] [{report}]"
    if target == PROBE_TOP:
        return f"o<probe_z> call [0] [{report}]"
    return None


def render(
    commands: Dict[Action, str],
    action: Action,
    arg: int,
    probe: Optional[ProbeSettings] = None,
) -> Optional[str]:
    if action in BUILT_IN:
        return BUILT_IN[action]
    if action == Action.PROBE:
        return probe_command(arg & 0x0F, arg >> 4, probe or ProbeSettings())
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
        commands[action] = text.strip()
    return commands

from __future__ import annotations

from typing import Dict, Optional

from .protocol import Action

AXES = "XYZ"

DEFAULT_COMMANDS: Dict[Action, str] = {
    Action.ZERO_AXIS: "G10 L20 P0 {axis}0",
    Action.ZERO_ALL: "G10 L20 P0 X0 Y0 Z0",
    Action.GOTO_XY0: "G0 X0 Y0",
    Action.SAFE_Z: "G53 G0 Z0",
    Action.LOAD_PROBE: "M6 T99",
    Action.PROBE: "o<znc_probe> call [{target}] [{mode}]",
}


def probe_arg(target: int, mode: int) -> int:
    return (target & 0x0F) | ((mode & 0x0F) << 4)


BUILT_IN = {Action.HOME_ALL: "home all", Action.RESUME: "resume"}


def render(commands: Dict[Action, str], action: Action, arg: int) -> Optional[str]:
    if action in BUILT_IN:
        return BUILT_IN[action]
    template = commands.get(action)
    if template is None:
        return None
    if action == Action.ZERO_AXIS:
        if arg >= len(AXES):
            return None
        return template.format(axis=AXES[arg])
    if action == Action.PROBE:
        target, mode = arg & 0x0F, arg >> 4
        if target > 8 or mode > 1:
            return None
        return template.format(target=target, mode=mode)
    return template


def parse_overrides(items) -> Dict[Action, str]:
    commands = dict(DEFAULT_COMMANDS)
    for item in items or []:
        name, _, text = item.partition("=")
        commands[Action[name.strip().upper()]] = text.strip()
    return commands

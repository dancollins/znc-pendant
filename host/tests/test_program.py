from types import SimpleNamespace

import pytest

from znc_pendant_host.linuxcnc_backend import (
    SPINDLE_WAIT_S,
    WAIT_SLICE_S,
    LinuxCNCMachine,
    SpindleWait,
    read_at_speed_input,
)
from znc_pendant_host.protocol import Action, HostFrame, Result, SpindleDir, State
from znc_pendant_host.sim_backend import SPINDLE_UP_S, SimMachine

from .test_component import rig, run

__all__ = ["rig"]

AT_SPEED = 4


def ini(value):
    def find(section, key):
        return value if (section, key) == ("SPINDLE_DRIVE", "AT_SPEED") else None

    return SimpleNamespace(find=find)


def waiting(**changes):
    values = dict(
        din=[0] * 64, spindle=[{"enabled": 1, "direction": 1}], queue=1, current_vel=0.0,
        paused=False, task_paused=0, feedrate=1.0,
    )
    return SimpleNamespace(**{**values, **changes})


def at_speed():
    din = [0] * 64
    din[AT_SPEED] = 1
    return din


def watch(wait, stat, seconds, start=0.0, held=False):
    steps = int(round(seconds / 0.02))
    return [wait.update(stat, lambda: held, start + i * 0.02) for i in range(steps + 1)]


def test_wait_shows_after_a_delay_and_clears_at_once():
    wait = SpindleWait(AT_SPEED)
    seen = watch(wait, waiting(), 1.0)
    assert seen.index(True) * 0.02 == pytest.approx(SPINDLE_WAIT_S, abs=0.021)
    assert all(seen[seen.index(True) :])
    assert wait.update(waiting(din=at_speed()), lambda: False, 1.1) is False
    assert not any(watch(wait, waiting(), SPINDLE_WAIT_S - 0.05, start=1.2))


@pytest.mark.parametrize(
    "changes",
    [
        dict(din=at_speed()),
        dict(spindle=[{"enabled": 0, "direction": 0}]),
        dict(spindle=[]),
        dict(queue=0),
        dict(current_vel=0.1),
        dict(paused=True),
        dict(task_paused=1),
        dict(feedrate=0.0),
    ],
    ids=["at speed", "off", "no spindle", "no move", "moving", "paused", "task paused", "feed 0"],
)
def test_other_stops_are_not_a_wait(changes):
    assert not any(watch(SpindleWait(AT_SPEED), waiting(**changes), 2.0))


def test_feed_hold_is_not_a_wait():
    assert not any(watch(SpindleWait(AT_SPEED), waiting(), 2.0, held=True))


def test_quick_spindle_start_does_not_flash():
    wait = SpindleWait(AT_SPEED)
    assert not any(watch(wait, waiting(), 0.4))
    assert not any(watch(wait, waiting(din=at_speed(), current_vel=8.0), 1.0, start=0.42))


@pytest.mark.parametrize(
    "value, number",
    [
        ("4", 4),
        (" 4 ", 4),
        ("0", 0),
        (None, None),
        ("", None),
        ("x", None),
        ("64", None),
        ("-1", None),
    ],
)
def test_input_number_comes_from_the_ini(value, number):
    assert read_at_speed_input(ini(value)) == number


def test_missing_key_turns_it_off():
    wait = SpindleWait(read_at_speed_input(ini(None)))
    assert not any(watch(wait, SimpleNamespace(), 2.0))


def test_wait_is_a_live_flag():
    host = HostFrame(state=State.MDI, spindle_wait=True, spindle_dir=SpindleDir.CW)
    back = HostFrame.unpack(host.pack(7)[3:])
    assert (back.state, back.spindle_wait, back.spindle_dir) == (
        State.MDI, True, SpindleDir.CW,
    )


def press(rig, action, deadman):
    pendant = rig[2]
    pendant.state.deadman = deadman
    run(rig, 0.05)
    pendant.press(action)
    run(rig, 0.1)
    return pendant.host.action_result


def test_start_hold_resume_stop(rig):
    pendant = rig[2]
    run(rig, 0.1)
    assert press(rig, Action.START, True) == Result.DONE
    assert (pendant.host.state, pendant.host.spindle_wait) == (State.RUN, True)
    run(rig, SPINDLE_UP_S)
    assert (pendant.host.state, pendant.host.spindle_wait) == (State.RUN, False)
    assert press(rig, Action.HOLD, False) == Result.DONE
    assert pendant.host.state == State.HOLD
    assert press(rig, Action.RESUME, True) == Result.DONE
    assert pendant.host.state == State.RUN
    assert press(rig, Action.STOP, False) == Result.DONE
    assert pendant.host.state == State.IDLE


@pytest.mark.parametrize("action", [Action.START, Action.RESUME])
def test_starting_motion_needs_the_deadman(rig, action):
    run(rig, 0.1)
    assert press(rig, action, False) == Result.REJECTED
    assert rig[2].host.state == State.IDLE


def test_requests_during_a_program_are_busy(rig):
    run(rig, 0.1)
    press(rig, Action.START, True)
    for action in (Action.START, Action.SAFE_Z, Action.SPINDLE, Action.PROBE):
        assert press(rig, action, True) == Result.BUSY
    assert rig[3].mdi_log == []


def test_stop_cancels_a_tool_change(rig):
    run(rig, 0.1)
    press(rig, Action.LOAD_PROBE, True)
    change = rig[2].host.action_ack
    assert press(rig, Action.STOP, False) == Result.DONE
    assert rig[3].result(change) == Result.FAILED
    assert (rig[2].host.state, rig[2].host.tool) == (State.IDLE, 1)


def test_start_needs_homing():
    machine = SimMachine(homed=False)
    machine.start_program(1)
    assert machine.result(1) == Result.REJECTED


def test_old_stop_is_not_acted_on_when_the_link_returns(rig):
    clock, comp, pendant, machine, host_end, pendant_end = rig
    run(rig, 0.1)
    press(rig, Action.START, True)
    pendant_end.drop = True
    run(rig, 0.3)
    pendant.press(Action.STOP)
    pendant_end.drop = False
    run(rig, 0.2)
    assert pendant.host.action_result == Result.REJECTED
    assert pendant.host.state == State.RUN


def test_waits_for_linuxcnc_in_short_slices():
    asked = []
    answers = [-1, -1, 1]

    def wait_complete(timeout):
        asked.append(timeout)
        return answers[len(asked) - 1]

    machine = object.__new__(LinuxCNCMachine)
    machine._cmd = SimpleNamespace(wait_complete=wait_complete)
    assert machine._wait(1.0) == 1
    assert asked == [WAIT_SLICE_S] * 3

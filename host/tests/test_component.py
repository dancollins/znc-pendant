import struct

import pytest

from znc_pendant_host.commands import probe_arg
from znc_pendant_host.component import Component
from znc_pendant_host.emulator import PendantEmulator
from znc_pendant_host.protocol import (
    LINK_TIMEOUT_S,
    Action,
    MessageKind,
    Page,
    Result,
    State,
    wrap_s32,
)
from znc_pendant_host.linuxcnc_backend import parse_message, tool_prompt
from znc_pendant_host.machine import Message, fill_ini
from znc_pendant_host.sim_backend import PROBE_ERROR, SimMachine

from .fakes import Clock, link


@pytest.fixture
def rig():
    clock = Clock()
    host_end, pendant_end = link()
    machine = SimMachine(clock=clock, homed=True)
    comp = Component(host_end, machine, clock=clock)
    pendant = PendantEmulator(pendant_end, first_action_id=40000)
    return clock, comp, pendant, machine, host_end, pendant_end


def run(rig, seconds, dt=0.005):
    clock, comp, pendant = rig[0], rig[1], rig[2]
    for _ in range(int(round(seconds / dt))):
        pendant.step(clock())
        comp.step()
        clock.advance(dt)


def test_link_comes_up_and_host_frames_flow(rig):
    run(rig, 0.2)
    comp, pendant = rig[1], rig[2]
    assert comp.link_ok
    assert pendant.host is not None
    assert pendant.host.state == State.IDLE
    assert pendant.host.pos_um == [123456, -20500, 5000]
    assert pendant.host_frames == 10


def test_first_count_is_baseline_not_motion(rig):
    rig[2].state.jog_count = 5000
    rig[2].state.deadman = True
    run(rig, 0.2)
    assert rig[1].counts == 0


def test_counts_follow_pendant_and_survive_dropped_frames(rig):
    pendant, pendant_end = rig[2], rig[5]
    pendant.state.deadman = True
    run(rig, 0.05)
    for i in range(300):
        pendant.state.jog_count += 1
        pendant_end.drop = i % 3 == 0
        run(rig, 0.005)
    pendant_end.drop = False
    run(rig, 0.05)
    assert rig[1].counts == 300


def test_counts_wrap_around_s32(rig):
    pendant = rig[2]
    pendant.state.deadman = True
    pendant.state.jog_count = 0x7FFFFFFF - 2
    run(rig, 0.05)
    pendant.state.jog_count = wrap_s32(0x7FFFFFFF + 5)
    run(rig, 0.05)
    assert rig[1].counts == 7


def test_jog_moves_sim_machine_and_stops_when_wheel_stops(rig):
    pendant, machine = rig[2], rig[4]
    pendant.state.deadman = True
    pendant.state.axis = 0
    pendant.state.step = 2
    run(rig, 0.05)
    for _ in range(100):
        pendant.state.jog_count += 10
        run(rig, 0.01)
    run(rig, 0.2)
    moved = pendant.host.pos_um[0] - 123456
    assert 0 < moved < 1000 * 1000
    before = pendant.host.pos_um[0]
    run(rig, 0.5)
    assert pendant.host.pos_um[0] == before
    assert pendant.host.state == State.IDLE


def test_no_jog_without_deadman(rig):
    pendant = rig[2]
    run(rig, 0.05)
    pendant.state.jog_count += 50
    run(rig, 0.2)
    assert pendant.host.pos_um[0] == 123456


def test_no_jog_off_jog_page(rig):
    pendant = rig[2]
    pendant.state.deadman = True
    pendant.state.jog_page = False
    run(rig, 0.05)
    pendant.state.jog_count += 50
    run(rig, 0.2)
    assert pendant.host.pos_um[0] == 123456


def test_link_loss_disables_jog_and_rebaselines(rig):
    clock, comp, pendant, machine, host_end, pendant_end = rig
    pendant.state.deadman = True
    run(rig, 0.05)
    pendant_end.drop = True
    run(rig, LINK_TIMEOUT_S + 0.05)
    assert not comp.link_ok
    assert not machine.link_ok
    pendant.state.jog_count += 1000
    pendant_end.drop = False
    run(rig, 0.1)
    assert comp.link_ok
    assert comp.counts == 0


def test_action_runs_once_and_is_acked(rig):
    pendant, machine = rig[2], rig[3]
    pendant.state.deadman = True
    rid = pendant.press(Action.ZERO_AXIS, 0)
    run(rig, 0.3)
    assert machine.mdi_log == ["G10 L20 P0 X0"]
    assert pendant.host.action_ack == rid
    assert pendant.host.action_result == Result.DONE
    assert pendant.state.action_id == 0
    assert pendant.host.pos_um[0] == 0


def test_action_survives_lost_frames(rig):
    pendant, machine, pendant_end = rig[2], rig[3], rig[5]
    pendant.state.deadman = True
    pendant.press(Action.SAFE_Z)
    pendant_end.drop = True
    run(rig, 0.03)
    pendant_end.drop = False
    run(rig, 0.2)
    assert machine.mdi_log == ["G53 G0 Z0"]


def test_action_rejected_without_deadman(rig):
    pendant, machine = rig[2], rig[3]
    rid = pendant.press(Action.GOTO_XY0)
    run(rig, 0.2)
    assert machine.mdi_log == []
    assert pendant.host.action_ack == rid
    assert pendant.host.action_result == Result.REJECTED


def test_newer_press_replaces_unacked(rig):
    pendant, machine, host_end = rig[2], rig[3], rig[4]
    pendant.state.deadman = True
    host_end.drop = True
    pendant.press(Action.ZERO_AXIS, 1)
    run(rig, 0.05)
    pendant.press(Action.ZERO_ALL)
    host_end.drop = False
    run(rig, 0.2)
    assert machine.mdi_log == ["G10 L20 P0 Y0", "G10 L20 P0 X0 Y0 Z0"]


def test_probe_command_render(rig):
    pendant, machine = rig[2], rig[3]
    pendant.state.deadman = True
    run(rig, 0.1)
    pendant.press(Action.PROBE, probe_arg(6, 1))
    run(rig, 0.2)
    assert machine.mdi_log == ["o<probe_corner> call [0] [5] [0] [0]"]
    assert pendant.host.state == State.PROBE


@pytest.mark.parametrize(
    "target,mode,text",
    [
        (0, 0, "o<probe_corner> call [1] [2.5] [0] [1]"),
        (2, 1, "o<probe_corner> call [2] [2.5] [0] [0]"),
        (6, 1, "o<probe_corner> call [0] [2.5] [0] [0]"),
        (8, 0, "o<probe_corner> call [3] [2.5] [0] [1]"),
        (3, 1, "o<probe_x> call [-7.25] [0] [0]"),
        (5, 0, "o<probe_x> call [7.25] [0] [1]"),
        (1, 1, "o<probe_y> call [7.25] [0] [0]"),
        (7, 0, "o<probe_y> call [-7.25] [0] [1]"),
        (4, 1, "o<probe_z> call [0] [0]"),
        (4, 0, "o<probe_z> call [0] [1]"),
    ],
)
def test_probe_commands_follow_the_user_routines(target, mode, text):
    from znc_pendant_host.commands import probe_command
    from znc_pendant_host.machine import ProbeSettings

    probe = ProbeSettings(along_mm=2.5, depth_mm=5, step_out_mm=7.25, max_seek_mm=10)
    assert probe_command(target, mode, probe) == text


def test_face_probe_refused_without_step_out():
    from znc_pendant_host.commands import probe_command
    from znc_pendant_host.machine import ProbeSettings

    assert probe_command(3, 1, ProbeSettings(along_mm=5)) is None
    assert probe_command(4, 1, ProbeSettings()) == "o<probe_z> call [0] [0]"


def test_probe_override_refused():
    from znc_pendant_host.commands import parse_overrides

    with pytest.raises(SystemExit):
        parse_overrides(["PROBE=o<x> call"])
    assert parse_overrides(["SAFE_Z=G53 G0 Z-5"])[Action.SAFE_Z] == "G53 G0 Z-5"


def test_bad_probe_arg_rejected(rig):
    pendant, machine = rig[2], rig[3]
    pendant.state.deadman = True
    pendant.press(Action.PROBE, probe_arg(12, 0))
    run(rig, 0.2)
    assert machine.mdi_log == []
    assert pendant.host.action_result == Result.REJECTED


def test_host_skips_when_tx_full_without_queueing(rig):
    host_end, pendant = rig[4], rig[2]
    host_end.full = True
    run(rig, 0.2)
    assert rig[1].frames_out == 0
    assert rig[1].frames_skipped == 10
    host_end.full = False
    run(rig, 0.03)
    assert pendant.host_frames <= 2


def test_heartbeat_toggles_every_step(rig):
    run(rig, 0.1)
    assert rig[3].heartbeats == 20


def test_slow_pages_rotate(rig):
    clock, comp, pendant, machine = rig[0], rig[1], rig[2], rig[3]
    machine._program = True
    pages = {}
    for _ in range(10):
        run(rig, 0.02)
        pages[pendant.host.page] = pendant.host.page_data.rstrip(b"\x00")
    assert pages[0] == b"sim.ngc"
    assert pages[2] == b"G54"
    assert pages[1].startswith(b"G1 X")


def test_probe_page_sends_settings(rig):
    pendant = rig[2]
    pages = {}
    for _ in range(10):
        run(rig, 0.02)
        pages[pendant.host.page] = pendant.host.page_data
    assert struct.unpack_from("<4H", pages[Page.PROBE]) == (500, 500, 500, 1000)


def test_read_probe_settings_from_ini():
    from znc_pendant_host.linuxcnc_backend import read_probe_settings

    class Ini:
        def find(self, section, name):
            return {"DEPTH": "3", "MAX_SEEK": "10", "TOLERANCE": "x"}.get(name)

    s = read_probe_settings(Ini())
    assert (s.along_mm, s.depth_mm, s.step_out_mm, s.max_seek_mm) == (5.0, 3.0, 0.0, 10.0)


def test_load_probe_settings_exits_when_ini_missing():
    from znc_pendant_host.linuxcnc_backend import load_probe_settings

    class Ini:
        def find(self, section, name):
            return {"DEPTH": "3"}.get(name)

    class FakeLinuxCNC:
        class error(Exception):
            pass

        @classmethod
        def ini(cls, path):
            if path != "/cfg/printnc.ini":
                raise cls.error("inifile.open() failed")
            return Ini()

    assert load_probe_settings(FakeLinuxCNC, "/cfg/printnc.ini").depth_mm == 3.0
    with pytest.raises(SystemExit, match="printnc.ini"):
        load_probe_settings(FakeLinuxCNC, "printnc.ini")
    with pytest.raises(SystemExit, match="INI_FILE_NAME"):
        load_probe_settings(FakeLinuxCNC, None)


def test_late_result_reaches_pendant_after_ack(rig):
    comp, pendant, machine = rig[1], rig[2], rig[3]
    pendant.state.deadman = True
    run(rig, 0.1)
    real_mdi = machine.mdi
    machine.mdi = lambda request_id, text: None
    rid = pendant.press(Action.ZERO_ALL)
    run(rig, 0.1)
    assert pendant.host.action_ack == rid
    assert pendant.state.action_id == 0
    assert pendant.host.action_result == Result.PENDING
    real_mdi(rid, "G0 X0 Y0")
    run(rig, 0.1)
    assert pendant.host.action_result == Result.DONE


def test_home_all_then_jog(rig):
    clock, comp, pendant, machine = rig[0], rig[1], rig[2], rig[3]
    machine._homed = False
    pendant.state.deadman = True
    pendant.state.jog_page = True
    run(rig, 0.1)
    assert pendant.host.homed is False
    pendant.press(Action.ZERO_ALL)
    run(rig, 0.1)
    assert pendant.host.action_result == Result.REJECTED
    pendant.press(Action.HOME_ALL)
    run(rig, 0.1)
    assert pendant.host.state == State.HOMING
    assert pendant.host.homed is False
    run(rig, 1.6)
    assert pendant.host.homed is True
    assert pendant.host.action_result == Result.DONE


def test_tool_change_pauses_until_resume(rig):
    comp, pendant, machine = rig[1], rig[2], rig[3]
    pendant.state.deadman = True
    run(rig, 0.1)
    pendant.press(Action.LOAD_PROBE)
    run(rig, 0.1)
    load_id = pendant.host.action_ack
    assert pendant.host.state == State.HOLD
    assert pendant.host.action_result == Result.PENDING
    pendant.press(Action.RESUME)
    run(rig, 0.1)
    assert pendant.host.action_ack != load_id
    assert pendant.host.action_result == Result.DONE
    assert machine.result(load_id) == Result.DONE
    run(rig, 0.5)
    assert pendant.host.state == State.IDLE
    assert pendant.host.tool == 99


def test_resume_rejected_when_not_paused(rig):
    pendant = rig[2]
    pendant.state.deadman = True
    run(rig, 0.1)
    pendant.press(Action.RESUME)
    run(rig, 0.1)
    assert pendant.host.action_result == Result.REJECTED


def test_jog_stops_at_soft_limit_and_reports_it(rig):
    comp, pendant, machine = rig[1], rig[2], rig[3]
    pendant.state.deadman = True
    pendant.state.jog_page = True
    pendant.state.axis = 2
    pendant.state.step = 2
    run(rig, 0.05)
    for _ in range(80):
        pendant.state.jog_count += 1
        run(rig, 0.05)
    run(rig, 0.2)
    assert machine._machine_mm[2] == pytest.approx(0.001)
    assert pendant.host.limits == 1 << 5


def test_mdi_beyond_soft_limit_fails(rig):
    machine = rig[3]
    machine._offset_mm[0] = 50.0
    machine.mdi(7, "G0 X0 Y0")
    assert machine.result(7) == Result.FAILED
    assert machine._machine_mm[0] == pytest.approx(-180.0)


def collect_pages(rig, seconds=0.3):
    pages = {}
    for _ in range(int(round(seconds / 0.02))):
        run(rig, 0.02)
        pages[rig[2].host.page] = rig[2].host.page_data
    return pages


def page_message(pages):
    parts = [pages[p] for p in (Page.MESSAGE_0, Page.MESSAGE_1, Page.MESSAGE_2)]
    if not all(parts) or len({p[0] for p in parts}) != 1:
        return None
    text = b"".join(p[2:] for p in parts).rstrip(b"\x00").decode()
    return parts[0][0], MessageKind(parts[0][1]), text


def test_tool_change_prompts_for_the_tool(rig):
    pendant = rig[2]
    pendant.state.deadman = True
    run(rig, 0.1)
    pendant.press(Action.LOAD_PROBE)
    pages = collect_pages(rig)
    assert pages[Page.PROMPT].rstrip(b"\x00") == b"Load tool 99"
    pendant.press(Action.RESUME)
    run(rig, 0.5)
    assert collect_pages(rig)[Page.PROMPT].rstrip(b"\x00") == b""


def test_sim_tool_change_loads_any_tool(rig):
    machine = rig[3]
    machine.mdi(5, "T3 M6")
    assert machine.status().prompt == "Load tool 3"
    machine.resume(6)
    assert machine.status().tool == 3


@pytest.mark.parametrize(
    "target, mode, text, work",
    [
        (4, 0, "probe_z: surface at Z3.000", None),
        (4, 1, "probe_z: Z0 set, was Z3.000", (123.456, -20.5, 2.0)),
        (6, 1, "probe_corner: X0 Y0 set, was X122.456 Y-21.500", (1.0, 1.0, 5.0)),
        (5, 0, "probe_x: face at X124.456", None),
        (7, 1, "probe_y: Y0 set, was Y-21.500", (123.456, 1.0, 5.0)),
    ],
)
def test_sim_probe_just_works(rig, target, mode, text, work):
    clock, pendant, machine = rig[0], rig[2], rig[3]
    pendant.state.deadman = True
    machine._tool = 99
    run(rig, 0.1)
    pendant.press(Action.PROBE, probe_arg(target, mode))
    run(rig, 0.1)
    assert pendant.host.state == State.PROBE
    assert pendant.host.action_result == Result.DONE
    run(rig, 1.6)
    message = page_message(collect_pages(rig))
    assert message is not None and message[1:] == (MessageKind.INFO, text)
    if work is not None:
        assert machine.status().pos_mm == pytest.approx(list(work))


def test_sim_probe_error_option():
    clock = Clock()
    machine = SimMachine(clock=clock, homed=True, probe_error=True)
    machine.mdi(9, "o<probe_z> call [0] [1]")
    clock.advance(2.0)
    assert machine.messages() == [Message(MessageKind.ERROR, "probe: no contact within 10 mm")]
    assert "[PROBE]MAX_SEEK" in PROBE_ERROR


def test_message_ids_change_and_errors_are_not_hidden_by_info(rig):
    clock, comp = rig[0], rig[1]
    comp._post(Message(MessageKind.ERROR, "probe: no contact"), clock())
    comp._post(Message(MessageKind.INFO, "Abort Parameter is 10"), clock() + 0.1)
    first = page_message(collect_pages(rig))
    assert first[1:] == (MessageKind.ERROR, "probe: no contact")
    comp._post(Message(MessageKind.INFO, "probe_z: surface at Z1.000"), clock() + 3.0)
    second = page_message(collect_pages(rig))
    assert second[0] != first[0]
    assert second[2] == "probe_z: surface at Z1.000"


def test_message_long_text_is_split_and_old_messages_expire(rig):
    clock, comp = rig[0], rig[1]
    text = "probe_corner: X0 Y0 set at the corner, was X20.000 Y20.000; rotation 0.000 deg"
    comp._post(Message(MessageKind.INFO, text), clock())
    assert page_message(collect_pages(rig))[2] == text
    clock.advance(61.0)
    pages = collect_pages(rig)
    assert pages[Page.MESSAGE_0] == bytes(32)


class FakeLinuxCNC:
    NML_ERROR = 1
    OPERATOR_ERROR = 11
    OPERATOR_DISPLAY = 13


class FakeTool:
    def __init__(self, tool_id):
        self.id = tool_id


class FakeStat:
    def __init__(self, pocket, in_spindle):
        self.pocket_prepped = pocket
        self.tool_in_spindle = in_spindle
        self.tool_table = [FakeTool(0), FakeTool(1), FakeTool(99)]


def test_forwarded_messages_parse():
    lc = FakeLinuxCNC()
    assert parse_message(lc, b"11  probe: no contact") == Message(
        MessageKind.ERROR, "probe: no contact"
    )
    assert parse_message(lc, b"13 probe_z: surface at Z1.000") == Message(
        MessageKind.INFO, "probe_z: surface at Z1.000"
    )
    assert parse_message(lc, b"junk") is None


def test_tool_prompt_names_the_prepared_tool():
    assert tool_prompt(FakeStat(2, 1)) == "Load tool 99"
    assert tool_prompt(FakeStat(2, 99)) == ""
    assert tool_prompt(FakeStat(-1, 1)) == ""


def test_ini_references_become_values():
    ini = {
        ("PROBE", "MAX_SEEK"): "10 ",
        ("PROBE", "RELEASE"): "3",
        ("PROBE", "MAX_SPREAD"): "0.01",
        ("PROBE", "TOUCHES"): "1",
    }
    find = lambda section, key: ini.get((section, key))
    assert fill_ini("probe: no contact within [PROBE]MAX_SEEK", find) == (
        "probe: no contact within 10 mm"
    )
    assert fill_ini("spread more than [PROBE]MAX_SPREAD, twice", find) == (
        "spread more than 0.01 mm, twice"
    )
    assert fill_ini("[PROBE]TOUCHES touches, [PROBE]RELEASE, [PROBE]NOPE", find) == (
        "1 touches, 3 mm, [PROBE]NOPE"
    )

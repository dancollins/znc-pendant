import json
import logging

import pytest

from znc_pendant_host.component import Component
from znc_pendant_host.definition import UNKNOWN, Versions
from znc_pendant_host.emulator import PendantEmulator
from znc_pendant_host.protocol import (
    HEADER,
    TYPES,
    Action,
    HostFrame,
    OtherProtocol,
    PendantFrame,
    StreamDecoder,
    VersionFrame,
    frame,
)
from znc_pendant_host.sim_backend import SimMachine
from znc_pendant_host.status_file import StatusFile, status_path

from .fakes import Clock, link


def pair(host_protocol, pendant_protocol, status=None):
    clock = Clock()
    host_end, pendant_end = link()
    machine = SimMachine(clock=clock, homed=True)
    comp = Component(host_end, machine, host_protocol, clock=clock, status=status)
    pendant = PendantEmulator(pendant_end, pendant_protocol)
    return clock, comp, pendant, machine, pendant_end


def run(rig, seconds, talk=True):
    clock, comp, pendant = rig[:3]
    for _ in range(int(round(seconds / 0.005))):
        if talk:
            pendant.step(clock())
        comp.step()
        clock.advance(0.005)


@pytest.mark.parametrize("host,pendant", [(2, 1), (1, 2), (0, 3), (3, 0), (0, 0)])
def test_mismatch_does_nothing_and_both_sides_know(host, pendant):
    rig = pair(host, pendant)
    clock, comp, emulator, machine, pendant_end = rig
    emulator.state.deadman = True
    start = list(machine._machine_mm)
    emulator.press(Action.ZERO_ALL)
    for _ in range(20):
        emulator.state.jog_count += 1
        run(rig, 0.02)
    pendant_end.write_if_free(frame(VersionFrame("49185c5", pendant).pack()))
    run(rig, 0.05)
    assert comp.link_ok is False
    assert comp.frames_in == 0
    assert machine.mdi_log == []
    assert machine._machine_mm == start
    assert machine.link_ok is False
    assert comp.pendant_version == "49185c5"
    assert comp.pendant_protocol == pendant
    assert emulator.host is None
    assert emulator.host_protocol == host
    run(rig, 0.2, talk=False)
    assert comp.pendant_version is None
    assert comp.pendant_protocol is None


@pytest.mark.parametrize(
    "host,pendant,advice",
    [
        (2, 1, "update the pendant"),
        (1, 2, "update the host"),
        (2, 0, "update the pendant"),
        (0, 2, "install a host"),
    ],
)
def test_mismatch_is_logged_once(host, pendant, advice, caplog):
    rig = pair(host, pendant)
    with caplog.at_level(logging.INFO, logger="znc_pendant"):
        run(rig, 0.5)
    lines = [r.getMessage() for r in caplog.records if "not talking" in r.getMessage()]
    assert len(lines) == 1
    assert advice in lines[0]


@pytest.mark.parametrize("name,frame_class", [("pendant", PendantFrame), ("host", HostFrame)])
def test_other_protocol_of_another_length_is_recognised(name, frame_class):
    for body in (b"", b"\x01", bytes(range(1, 100))):
        data = frame(HEADER.pack(TYPES[name], 9) + body)
        assert list(StreamDecoder(8).feed(data)) == [OtherProtocol(TYPES[name], 9)]
        d = StreamDecoder(9)
        assert list(d.feed(data)) == []
        assert d.bad == 1


def test_frames_from_before_versions_are_ignored():
    d = StreamDecoder(1)
    assert list(d.feed(frame(b"\x11" + bytes(32)) + frame(b"\x21" + bytes(74)))) == []
    assert d.bad == 2


def test_status_file_follows_the_pendant(tmp_path):
    path = tmp_path / "znc-pendant.json"
    status = StatusFile(path, Versions("abc1234", 4))
    rig = pair(4, 3, status)
    run(rig, 0.1)
    assert json.loads(path.read_text()) == {
        "host_version": "abc1234",
        "host_protocol": 4,
        "link": False,
        "pendant_version": None,
        "pendant_protocol": 3,
    }
    written = path.stat().st_mtime_ns
    inode = path.stat().st_ino
    run(rig, 0.1)
    assert (path.stat().st_mtime_ns, path.stat().st_ino) == (written, inode)
    run(rig, 0.2, talk=False)
    assert json.loads(path.read_text())["pendant_protocol"] is None
    status.remove()
    status.remove()
    assert list(tmp_path.iterdir()) == []


def test_status_file_shows_a_working_link(tmp_path):
    path = tmp_path / "znc-pendant.json"
    rig = pair(4, 4, StatusFile(path, Versions("abc1234", 4)))
    run(rig, 0.1)
    rig[4].write_if_free(frame(VersionFrame("49185c5", 4).pack()))
    run(rig, 0.1)
    data = json.loads(path.read_text())
    assert (data["link"], data["pendant_version"], data["pendant_protocol"]) == (
        True, "49185c5", 4,
    )


def test_status_file_unknown_versions_are_null(tmp_path):
    path = tmp_path / "znc-pendant.json"
    run(pair(0, 0, StatusFile(path, Versions(UNKNOWN, 0))), 0.1)
    assert set(json.loads(path.read_text()).values()) == {None, False}


def test_status_file_failure_does_not_stop_the_loop(tmp_path):
    status = StatusFile(tmp_path / "missing" / "znc-pendant.json", Versions("a", 4))
    rig = pair(4, 4, status)
    run(rig, 0.1)
    assert rig[1].link_ok
    status.remove()


def test_status_path_needs_a_runtime_dir(monkeypatch, tmp_path):
    monkeypatch.delenv("XDG_RUNTIME_DIR", raising=False)
    assert status_path() is None
    monkeypatch.setenv("XDG_RUNTIME_DIR", str(tmp_path))
    assert status_path() == tmp_path / "znc-pendant.json"

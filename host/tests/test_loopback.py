import os
import time

import pytest

serial = pytest.importorskip("serial")

from znc_pendant_host.component import Component
from znc_pendant_host.emulator import PendantEmulator
from znc_pendant_host.protocol import Action, Result
from znc_pendant_host.sim_backend import SimMachine
from znc_pendant_host.transport import SerialTransport, Transport

from .fakes import PROTOCOL


class FdTransport(Transport):
    def __init__(self, fd: int) -> None:
        self.fd = fd
        os.set_blocking(fd, False)

    def read_available(self) -> bytes:
        try:
            return os.read(self.fd, 4096)
        except BlockingIOError:
            return b""

    def write_if_free(self, data: bytes) -> bool:
        try:
            return os.write(self.fd, data) == len(data)
        except BlockingIOError:
            return False


def test_pty_loopback():
    import tty

    master, slave = os.openpty()
    tty.setraw(master)
    tty.setraw(slave)
    host = SerialTransport(os.ttyname(slave))
    machine = SimMachine(homed=True)
    comp = Component(host, machine, PROTOCOL)
    pendant = PendantEmulator(FdTransport(master), PROTOCOL, first_action_id=777)
    pendant.state.deadman = True
    try:
        end = time.monotonic() + 0.3
        while time.monotonic() < end:
            pendant.step(time.monotonic())
            comp.step()
            time.sleep(0.002)
        rid = pendant.press(Action.ZERO_ALL)
        for _ in range(40):
            pendant.state.jog_count += 1
            for _ in range(5):
                pendant.step(time.monotonic())
                comp.step()
                time.sleep(0.002)
        end = time.monotonic() + 0.2
        while time.monotonic() < end:
            pendant.step(time.monotonic())
            comp.step()
            time.sleep(0.002)
        assert comp.link_ok
        assert comp.counts == 40
        assert machine.mdi_log == ["G10 L20 P0 X0 Y0 Z0"]
        assert pendant.host.action_ack == rid
        assert pendant.host.action_result == Result.DONE
        assert comp.bad_frames == 0
    finally:
        host.close()
        os.close(master)


def raw_pty():
    import tty

    master, slave = os.openpty()
    tty.setraw(master)
    tty.setraw(slave)
    return master, slave


def drive(comp, pendant, seconds):
    longest = 0.0
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if pendant is not None:
            pendant.step(time.monotonic())
        start = time.monotonic()
        comp.step()
        longest = max(longest, time.monotonic() - start)
        time.sleep(0.002)
    return longest


def test_starts_unplugged_and_survives_replugging(tmp_path):
    path = tmp_path / "pendant"
    host = SerialTransport(str(path), retry_s=0.05)
    comp = Component(host, SimMachine(homed=True), PROTOCOL)
    try:
        assert drive(comp, None, 0.2) < 0.05
        assert not host.is_open
        for _ in range(3):
            master, slave = raw_pty()
            path.symlink_to(os.ttyname(slave))
            pendant = PendantEmulator(FdTransport(master), PROTOCOL)
            assert drive(comp, pendant, 0.4) < 0.05
            assert comp.link_ok
            path.unlink()
            os.close(slave)
            os.close(master)
            assert drive(comp, None, 0.3) < 0.05
            assert not host.is_open
            assert not comp.link_ok
    finally:
        host.close()

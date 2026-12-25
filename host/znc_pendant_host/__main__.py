from __future__ import annotations

import argparse
import logging
import signal
import sys

from .commands import parse_overrides
from .component import Component
from .definition import UNKNOWN_PROTOCOL, versions
from .status_file import StatusFile, status_path
from .transport import SerialTransport

log = logging.getLogger("znc_pendant")


def main() -> None:
    p = argparse.ArgumentParser(prog="znc_pendant_host")
    p.add_argument("--port", default="/dev/ttyUSB0")
    p.add_argument("--backend", choices=["linuxcnc", "sim"], default="linuxcnc")
    p.add_argument("--name", default="znc-pendant")
    p.add_argument("--sim-program", action="store_true")
    p.add_argument("--sim-probe-error", action="store_true")
    p.add_argument("--command", action="append", metavar="ACTION=MDI")
    p.add_argument("-v", "--verbose", action="store_true")
    a = p.parse_args()

    logging.basicConfig(
        level=logging.DEBUG if a.verbose else logging.INFO,
        format="%(asctime)s %(name)s %(levelname)s %(message)s",
    )

    host = versions()
    if host.protocol == UNKNOWN_PROTOCOL:
        log.error("protocol version unknown, no pendant will connect: %s", host.problem)
    else:
        log.info("host %s, protocol %d", host.software, host.protocol)
    path = status_path()
    status = StatusFile(path, host) if path is not None else None

    if a.backend == "linuxcnc":
        from .linuxcnc_backend import LinuxCNCMachine

        machine = LinuxCNCMachine(a.name)
    else:
        from .sim_backend import SimMachine

        machine = SimMachine(
            program=a.sim_program, probe_error=a.sim_probe_error, powered=a.sim_program
        )

    transport = SerialTransport(a.port)
    component = Component(
        transport,
        machine,
        host.protocol,
        commands=parse_overrides(a.command),
        status=status,
    )
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    try:
        component.run()
    except KeyboardInterrupt:
        pass
    finally:
        if status is not None:
            status.remove()
        transport.close()
        machine.close()


if __name__ == "__main__":
    main()

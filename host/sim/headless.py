import sys
import time

import linuxcnc


def wait_until(predicate, timeout=30.0):
    stat = linuxcnc.stat()
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        try:
            stat.poll()
            if predicate(stat):
                return stat
        except linuxcnc.error:
            pass
        time.sleep(0.1)
    raise SystemExit("headless: timed out waiting for LinuxCNC")


def main():
    cmd = linuxcnc.command()
    wait_until(lambda s: True)
    cmd.state(linuxcnc.STATE_ESTOP_RESET)
    cmd.state(linuxcnc.STATE_ON)
    wait_until(lambda s: s.task_state == linuxcnc.STATE_ON)
    cmd.mode(linuxcnc.MODE_MANUAL)
    cmd.wait_complete()
    cmd.teleop_enable(0)
    cmd.wait_complete()
    cmd.home(-1)
    wait_until(lambda s: all(s.homed[i] for i in range(3)))
    cmd.teleop_enable(1)
    cmd.wait_complete()
    print("headless: machine on, homed, teleop", flush=True)
    while True:
        time.sleep(1)


if __name__ == "__main__":
    sys.exit(main())

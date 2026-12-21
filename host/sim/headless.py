import os
import sys
import time

import linuxcnc

AXISRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "axis", "znc_axisrc.py")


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
    print("headless: machine on, not homed", flush=True)
    rc = {"e": linuxcnc.error_channel()}
    with open(AXISRC, encoding="utf-8") as f:
        exec(compile(f.read(), AXISRC, "exec"), rc)
    while True:
        message = rc["e"].poll()
        while message:
            print(f"headless: message {message[0]}: {message[1].strip()}", flush=True)
            message = rc["e"].poll()
        time.sleep(0.2)


if __name__ == "__main__":
    sys.exit(main())

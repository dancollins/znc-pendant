from __future__ import annotations

import logging
import threading
from abc import ABC, abstractmethod

from .protocol import BAUD

log = logging.getLogger("znc_pendant")

RETRY_S = 0.5
CLOSE_WAIT_S = 1.0


class Transport(ABC):
    @abstractmethod
    def read_available(self) -> bytes:
        ...

    @abstractmethod
    def write_if_free(self, data: bytes) -> bool:
        ...

    def close(self) -> None:
        pass


def open_serial(port: str, baud: int):
    import serial

    s = serial.Serial()
    s.port = port
    s.baudrate = baud
    s.timeout = 0
    s.write_timeout = 0
    s.dtr = True
    s.rts = True
    s.open()
    try:
        s.rts = False
        s.dtr = False
    except OSError:
        pass
    return s


class SerialTransport(Transport):
    MAX_OUT_WAITING = 64

    def __init__(self, port: str, baud: int = BAUD, retry_s: float = RETRY_S) -> None:
        self._path = port
        self._baud = baud
        self._retry_s = retry_s
        self._port = None
        self._dead = None
        self._stop = threading.Event()
        self._worker = threading.Thread(target=self._keep_open, daemon=True)
        self._worker.start()

    @property
    def is_open(self) -> bool:
        return self._port is not None

    def read_available(self) -> bytes:
        port = self._port
        if port is None:
            return b""
        try:
            waiting = port.in_waiting
            return port.read(waiting) if waiting else b""
        except OSError as e:
            self._drop(port, e)
            return b""

    def write_if_free(self, data: bytes) -> bool:
        port = self._port
        if port is None:
            return False
        try:
            if port.out_waiting > self.MAX_OUT_WAITING:
                return False
            return port.write(data) == len(data)
        except OSError as e:
            self._drop(port, e)
            return False

    def close(self) -> None:
        self._stop.set()
        self._worker.join(CLOSE_WAIT_S)
        port, self._port = self._port, None
        if port is not None:
            port.close()

    def _drop(self, port, error: OSError) -> None:
        log.warning("serial port lost: %s", error)
        self._dead = port
        self._port = None

    def _keep_open(self) -> None:
        reported = False
        while not self._stop.is_set():
            self._close_dead()
            if self._port is None:
                try:
                    self._port = open_serial(self._path, self._baud)
                    log.info("serial port open: %s", self._path)
                    reported = False
                except OSError as e:
                    if not reported:
                        log.warning("waiting for the pendant: %s", e)
                    reported = True
            self._stop.wait(self._retry_s)
        self._close_dead()

    def _close_dead(self) -> None:
        dead, self._dead = self._dead, None
        if dead is None:
            return
        try:
            dead.close()
        except OSError:
            pass

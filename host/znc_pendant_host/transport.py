from __future__ import annotations

from abc import ABC, abstractmethod

from .protocol import BAUD


class Transport(ABC):
    @abstractmethod
    def read_available(self) -> bytes:
        ...

    @abstractmethod
    def write_if_free(self, data: bytes) -> bool:
        ...

    def close(self) -> None:
        pass


class SerialTransport(Transport):
    MAX_OUT_WAITING = 64

    def __init__(self, port: str, baud: int = BAUD) -> None:
        import serial

        self._port = serial.Serial()
        self._port.port = port
        self._port.baudrate = baud
        self._port.timeout = 0
        self._port.write_timeout = 0
        self._port.dtr = True
        self._port.rts = True
        self._port.open()
        try:
            self._port.rts = False
            self._port.dtr = False
        except OSError:
            pass

    def read_available(self) -> bytes:
        waiting = self._port.in_waiting
        return self._port.read(waiting) if waiting else b""

    def write_if_free(self, data: bytes) -> bool:
        try:
            if self._port.out_waiting > self.MAX_OUT_WAITING:
                return False
        except OSError:
            pass
        try:
            return self._port.write(data) == len(data)
        except Exception:
            return False

    def close(self) -> None:
        self._port.close()

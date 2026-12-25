from znc_pendant_host.transport import Transport

PROTOCOL = 7


class Clock:
    def __init__(self) -> None:
        self.now = 100.0

    def __call__(self) -> float:
        return self.now

    def advance(self, dt: float) -> None:
        self.now += dt


class Pipe:
    def __init__(self) -> None:
        self.data = bytearray()


class PipeEnd(Transport):
    def __init__(self, rx: Pipe, tx: Pipe) -> None:
        self.rx = rx
        self.tx = tx
        self.drop = False
        self.corrupt = False
        self.full = False

    def read_available(self) -> bytes:
        data = bytes(self.rx.data)
        self.rx.data.clear()
        return data

    def write_if_free(self, data: bytes) -> bool:
        if self.full:
            return False
        if self.drop:
            return True
        if self.corrupt:
            data = data[:3] + bytes([data[3] ^ 0x40]) + data[4:]
        self.tx.data += data
        return True


def link():
    a, b = Pipe(), Pipe()
    return PipeEnd(a, b), PipeEnd(b, a)

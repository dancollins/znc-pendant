import socket

ZNC_MESSAGE_ADDR = ("127.0.0.1", 47661)


class ZncMessageForwarder:
    def __init__(self, channel):
        self._channel = channel
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._sock.setblocking(False)

    def poll(self):
        message = self._channel.poll()
        if message:
            kind, text = message
            try:
                self._sock.sendto(f"{kind} {text}".encode("utf-8", "replace"), ZNC_MESSAGE_ADDR)
            except OSError:
                pass
        return message


if "e" in globals() and not isinstance(globals()["e"], ZncMessageForwarder):
    e = ZncMessageForwarder(globals()["e"])

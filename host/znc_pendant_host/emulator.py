from __future__ import annotations

from typing import List, Optional

from .component import EPSILON_S, next_deadline
from .protocol import (
    PARAM_COUNT,
    PENDANT_PERIOD_S,
    Action,
    HostFrame,
    OtherProtocol,
    PendantFrame,
    StreamDecoder,
    frame,
)
from .transport import Transport


class PendantEmulator:
    def __init__(
        self, transport: Transport, protocol: int, first_action_id: int = 1
    ) -> None:
        self.transport = transport
        self.state = PendantFrame(jog_page=True)
        self.host: Optional[HostFrame] = None
        self.host_frames = 0
        self._decoder = StreamDecoder(protocol)
        self._protocol = protocol
        self.host_protocol: Optional[int] = None
        self._next_id = first_action_id
        self._next_tx: Optional[float] = None

    def press(self, action: Action, arg: int = 0, params: Optional[List[int]] = None) -> int:
        self.state.action_id = self._next_id
        self.state.action = action
        self.state.arg = arg
        self.state.params = list(params or [0] * PARAM_COUNT)
        self._next_id = self._next_id % 0xFFFF + 1
        return self.state.action_id

    def step(self, now: float) -> None:
        for decoded in self._decoder.feed(self.transport.read_available()):
            if isinstance(decoded, HostFrame):
                self.host = decoded
                self.host_protocol = self._protocol
                self.host_frames += 1
                if decoded.action_ack == self.state.action_id:
                    self.state.action_id = 0
                    self.state.action = Action.NONE
                    self.state.arg = 0
            elif isinstance(decoded, OtherProtocol) and not decoded.from_pendant:
                self.host_protocol = decoded.protocol
        if self._next_tx is None or now >= self._next_tx - EPSILON_S:
            self._next_tx = next_deadline(self._next_tx, now, PENDANT_PERIOD_S)
            if self.transport.write_if_free(frame(self.state.pack(self._protocol))):
                self.state.seq = (self.state.seq + 1) & 0xFF

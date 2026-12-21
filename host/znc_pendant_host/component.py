from __future__ import annotations

import logging
import struct
import time
from typing import Callable, Dict, Optional

from .commands import DEFAULT_COMMANDS, render
from .machine import Machine, Message, ProbeSettings, Status
from .protocol import (
    HOST_PERIOD_S,
    LINK_TIMEOUT_S,
    MESSAGE_CHUNK,
    MESSAGE_MAX,
    PAGE_COUNT,
    STEPS_MM,
    Action,
    HostFrame,
    MessageKind,
    Page,
    PendantFrame,
    Result,
    StreamDecoder,
    frame,
    jog_delta,
    wrap_s32,
)
from .transport import Transport

log = logging.getLogger("znc_pendant")

LOOP_S = 0.005
EPSILON_S = 1e-6
MESSAGE_TTL_S = 60.0
ERROR_HOLD_S = 2.0


class Component:
    def __init__(
        self,
        transport: Transport,
        machine: Machine,
        clock: Callable[[], float] = time.monotonic,
        commands: Optional[Dict[Action, str]] = None,
    ) -> None:
        self._transport = transport
        self._machine = machine
        self._clock = clock
        self._commands = commands or dict(DEFAULT_COMMANDS)
        self._decoder = StreamDecoder()
        self._last_rx: Optional[float] = None
        self._next_tx: Optional[float] = None
        self._pendant: Optional[PendantFrame] = None
        self._last_count: Optional[int] = None
        self._counts = 0
        self._handled_id = 0
        self._handled_result = Result.PENDING
        self._seq = 0
        self._page = 0
        self._probe = ProbeSettings()
        self._message: Optional[Message] = None
        self._message_id = 0
        self._message_at = 0.0
        self.frames_in = 0
        self.frames_out = 0
        self.frames_skipped = 0
        self.link_ok = False

    @property
    def counts(self) -> int:
        return self._counts

    @property
    def bad_frames(self) -> int:
        return self._decoder.bad

    def step(self) -> None:
        now = self._clock()
        newest = self._receive()
        if newest is not None:
            self._last_rx = now
            if not self.link_ok:
                log.info("link up")
                self._last_count = None
            self._pendant = newest

        link_ok = self._last_rx is not None and now - self._last_rx < LINK_TIMEOUT_S
        if self.link_ok and not link_ok:
            log.warning("link lost")
        self.link_ok = link_ok

        self._update_jog(newest)
        if newest is not None:
            self._update_action(newest)
        if self._handled_id != 0 and self._handled_result == Result.PENDING:
            self._handled_result = self._machine.result(self._handled_id)
        self._machine.heartbeat()
        for message in self._machine.messages():
            self._post(message, now)
        if self._message is not None and now - self._message_at > MESSAGE_TTL_S:
            self._message = None

        if self._next_tx is None or now >= self._next_tx - EPSILON_S:
            self._next_tx = next_deadline(self._next_tx, now, HOST_PERIOD_S)
            self._send()

    def run(self) -> None:
        while True:
            self.step()
            time.sleep(LOOP_S)

    @property
    def message(self) -> Optional[Message]:
        return self._message

    def _post(self, message: Message, now: float) -> None:
        held = (
            self._message is not None
            and self._message.kind == MessageKind.ERROR
            and now - self._message_at < ERROR_HOLD_S
        )
        if held and message.kind != MessageKind.ERROR:
            log.info("message not shown, an error is showing: %s", message.text)
            return
        log.info("message %s: %s", message.kind.name.lower(), message.text)
        self._message = message
        self._message_at = now
        self._message_id = self._message_id % 0xFF + 1

    def _receive(self) -> Optional[PendantFrame]:
        newest = None
        for decoded in self._decoder.feed(self._transport.read_available()):
            if isinstance(decoded, PendantFrame):
                newest = decoded
                self.frames_in += 1
        return newest

    def _update_jog(self, newest: Optional[PendantFrame]) -> None:
        p = self._pendant
        if not self.link_ok or p is None:
            self._last_count = None
            self._machine.set_link(False, False)
            self._machine.set_jog(self._counts, STEPS_MM[1], 0, False)
            return
        if newest is not None:
            if self._last_count is not None:
                self._counts = wrap_s32(
                    self._counts + jog_delta(newest.jog_count, self._last_count)
                )
            self._last_count = newest.jog_count
        enabled = p.deadman and p.jog_page and p.axis < 3 and p.step < len(STEPS_MM)
        scale = STEPS_MM[p.step] if p.step < len(STEPS_MM) else STEPS_MM[0]
        self._machine.set_link(True, p.deadman)
        self._machine.set_jog(self._counts, scale, min(p.axis, 2), enabled)

    def _update_action(self, p: PendantFrame) -> None:
        if p.action_id == 0 or p.action == Action.NONE:
            return
        if p.action_id == self._handled_id:
            return
        self._handled_id = p.action_id
        text = render(self._commands, p.action, p.arg, self._probe)
        if not p.deadman:
            log.info("request %d rejected: dead-man released", p.action_id)
            self._handled_result = Result.REJECTED
        elif text is None:
            log.warning("request %d rejected: bad action %r arg %d", p.action_id, p.action, p.arg)
            self._handled_result = Result.REJECTED
        elif p.action == Action.HOME_ALL:
            log.info("request %d: home all", p.action_id)
            self._machine.home_all(p.action_id)
            self._handled_result = self._machine.result(p.action_id)
        elif p.action == Action.RESUME:
            log.info("request %d: resume", p.action_id)
            self._machine.resume(p.action_id)
            self._handled_result = self._machine.result(p.action_id)
        else:
            log.info("request %d: %s", p.action_id, text)
            self._machine.mdi(p.action_id, text)
            self._handled_result = self._machine.result(p.action_id)

    def _send(self) -> None:
        status = self._machine.status()
        self._probe = status.probe
        out = HostFrame(
            seq=self._seq,
            state=status.state,
            pos_um=[int(round(v * 1000.0)) for v in status.pos_mm],
            action_ack=self._handled_id,
            action_result=self._handled_result,
            line=status.line,
            lines=status.lines,
            feed_override=status.feed_override,
            spindle_override=status.spindle_override,
            spindle_rpm=status.spindle_rpm,
            feed=status.feed,
            tool=status.tool,
            run_time=status.run_time,
            limits=status.limits,
            homed=status.homed,
            page=self._page,
            page_data=self._page_bytes(status),
        )
        if self._transport.write_if_free(frame(out.pack())):
            self.frames_out += 1
            self._seq = (self._seq + 1) & 0xFF
            self._page = (self._page + 1) % PAGE_COUNT
        else:
            self.frames_skipped += 1


    def _page_bytes(self, status: Status) -> bytes:
        if self._page < Page.MESSAGE_0:
            return page_bytes(status, self._page)
        return message_bytes(self._message_id, self._message, self._page - Page.MESSAGE_0)


def message_bytes(message_id: int, message: Optional[Message], part: int) -> bytes:
    if message is None:
        return b""
    text = message.text.encode("utf-8", "replace")[:MESSAGE_MAX]
    chunk = text[part * MESSAGE_CHUNK : (part + 1) * MESSAGE_CHUNK]
    return bytes((message_id, message.kind)) + chunk


def page_text(status: Status, page: int) -> str:
    if page == Page.FILE:
        return status.file.rsplit("/", 1)[-1]
    if page == Page.LINE_TEXT:
        return status.line_text.strip()
    if page == Page.WORK_OFFSET:
        return status.work_offset
    if page == Page.PROMPT:
        return status.prompt
    return ""


def page_bytes(status: Status, page: int) -> bytes:
    if page == Page.PROBE:
        p = status.probe
        values = (p.along_mm, p.depth_mm, p.step_out_mm, p.max_seek_mm)
        return struct.pack("<4H", *(to_cmm(v) for v in values))
    return page_text(status, page).encode("utf-8", "replace")


def to_cmm(mm: float) -> int:
    return max(0, min(0xFFFF, int(round(mm * 100))))


def next_deadline(previous: Optional[float], now: float, period: float) -> float:
    if previous is None:
        return now + period
    deadline = previous + period
    return deadline if deadline > now else now + period

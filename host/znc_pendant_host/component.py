from __future__ import annotations

import logging
import time
from typing import Callable, Dict, Optional

from .commands import DEFAULT_COMMANDS, render
from .definition import UNKNOWN_PROTOCOL
from .machine import Machine, Message, ProbeSettings, Status
from .protocol import (
    HOST_PERIOD_S,
    LINK_TIMEOUT_S,
    MESSAGE_CHUNK,
    MESSAGE_MAX,
    PAGE_COUNT,
    PAGES,
    PROBE_TOOL,
    STEPS_MM,
    Action,
    HostFrame,
    MessageKind,
    OtherProtocol,
    Page,
    PendantFrame,
    Result,
    SpindleDir,
    StreamDecoder,
    VersionFrame,
    clamp_u16,
    frame,
    jog_delta,
    protocols_match,
    wrap_s32,
)
from .status_file import StatusFile
from .transport import Transport

log = logging.getLogger("znc_pendant")

LOOP_S = 0.005
EPSILON_S = 1e-6
MESSAGE_TTL_S = 60.0
ERROR_HOLD_S = 2.0
SPINDLE_EDIT_PERIOD_S = 0.1

NO_DEADMAN = (Action.HOLD, Action.STOP)


class Component:
    def __init__(
        self,
        transport: Transport,
        machine: Machine,
        protocol: int,
        clock: Callable[[], float] = time.monotonic,
        commands: Optional[Dict[Action, str]] = None,
        status: Optional[StatusFile] = None,
    ) -> None:
        self._transport = transport
        self._machine = machine
        self._clock = clock
        self._commands = commands or dict(DEFAULT_COMMANDS)
        self._protocol = protocol
        self._status = status
        self._decoder = StreamDecoder(protocol)
        self._heard: Optional[float] = None
        self._refused: Optional[int] = None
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
        self._tool = 0
        self._message: Optional[Message] = None
        self._message_id = 0
        self._message_at = 0.0
        self._spindle_seen: Optional[tuple] = None
        self._spindle_rpm: Optional[int] = None
        self._spindle_override: Optional[int] = None
        self._spindle_next = 0.0
        self.frames_in = 0
        self.frames_out = 0
        self.frames_skipped = 0
        self.link_ok = False
        self.pendant_version: Optional[str] = None
        self.pendant_protocol: Optional[int] = None

    @property
    def counts(self) -> int:
        return self._counts

    @property
    def bad_frames(self) -> int:
        return self._decoder.bad

    def step(self) -> None:
        now = self._clock()
        newest = self._receive(now)
        if newest is not None:
            self._last_rx = now
            if not self.link_ok:
                log.info("link up")
                self._last_count = None
                self._spindle_seen = None
                self._spindle_rpm = None
                self._spindle_override = None
                self._refuse_stale(newest)
            self._pendant = newest

        link_ok = self._last_rx is not None and now - self._last_rx < LINK_TIMEOUT_S
        if self.link_ok and not link_ok:
            log.warning("link lost")
        self.link_ok = link_ok

        self._update_jog(newest)
        if newest is not None:
            self._update_spindle_edit(newest)
            self._update_action(newest)
        self._apply_spindle_edit(now)
        if self._handled_id != 0 and self._handled_result == Result.PENDING:
            self._handled_result = self._machine.result(self._handled_id)
        self._machine.heartbeat()
        for message in self._machine.messages():
            self._post(message, now)
        if self._message is not None and now - self._message_at > MESSAGE_TTL_S:
            self._message = None
        if self._status is not None:
            self._status.update(self.link_ok, self.pendant_version, self.pendant_protocol)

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

    def _receive(self, now: float) -> Optional[PendantFrame]:
        newest = None
        for decoded in self._decoder.feed(self._transport.read_available()):
            if isinstance(decoded, PendantFrame):
                newest = decoded
                self.frames_in += 1
                self._hear(self._protocol, now)
            elif isinstance(decoded, OtherProtocol) and decoded.from_pendant:
                self._hear(decoded.protocol, now)
            elif isinstance(decoded, VersionFrame):
                self._hear(decoded.protocol, now)
                if decoded.version != self.pendant_version:
                    self.pendant_version = decoded.version
                    log.info("pendant firmware %s", decoded.version)
        if self._heard is not None and now - self._heard >= LINK_TIMEOUT_S:
            self._heard = None
            self._refused = None
            self.pendant_version = None
            self.pendant_protocol = None
        return newest

    def _hear(self, protocol: int, now: float) -> None:
        self._heard = now
        self.pendant_protocol = protocol
        if protocols_match(self._protocol, protocol):
            self._refused = None
        elif protocol != self._refused:
            self._refused = protocol
            log.error("%s", mismatch_text(self._protocol, protocol))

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

    def _update_spindle_edit(self, p: PendantFrame) -> None:
        values = (p.spindle_rpm, p.spindle_override)
        seen, self._spindle_seen = self._spindle_seen, values
        if not (self.link_ok and p.deadman and p.spindle_edit):
            self._spindle_rpm = None
            self._spindle_override = None
            return
        if seen is None:
            return
        if values[0] != seen[0]:
            self._spindle_rpm = values[0]
        if values[1] != seen[1]:
            self._spindle_override = values[1]

    def _apply_spindle_edit(self, now: float) -> None:
        if now < self._spindle_next:
            return
        if self._spindle_rpm is None and self._spindle_override is None:
            return
        self._spindle_next = now + SPINDLE_EDIT_PERIOD_S
        if self._spindle_rpm is not None:
            log.info("spindle speed %d rpm", self._spindle_rpm)
            self._machine.spindle_speed(self._spindle_rpm)
            self._spindle_rpm = None
        if self._spindle_override is not None:
            log.info("spindle override %d%%", self._spindle_override)
            self._machine.spindle_override(self._spindle_override)
            self._spindle_override = None

    def _refuse_stale(self, p: PendantFrame) -> None:
        if p.action_id in (0, self._handled_id) or p.action == Action.NONE:
            return
        log.info("request %d rejected: made before the link came up", p.action_id)
        self._handled_id = p.action_id
        self._handled_result = Result.REJECTED

    def _update_action(self, p: PendantFrame) -> None:
        if p.action_id == 0 or p.action == Action.NONE:
            return
        if p.action_id == self._handled_id:
            return
        self._handled_id = p.action_id
        text = render(self._commands, p.action, p.arg, self._probe, p.params)
        if not p.deadman and p.action not in NO_DEADMAN:
            log.info("request %d rejected: dead-man released", p.action_id)
            self._handled_result = Result.REJECTED
        elif text is None:
            log.warning("request %d rejected: bad action %r arg %d", p.action_id, p.action, p.arg)
            self._handled_result = Result.REJECTED
        elif p.action == Action.GOTO_XY0 and not self._at_safe_z():
            log.info("request %d rejected: Z is below the safe height", p.action_id)
            self._handled_result = Result.REJECTED
        elif p.action == Action.UNLOAD_PROBE and self._tool != PROBE_TOOL:
            log.info("request %d rejected: the probe is not loaded", p.action_id)
            self._handled_result = Result.REJECTED
        elif p.action == Action.HOME_ALL:
            log.info("request %d: home all", p.action_id)
            self._machine.home_all(p.action_id)
            self._handled_result = self._machine.result(p.action_id)
        elif p.action == Action.RESUME:
            log.info("request %d: resume", p.action_id)
            self._machine.resume(p.action_id)
            self._handled_result = self._machine.result(p.action_id)
        elif p.action in (Action.START, Action.HOLD, Action.STOP):
            log.info("request %d: %s", p.action_id, text)
            run = {
                Action.START: self._machine.start_program,
                Action.HOLD: self._machine.hold,
                Action.STOP: self._machine.stop,
            }[p.action]
            run(p.action_id)
            self._handled_result = self._machine.result(p.action_id)
        elif p.action in (Action.POWER_ON, Action.POWER_OFF):
            log.info("request %d: %s", p.action_id, text)
            self._machine.power(p.action_id, p.action == Action.POWER_ON)
            self._handled_result = self._machine.result(p.action_id)
        elif p.action == Action.SPINDLE:
            log.info("request %d: %s at %d rpm", p.action_id, text, p.spindle_rpm)
            self._machine.spindle(p.action_id, SpindleDir(p.arg), p.spindle_rpm)
            self._handled_result = self._machine.result(p.action_id)
        else:
            log.info("request %d: %s", p.action_id, text)
            self._machine.mdi(p.action_id, text)
            self._handled_result = self._machine.result(p.action_id)

    def _at_safe_z(self) -> bool:
        return self._machine.z_at_or_above(self._commands[Action.SAFE_Z])

    def _send(self) -> None:
        status = self._machine.status()
        self._probe = status.probe
        self._tool = status.tool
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
            spindle_wait=status.spindle_wait,
            at_safe_z=status.homed and self._at_safe_z(),
            spindle_dir=status.spindle_dir,
            page=self._page,
            page_data=self._page_bytes(status),
        )
        if self._transport.write_if_free(frame(out.pack(self._protocol))):
            self.frames_out += 1
            self._seq = (self._seq + 1) & 0xFF
            self._page = (self._page + 1) % PAGE_COUNT
        else:
            self.frames_skipped += 1

    def _page_bytes(self, status: Status) -> bytes:
        if Page.MESSAGE_0 <= self._page <= Page.MESSAGE_2:
            return message_bytes(self._message_id, self._message, self._page - Page.MESSAGE_0)
        return page_bytes(status, self._page)


def mismatch_text(host: int, pendant: int) -> str:
    text = (
        f"not talking to the pendant: its protocol is {pendant or 'unknown'}, "
        f"the host's is {host or 'unknown'}; "
    )
    if host == UNKNOWN_PROTOCOL:
        return text + "install a host with a known version"
    if pendant == UNKNOWN_PROTOCOL or pendant < host:
        return text + "update the pendant"
    return text + "update the host"


def message_bytes(message_id: int, message: Optional[Message], part: int) -> bytes:
    if message is None:
        return b""
    text = message.text.encode("utf-8", "replace")[:MESSAGE_MAX]
    chunk = text[part * MESSAGE_CHUNK : (part + 1) * MESSAGE_CHUNK]
    return PAGES["message"].pack(id=message_id, kind=int(message.kind), text=chunk)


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
        return PAGES["probe"].pack(
            along_cmm=to_cmm(p.along_mm),
            depth_cmm=to_cmm(p.depth_mm),
            step_out_cmm=to_cmm(p.step_out_mm),
            max_seek_cmm=to_cmm(p.max_seek_mm),
            cal_touches=max(0, min(0xFF, int(p.cal_touches))),
            rotation_mdeg=int(round(status.rotation_deg * 1000)),
        )
    if page == Page.SPINDLE:
        sp = status.spindle
        return PAGES["spindle"].pack(
            min_rpm=clamp_u16(sp.min_rpm),
            max_rpm=clamp_u16(sp.max_rpm),
            default_rpm=clamp_u16(sp.default_rpm),
            min_override=clamp_u16(sp.min_override),
            max_override=clamp_u16(sp.max_override),
        )
    return page_text(status, page).encode("utf-8", "replace")


def to_cmm(mm: float) -> int:
    return max(0, min(0xFFFF, int(round(mm * 100))))


def next_deadline(previous: Optional[float], now: float, period: float) -> float:
    if previous is None:
        return now + period
    deadline = previous + period
    return deadline if deadline > now else now + period

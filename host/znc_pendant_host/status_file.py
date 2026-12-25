from __future__ import annotations

import json
import logging
import os
from pathlib import Path
from typing import Optional

from .definition import UNKNOWN, Versions

log = logging.getLogger("znc_pendant")

STATUS_NAME = "znc-pendant.json"


def status_path() -> Optional[Path]:
    folder = os.environ.get("XDG_RUNTIME_DIR")
    return Path(folder) / STATUS_NAME if folder else None


class StatusFile:
    def __init__(self, path: Path, host: Versions) -> None:
        self._path = path
        self._host = {
            "host_version": host.software if host.software != UNKNOWN else None,
            "host_protocol": host.protocol or None,
        }
        self._last: Optional[tuple] = None

    def update(self, link: bool, version: Optional[str], protocol: Optional[int]) -> None:
        state = (link, version, protocol or None)
        if state == self._last:
            return
        self._last = state
        data = {
            **self._host,
            "link": link,
            "pendant_version": version,
            "pendant_protocol": protocol or None,
        }
        part = self._path.with_name(self._path.name + ".part")
        try:
            part.write_text(json.dumps(data) + "\n", encoding="utf-8")
            os.replace(part, self._path)
        except OSError as exc:
            log.warning("cannot write %s: %s", self._path, exc)

    def remove(self) -> None:
        try:
            self._path.unlink(missing_ok=True)
        except OSError as exc:
            log.warning("cannot remove %s: %s", self._path, exc)

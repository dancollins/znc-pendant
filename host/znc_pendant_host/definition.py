from __future__ import annotations

import json
import re
import struct
import subprocess
import tomllib
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Tuple

ROOT = Path(__file__).resolve().parents[2]
PROTOCOL_FILE = "protocol/protocol.toml"
RELEASE_FILE = "release.json"
ROOT_COMMIT = "e2cc84fa5daee1c2f9b7a7997bd4501e1790a7be"
UNKNOWN = "unknown"
UNKNOWN_PROTOCOL = 0
MAX_PROTOCOL = 0xFFFF
GIT_TIMEOUT_S = 10.0

STRUCT_CODES = {"u8": "B", "u16": "H", "u32": "I", "s32": "i", "char": "s"}
FIELD_TYPE = re.compile(r"(\w+)(?:\[(\w+)\])?")


@dataclass(frozen=True)
class Field:
    name: str
    base: str
    count: Optional[int]
    doc: str

    @property
    def is_bytes(self) -> bool:
        return self.count is not None and self.base in ("char", "u8")

    @property
    def code(self) -> str:
        if self.is_bytes:
            return f"{self.count}s"
        return f"{self.count or ''}{STRUCT_CODES[self.base]}"

    @property
    def size(self) -> int:
        return struct.calcsize("<" + self.code)


class Definition:
    def __init__(self, path: Path) -> None:
        with open(path, "rb") as f:
            self.data = tomllib.load(f)
        self.link = self.data["link"]
        self.constants = {k: v["value"] for k, v in self.data["constants"].items()}
        self.jog_steps_um = self.data["jog"]["steps_um"]
        self.enums = {k: numbered(v["values"]) for k, v in self.data["enums"].items()}
        self.flags = {
            k: {name: 1 << bit for name, bit in numbered(v["bits"]).items()}
            for k, v in self.data["flags"].items()
        }
        frames = {k: v for k, v in self.data["frames"].items() if isinstance(v, dict)}
        self.frame_types = {k: v["type"] for k, v in frames.items()}
        self.frames = {k: self._fields(v) for k, v in frames.items()}
        self.pages = {k: self._fields(v) for k, v in self.data["pages"].items()}
        self._check()

    def _fields(self, table: dict) -> List[Field]:
        return [self._field(*f) for f in table["fields"]]

    def _field(self, name: str, kind: str, doc: str) -> Field:
        match = FIELD_TYPE.fullmatch(kind)
        if match is None or match.group(1) not in STRUCT_CODES:
            raise ValueError(f"{name}: bad type {kind}")
        base, count = match.groups()
        if count is not None:
            count = int(count) if count.isdigit() else self.constants[count]
        elif base == "char":
            raise ValueError(f"{name}: char needs a length")
        return Field(name, base, count, doc)

    def _check(self) -> None:
        if len(set(self.frame_types.values())) != len(self.frame_types):
            raise ValueError("two frames share a type")
        for name, fields in self.pages.items():
            if sum(f.size for f in fields) > self.constants["PAGE_SIZE"]:
                raise ValueError(f"page {name} is longer than PAGE_SIZE")


def numbered(rows: list) -> Dict[str, int]:
    out = {name: number for name, number, _ in rows}
    if len(out) != len(rows) or sorted(out.values()) != list(range(len(rows))):
        raise ValueError("names must be unique and numbers must run from 0")
    return out


DEFINITION = Definition(ROOT / PROTOCOL_FILE)


@dataclass(frozen=True)
class Versions:
    software: str
    protocol: int
    problem: str = ""


def git(root: Path, *args: str) -> Tuple[Optional[int], str]:
    try:
        done = subprocess.run(
            ["git", "-C", str(root), *args],
            stdin=subprocess.DEVNULL,
            capture_output=True,
            text=True,
            timeout=GIT_TIMEOUT_S,
            check=False,
        )
    except (OSError, subprocess.SubprocessError):
        return None, ""
    return done.returncode, done.stdout.strip()


def release_versions(path: Path) -> Versions:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
        software, protocol = data["version"], data["protocol"]
    except (OSError, ValueError, KeyError, TypeError) as exc:
        return Versions(UNKNOWN, UNKNOWN_PROTOCOL, f"cannot read {path}: {exc!r}")
    good = isinstance(software, str) and software and type(protocol) is int
    if not good or not 0 < protocol <= MAX_PROTOCOL:
        return Versions(UNKNOWN, UNKNOWN_PROTOCOL, f"{path} has no valid version and protocol")
    return Versions(software, protocol)


def git_software_version(root: Path) -> str:
    code, commit = git(root, "rev-parse", "--short=7", "HEAD")
    if code != 0 or not commit:
        return UNKNOWN
    dirty, _ = git(root, "diff", "--quiet", "HEAD", "--")
    return commit if dirty == 0 else commit + "+"


def git_protocol_version(root: Path, root_commit: str) -> Tuple[int, str]:
    code, head = git(root, "rev-parse", "--verify", "HEAD")
    if code is None:
        return UNKNOWN_PROTOCOL, "git is not installed or did not answer"
    if code != 0:
        return UNKNOWN_PROTOCOL, f"{root} is not a git checkout this user can read"
    if git(root, "rev-parse", "--is-shallow-repository") != (0, "false"):
        return UNKNOWN_PROTOCOL, "the git clone is shallow"
    if git(root, "merge-base", "--is-ancestor", root_commit, head)[0] != 0:
        return UNKNOWN_PROTOCOL, "HEAD does not descend from the project's first commit"
    code, count = git(root, "rev-list", "--count", head, "--", PROTOCOL_FILE)
    if code != 0 or not count.isdigit():
        return UNKNOWN_PROTOCOL, f"git cannot count the commits to {PROTOCOL_FILE}"
    if git(root, "cat-file", "-e", f"{head}:{PROTOCOL_FILE}")[0] != 0:
        return UNKNOWN_PROTOCOL, f"{PROTOCOL_FILE} is not committed"
    if git(root, "diff", "--quiet", head, "--", PROTOCOL_FILE)[0] != 0:
        return UNKNOWN_PROTOCOL, f"{PROTOCOL_FILE} has uncommitted changes"
    if not 0 < int(count) <= MAX_PROTOCOL:
        return UNKNOWN_PROTOCOL, f"{count} commits to {PROTOCOL_FILE} is out of range"
    return int(count), ""


def versions(root: Path = ROOT, root_commit: str = ROOT_COMMIT) -> Versions:
    release = root / RELEASE_FILE
    if release.exists():
        return release_versions(release)
    protocol, problem = git_protocol_version(root, root_commit)
    return Versions(git_software_version(root), protocol, problem)


def protocol_version(root: Path = ROOT) -> int:
    return versions(root).protocol


def software_version(root: Path = ROOT) -> str:
    return versions(root).software

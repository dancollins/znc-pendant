from __future__ import annotations

import argparse
import fcntl
import hashlib
import json
import os
import re
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import threading
import traceback
from contextlib import contextmanager
from pathlib import Path

FORMAT = 1
MANIFEST = "release.json"
FIRMWARE = "firmware/znc-pendant.bin"
REQUIRED = (
    "update.py",
    FIRMWARE,
    "host/bin/znc-pendant",
    "host/hal/znc-pendant.hal",
    "protocol/protocol.toml",
)
TOP_LEVEL = ("update.py", "firmware", "host", "protocol")
FLASH_ADDRESS = 0x1000
FLASH_BAUD = "460800"
FLASH_TIMEOUT_S = 600
MAX_PROTOCOL = 0xFFFF
IMAGE_MAGIC = b"\xe9"
HASH_SIZE = 32
BLOCK_OFFSET = 0xF000
BLOCK = struct.Struct("<8sHHI16s32s")
BLOCK_MAGIC = b"ZNC-FWID"
BLOCK_FORMAT = 1
BOARD = "cyd/esp32/procpu"
DEFAULT_ROOT = "~/.local/share/znc-pendant"
PROC = Path("/proc")
LINUXCNC_NAMES = ("milltask", "linuxcncsvr")
HOST_MODULE = "znc_pendant_host"

EXIT_OK = 0
EXIT_FAILED = 1
EXIT_BAD_RELEASE = 3
EXIT_NOT_READY = 4
EXIT_NO_ESPTOOL = 5
EXIT_MISMATCH = 6


class UpdateError(Exception):
    def __init__(self, message: str, code: int = EXIT_FAILED) -> None:
        super().__init__(message)
        self.code = code


class Reported(Exception):
    def __init__(self, code: int) -> None:
        super().__init__(code)
        self.code = code


def log(text: str) -> None:
    try:
        print(text, file=sys.stderr, flush=True)
    except OSError:
        sys.stderr = open(os.devnull, "w")


def emit(step: str, state: str, message: str, percent: int | None = None) -> None:
    line = json.dumps({"step": step, "state": state, "message": message, "percent": percent})
    try:
        print(line, flush=True)
    except OSError:
        sys.stdout = open(os.devnull, "w")


class Step:
    def __init__(self, name: str, message: str) -> None:
        self.name = name
        self.message = message

    def progress(self, message: str, percent: int | None = None) -> None:
        emit(self.name, "progress", message, percent)


@contextmanager
def step(name: str, message: str, code: int = EXIT_FAILED):
    current = Step(name, message)
    emit(name, "start", message)
    try:
        yield current
    except UpdateError as e:
        emit(name, "failed", str(e))
        raise Reported(e.code) from e
    except KeyboardInterrupt as e:
        emit(name, "failed", "Interrupted")
        raise Reported(code) from e
    except Exception as e:
        log(traceback.format_exc())
        emit(name, "failed", f"{type(e).__name__}: {e}")
        raise Reported(code) from e
    emit(name, "done", current.message)


def bad(message: str) -> UpdateError:
    return UpdateError(message, EXIT_BAD_RELEASE)


def text_field(raw: bytes, name: str) -> str:
    text = raw.rstrip(b"\0")
    if not re.fullmatch(rb"[!-~]+", text):
        raise bad(f"The firmware's version block has a bad {name}")
    return text.decode("ascii")


def firmware_info(image: bytes) -> tuple[int, str]:
    if image[:1] != IMAGE_MAGIC:
        raise bad("The firmware is not an ESP32 image")
    if len(image) < BLOCK_OFFSET + BLOCK.size + HASH_SIZE or len(image) % 4:
        raise bad("The firmware file has the wrong length")
    if hashlib.sha256(image[:-HASH_SIZE]).digest() != image[-HASH_SIZE:]:
        raise bad("The firmware file is damaged: its hash does not match")
    magic, layout, protocol, address, git, board = BLOCK.unpack_from(image, BLOCK_OFFSET)
    if magic != BLOCK_MAGIC:
        raise bad("The firmware has no version block")
    if layout != BLOCK_FORMAT:
        raise bad(f"Version block format {layout} is not supported, expected {BLOCK_FORMAT}")
    if address != FLASH_ADDRESS:
        raise bad(f"The firmware is for flash offset {address:#x}, expected {FLASH_ADDRESS:#x}")
    if text_field(board, "board") != BOARD:
        raise bad(f"The firmware is for {text_field(board, 'board')}, expected {BOARD}")
    return protocol, text_field(git, "version")


def unique_keys(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("duplicate keys")
    return result


def check_path(path: str) -> None:
    parts = path.split("/")
    if (
        not re.fullmatch(r"[A-Za-z0-9._+/-]+", path)
        or any(part in ("", ".", "..", "__pycache__") for part in parts)
        or parts[0] not in TOP_LEVEL
    ):
        raise bad(f"{MANIFEST} lists an unsafe or unexpected path: {path!r}")


def read_manifest(source: Path) -> dict:
    path = source / MANIFEST
    try:
        if not stat.S_ISREG(path.lstat().st_mode):
            raise bad(f"{MANIFEST} is not a regular file")
        data = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_keys)
    except FileNotFoundError:
        raise bad(f"{MANIFEST} is missing") from None
    except (ValueError, RecursionError) as e:
        raise bad(f"{MANIFEST} cannot be read: {e}") from e
    if not isinstance(data, dict) or type(data.get("format")) is not int:
        raise bad(f"{MANIFEST} has no format")
    if data["format"] != FORMAT:
        raise bad(f"Release format {data['format']} is not supported, expected {FORMAT}")
    if set(data) != {"format", "version", "protocol", "files"}:
        raise bad(f"{MANIFEST} does not have the expected keys")
    version = data["version"]
    if not isinstance(version, str) or not re.fullmatch(r"[0-9a-f]{7,40}", version):
        raise bad(f"{MANIFEST} has a bad version")
    if type(data["protocol"]) is not int or not 0 < data["protocol"] <= MAX_PROTOCOL:
        raise bad(f"{MANIFEST} has a bad protocol version")
    files = data["files"]
    if not isinstance(files, dict):
        raise bad(f"{MANIFEST} has no file list")
    for name, digest in files.items():
        check_path(name)
        if not isinstance(digest, str) or not re.fullmatch(r"[0-9a-f]{64}", digest):
            raise bad(f"{MANIFEST} has a bad hash for {name}")
    for name in REQUIRED:
        if name not in files:
            raise bad(f"The release has no {name}")
    return data


def files_in(source: Path, installed: bool) -> set[str]:
    found = set()

    def fail(error: OSError) -> None:
        raise error

    for folder, dirs, names in os.walk(source, onerror=fail):
        if installed and "__pycache__" in dirs:
            dirs.remove("__pycache__")
        for name in dirs + names:
            path = Path(folder, name)
            relative = path.relative_to(source).as_posix()
            mode = path.lstat().st_mode
            if stat.S_ISDIR(mode):
                continue
            if not stat.S_ISREG(mode):
                raise bad(f"{relative!r} is a link or special file")
            found.add(relative)
    return found


def verify(source: Path, installed: bool = False) -> dict:
    manifest = read_manifest(source)
    files = manifest["files"]
    found = files_in(source, installed) - {MANIFEST}
    missing = sorted(set(files) - found)
    extra = sorted(found - set(files))
    if missing:
        raise bad(f"Files are missing from the release: {', '.join(missing[:5])}")
    if extra:
        raise bad(f"The release has files that are not listed: {', '.join(extra[:5])}")
    for name, digest in sorted(files.items()):
        if hashlib.sha256((source / name).read_bytes()).hexdigest() != digest:
            raise bad(f"{name} does not match its hash")
    protocol, version = firmware_info((source / FIRMWARE).read_bytes())
    if (protocol, version) != (manifest["protocol"], manifest["version"]):
        raise bad(
            f"The firmware is version {version}, protocol {protocol}, but the release is "
            f"version {manifest['version']}, protocol {manifest['protocol']}"
        )
    return manifest


def describe(manifest: dict) -> str:
    return f"version {manifest['version']}, protocol {manifest['protocol']}"


def esptool_candidates() -> list[list[str]]:
    found = [[path] for name in ("esptool", "esptool.py") if (path := shutil.which(name))]
    for name in ("esptool", "esptool.py"):
        path = Path.home() / ".local/bin" / name
        if os.access(path, os.X_OK):
            found.append([str(path)])
    found.append([sys.executable, "-P", "-m", "esptool"])
    return found


def find_esptool() -> tuple[list[str], int]:
    for command in esptool_candidates():
        try:
            result = subprocess.run(
                [*command, "version"],
                capture_output=True,
                text=True,
                stdin=subprocess.DEVNULL,
                timeout=30,
                cwd="/",
            )
        except (OSError, subprocess.TimeoutExpired) as e:
            log(f"{command}: {e}")
            continue
        match = re.search(r"^(?:esptool(?:\.py)? v)?(\d+)\.\d+", result.stdout, re.MULTILINE)
        if result.returncode == 0 and match and int(match[1]) >= 4:
            log(f"Using {' '.join(command)}, major version {match[1]}")
            return command, int(match[1])
        log(f"{command}: not a usable esptool: {result.stdout}{result.stderr}")
    raise UpdateError("esptool 4 or later was not found; install it first", EXIT_NO_ESPTOOL)


def processes():
    for entry in PROC.iterdir():
        if entry.name.isdigit():
            yield entry


def linuxcnc_processes() -> list[str]:
    found = []
    for entry in processes():
        try:
            arguments = (entry / "cmdline").read_bytes().split(b"\0")
            name = (entry / "comm").read_text(errors="replace").strip()
        except OSError:
            continue
        if not arguments[0]:
            continue
        if name in LINUXCNC_NAMES:
            found.append(f"{name} ({entry.name})")
        elif (b"-m", HOST_MODULE.encode()) in zip(arguments, arguments[1:]):
            found.append(f"pendant host ({entry.name})")
    return found


def port_holders(port: str) -> list[str]:
    device = os.stat(port).st_rdev
    found = []
    for entry in processes():
        try:
            descriptors = list((entry / "fd").iterdir())
        except OSError:
            continue
        for descriptor in descriptors:
            try:
                if not os.readlink(descriptor).startswith("/dev/"):
                    continue
                info = os.stat(descriptor)
                if not stat.S_ISCHR(info.st_mode) or info.st_rdev != device:
                    continue
                name = (entry / "comm").read_text(errors="replace").strip()
            except OSError:
                continue
            found.append(f"{name} ({entry.name})")
            break
    return found


def check_idle(port: str | None) -> None:
    running = linuxcnc_processes()
    if running:
        raise UpdateError(f"LinuxCNC is still running: {', '.join(running)}", EXIT_NOT_READY)
    if port is None:
        return
    try:
        is_device = stat.S_ISCHR(os.stat(port).st_mode)
    except OSError as e:
        raise UpdateError(f"The pendant is not at {port}: {e.strerror}", EXIT_NOT_READY) from e
    if not is_device:
        raise UpdateError(f"{port} is not a serial port", EXIT_NOT_READY)
    if not os.access(port, os.R_OK | os.W_OK):
        raise UpdateError(f"No permission to use {port}; is this user in dialout?", EXIT_NOT_READY)
    holders = port_holders(port)
    if holders:
        raise UpdateError(f"{port} is in use by {', '.join(holders)}", EXIT_NOT_READY)


class Root:
    def __init__(self, path: Path) -> None:
        self.path = path
        self.releases = path / "releases"
        self.current = path / "current"
        self.previous = path / "previous"

    def prepare(self) -> None:
        if (self.path / ".git").exists():
            raise UpdateError(f"{self.path} is a git clone; choose another --root")
        for link in (self.current, self.previous):
            if link.exists() and not link.is_symlink():
                raise UpdateError(f"{link} is not a link made by this updater")
        self.releases.mkdir(parents=True, exist_ok=True)

    def lock(self):
        handle = open(self.path / "lock", "a")
        try:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            handle.close()
            raise UpdateError("Another update is running", EXIT_NOT_READY) from None
        return handle

    def target(self, link: Path) -> Path | None:
        path = link.resolve()
        if link.is_symlink() and path.is_dir() and path.parent == self.releases:
            return path
        return None

    def in_use(self) -> set[Path]:
        return {path for link in (self.current, self.previous) if (path := self.target(link))}

    def remove(self, path: Path) -> None:
        trash = self.releases / f".old-{path.name}"
        if trash.exists():
            shutil.rmtree(trash)
        path.rename(trash)
        shutil.rmtree(trash)

    def point(self, link: Path, target: Path) -> None:
        new = self.path / f".{link.name}.new"
        new.unlink(missing_ok=True)
        new.symlink_to(target.relative_to(self.path))
        os.replace(new, link)

    def install(self, source: Path, manifest: dict) -> Path:
        if source.parent == self.releases:
            return source
        number = 1
        while True:
            suffix = "" if number == 1 else f"-{number}"
            place = self.releases / f"{manifest['version']}{suffix}"
            if not place.exists():
                break
            try:
                if verify(place, installed=True) == manifest:
                    set_modes(place, manifest)
                    return place
            except (UpdateError, OSError) as e:
                log(f"{place} is not usable: {e}")
            if place not in self.in_use():
                self.remove(place)
                break
            number += 1
        staging = Path(tempfile.mkdtemp(prefix=".new-", dir=self.releases))
        try:
            for name in [*manifest["files"], MANIFEST]:
                target = staging / name
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source / name, target)
            if verify(staging) != manifest:
                raise bad("The release changed while it was being copied")
            set_modes(staging, manifest)
            os.sync()
            staging.rename(place)
        except BaseException:
            shutil.rmtree(staging, ignore_errors=True)
            raise
        return place

    def switch(self, target: Path) -> None:
        old = self.target(self.current)
        if old == target:
            return
        previous = self.target(self.previous)
        try:
            if old:
                self.point(self.previous, old)
            self.point(self.current, target)
        except BaseException:
            if old and previous:
                self.point(self.previous, previous)
            raise
        os.sync()

    def prune(self) -> int:
        keep = self.in_use()
        removed = 0
        for path in sorted(self.releases.iterdir()):
            if path in keep or path.is_symlink() or not path.is_dir():
                continue
            if path.name.startswith((".new-", ".old-")):
                shutil.rmtree(path)
            elif (path / MANIFEST).is_file():
                self.remove(path)
                removed += 1
        return removed


def set_modes(place: Path, manifest: dict) -> None:
    place.chmod(0o755)
    for name in [*manifest["files"], MANIFEST]:
        (place / name).chmod(0o755 if name.startswith("host/bin/") else 0o644)


def output_lines(stream):
    pending = b""
    after_return = False
    while chunk := os.read(stream.fileno(), 4096):
        ends_in_return = chunk.endswith(b"\r")
        if after_return:
            chunk = chunk.removeprefix(b"\n")
        after_return = ends_in_return
        *lines, pending = re.split(rb"\r\n|\r|\n", pending + chunk)
        yield from (line.decode(errors="replace") for line in lines)
    if pending:
        yield pending.decode(errors="replace")


def run_esptool(command: list[str], on_line) -> list[str]:
    log(f"Running {' '.join(command)}")
    environment = {**os.environ, "NO_COLOR": "1", "PYTHONUNBUFFERED": "1"}
    lines = []
    expired = threading.Event()
    with subprocess.Popen(
        command,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        cwd="/",
        env=environment,
    ) as process:

        def expire() -> None:
            expired.set()
            process.kill()

        timer = threading.Timer(FLASH_TIMEOUT_S, expire)
        timer.daemon = True
        timer.start()
        try:
            for raw in output_lines(process.stdout):
                log(raw)
                if line := raw.strip():
                    lines.append(line)
                    on_line(line)
        finally:
            timer.cancel()
    if expired.is_set():
        raise UpdateError(f"esptool did not finish in {FLASH_TIMEOUT_S} s", EXIT_MISMATCH)
    if process.returncode:
        log(f"esptool exit code {process.returncode}")
        errors = [line for line in lines if "fatal error" in line.lower()] or lines[-1:]
        reason = errors[0] if errors else f"exit code {process.returncode}"
        raise UpdateError(f"Flashing failed: {reason}", EXIT_MISMATCH)
    return lines


def flash(current: Step, tool: tuple[list[str], int], port: str, firmware: Path) -> None:
    command, major = tool
    dash = "-" if major >= 5 else "_"
    base = [*command, "--chip", "esp32", "--port", port, "--baud", FLASH_BAUD]
    last = -1

    def on_line(line: str) -> None:
        nonlocal last
        match = re.search(r"(\d+)(?:\.\d+)?\s*%", line)
        if line.startswith("Writing at") and match and int(match[1]) != last:
            last = min(int(match[1]), 100)
            current.progress("Writing firmware", last)

    lines = run_esptool([*base, f"write{dash}flash", hex(FLASH_ADDRESS), str(firmware)], on_line)
    if not any("Hash of data verified" in line for line in lines):
        current.progress("Checking firmware")
        run_esptool([*base, f"verify{dash}flash", hex(FLASH_ADDRESS), str(firmware)], on_line)


def ready(args) -> tuple[list[str], int] | None:
    tool = None if args.skip_flash else find_esptool()
    check_idle(None if args.skip_flash else args.port)
    return tool


def activate(args, root: Root, release: Path, manifest: dict, tool) -> None:
    if tool:
        with step("flash", "Flashing the pendant", EXIT_MISMATCH) as current:
            check_idle(args.port)
            flash(current, tool, args.port, release / FIRMWARE)
            current.message = "Firmware written and verified"
    code = EXIT_MISMATCH if tool else EXIT_FAILED
    with step("switch", "Switching the host program", code) as current:
        root.switch(release)
        current.message = f"Now using {describe(manifest)}"
    emit("prune", "start", "Removing old releases")
    try:
        emit("prune", "done", f"Removed {root.prune()} old releases")
    except OSError as e:
        emit("prune", "done", f"Could not remove every old release: {e}")
    emit("update", "done", f"Installed {describe(manifest)}")


def update(args, source: Path) -> None:
    root = Root(Path(args.root).expanduser().resolve())
    with step("verify", "Checking the release") as current:
        manifest = verify(source, installed=source.parent == root.releases)
        current.message = f"Release is {describe(manifest)}"
    if args.check:
        return
    with locked(root, args) as tool:
        with step("install", "Copying the release") as current:
            release = root.install(source, manifest)
            current.message = f"Copied to {release}"
        activate(args, root, release, manifest, tool)


def rollback(args) -> None:
    root = Root(Path(args.root).expanduser().resolve())
    with locked(root, args) as tool:
        with step("verify", "Checking the previous release") as current:
            release = root.target(root.previous)
            if release is None or release == root.target(root.current):
                raise UpdateError("There is no previous release to go back to")
            manifest = verify(release, installed=True)
            current.message = f"Previous release is {describe(manifest)}"
        activate(args, root, release, manifest, tool)


@contextmanager
def locked(root: Root, args):
    with step("ready", "Checking that the pendant is free") as current:
        root.prepare()
        handle = root.lock()
        try:
            tool = ready(args)
        except BaseException:
            handle.close()
            raise
        current.message = "Ready to update"
    with handle:
        yield tool


def parse(argv: list[str] | None):
    parser = argparse.ArgumentParser(prog="update.py")
    parser.add_argument("--port")
    parser.add_argument("--root", default=DEFAULT_ROOT)
    parser.add_argument("--skip-flash", action="store_true")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true")
    mode.add_argument("--rollback", action="store_true")
    args = parser.parse_args(argv)
    if not args.port and not args.skip_flash and not args.check:
        parser.error("--port is required unless --check or --skip-flash is given")
    return args


def main(argv: list[str] | None = None, source: Path | None = None) -> int:
    args = parse(argv)
    try:
        if args.rollback:
            rollback(args)
        else:
            update(args, source or Path(__file__).resolve().parent)
    except Reported as e:
        return e.code
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())

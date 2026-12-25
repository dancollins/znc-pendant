from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
FOLDERS = ("host/bin", "host/znc_pendant_host", "host/hal", "host/axis")
FIRMWARE = REPO.parent / "build/zephyr/znc-pendant.bin"
PROTOCOL = "protocol/protocol.toml"
UPDATER = "release/update.py"
MAIN = "refs/remotes/origin/main"


class ReleaseError(Exception):
    pass


def load_updater(repo: Path):
    spec = importlib.util.spec_from_file_location("znc_pendant_update", repo / UPDATER)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def git(repo: Path, *arguments: str) -> bytes:
    result = subprocess.run(["git", "-C", str(repo), *arguments], capture_output=True)
    if result.returncode:
        raise ReleaseError(f"git {arguments[0]} failed: {result.stderr.decode().strip()}")
    return result.stdout


def check_merged(repo: Path, allow_unmerged: bool) -> None:
    result = subprocess.run(
        ["git", "-C", str(repo), "merge-base", "--is-ancestor", "HEAD", MAIN], capture_output=True
    )
    if result.returncode == 0:
        return
    problem = f"HEAD is not in {MAIN}, so its protocol version may clash with another branch's"
    if not allow_unmerged:
        raise ReleaseError(f"{problem}; push it to main first, or use --allow-unmerged to test")
    print(f"release.py: warning: {problem}; use this release for testing only", file=sys.stderr)


def versions(repo: Path) -> tuple[str, int]:
    sys.path.insert(0, str(repo / "host"))
    from znc_pendant_host import definition

    return definition.software_version(), definition.protocol_version()


def committed_files(repo: Path) -> dict[str, tuple[bytes, int]]:
    listing = git(repo, "ls-tree", "-r", "-z", "HEAD", "--", *FOLDERS, PROTOCOL, UPDATER)
    files = {}
    for entry in listing.decode().split("\0"):
        if not entry:
            continue
        details, path = entry.split("\t", 1)
        mode, kind, name = details.split()
        if kind != "blob" or mode not in ("100644", "100755"):
            raise ReleaseError(f"{path} is not a regular file")
        served = "update.py" if path == UPDATER else path
        files[served] = (git(repo, "cat-file", "blob", name), int(mode, 8))
    return files


def write_zip(target: Path, files: dict[str, tuple[bytes, int]], seconds: int) -> None:
    date = time.gmtime(seconds)[:6]
    with zipfile.ZipFile(target, "w") as archive:
        for name, (content, mode) in sorted(files.items()):
            info = zipfile.ZipInfo(name, date)
            info.create_system = 3
            info.external_attr = mode << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            archive.writestr(info, content, compresslevel=9)


def build(
    repo: Path,
    firmware: Path,
    out: Path,
    version: str,
    protocol: int,
    allow_unmerged: bool = False,
) -> Path:
    updater = load_updater(repo)
    if git(repo, "status", "--porcelain"):
        raise ReleaseError("The working tree has uncommitted or untracked files; commit them first")
    if version == "unknown" or version.endswith("+"):
        raise ReleaseError(f"The version is {version}; a release needs a clean commit")
    if protocol < 1:
        raise ReleaseError("The protocol version is unknown; build from a full clone")
    check_merged(repo, allow_unmerged)
    try:
        image = firmware.read_bytes()
    except OSError as e:
        raise ReleaseError(f"Cannot read the firmware: {e}") from e
    try:
        found = updater.firmware_info(image)
    except updater.UpdateError as e:
        raise ReleaseError(str(e)) from e
    if found != (protocol, version):
        raise ReleaseError(
            f"The firmware is version {found[1]}, protocol {found[0]}, but this commit is "
            f"version {version}, protocol {protocol}; rebuild the firmware"
        )

    files = committed_files(repo)
    files[updater.FIRMWARE] = (image, 0o100644)
    manifest = {
        "format": updater.FORMAT,
        "version": version,
        "protocol": protocol,
        "files": {
            name: hashlib.sha256(content).hexdigest()
            for name, (content, _) in sorted(files.items())
        },
    }
    text = json.dumps(manifest, indent=2) + "\n"
    files[updater.MANIFEST] = (text.encode(), 0o100644)

    seconds = int(git(repo, "show", "-s", "--format=%ct", "HEAD"))
    out.mkdir(parents=True, exist_ok=True)
    target = out / f"znc-pendant-{version}.zip"
    with tempfile.TemporaryDirectory(prefix=".release-", dir=out) as scratch:
        draft = Path(scratch, "draft.zip")
        extracted = Path(scratch, "extracted")
        write_zip(draft, files, seconds)
        with zipfile.ZipFile(draft) as archive:
            archive.extractall(extracted)
        try:
            updater.verify(extracted)
        except updater.UpdateError as e:
            raise ReleaseError(f"The updater would refuse this release: {e}") from e
        os.replace(draft, target)
    return target


def main() -> int:
    parser = argparse.ArgumentParser(prog="release.py")
    parser.add_argument("--firmware", type=Path, default=FIRMWARE)
    parser.add_argument("--out", type=Path, default=REPO.parent / "release-out")
    parser.add_argument("--allow-unmerged", action="store_true")
    args = parser.parse_args()
    try:
        version, protocol = versions(REPO)
        print(build(REPO, args.firmware, args.out, version, protocol, args.allow_unmerged))
    except ReleaseError as e:
        print(f"release.py: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

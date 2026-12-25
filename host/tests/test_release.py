import fcntl
import hashlib
import importlib.util
import json
import os
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[2]
V1 = "1111111"
V2 = "2222222"
V3 = "3333333"
V4 = "4444444"

FAKE_ESPTOOL = """#!{python}
import json, os, sys
from pathlib import Path
here = Path(__file__).resolve().parent
args = sys.argv[1:]
if args == ["version"]:
    print((here / "version").read_text())
    sys.exit(0)
with open(here / "calls", "a") as f:
    f.write(json.dumps(args) + "\\n")
if (here / "fail").exists():
    print("A fatal error occurred: Failed to connect to ESP32")
    sys.exit(2)
print("Writing at 0x00001000 --- 40.0% 1kB/2kB", flush=True)
print("Writing at 0x00002000... (100 %)", flush=True)
if "write" in args[-3] and not (here / "quiet").exists():
    print("Hash of data verified.")
"""


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


updater = load(REPO / "release/update.py", "update_under_test")
builder = load(REPO / "scripts/release.py", "release_under_test")


def firmware(
    version,
    protocol=1,
    extra=b"",
    first=b"\xe9",
    magic=b"ZNC-FWID",
    layout=1,
    address=0x1000,
    board=b"cyd/esp32/procpu",
):
    block = struct.pack(
        "<8sHHI16s32s", magic, layout, protocol, address, version.encode(), board
    )
    body = first.ljust(updater.BLOCK_OFFSET, b"\0") + block + extra
    body += b"\0" * (-len(body) % 4)
    return body + hashlib.sha256(body).digest()


def test_updater_and_build_agree_on_the_version_block():
    image = load(REPO / "scripts/image.py", "image_under_test")
    assert updater.BLOCK_OFFSET == image.BLOCK_OFFSET
    assert updater.BLOCK.format == image.BLOCK.format
    assert updater.BLOCK_MAGIC == image.MAGIC
    assert updater.BLOCK_FORMAT == image.FORMAT
    assert updater.FLASH_ADDRESS == image.FLASH_OFFSET
    assert updater.BOARD == image.BOARD
    block = image.check(firmware(V1, 7))
    assert updater.firmware_info(firmware(V1, 7)) == (block.protocol, block.git)


def flip(image, position):
    changed = bytearray(image)
    changed[position] ^= 1
    return bytes(changed)


def write_manifest(folder, version, protocol=1):
    files = {
        p.relative_to(folder).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
        for p in folder.rglob("*")
        if p.is_file() and p.name != "release.json"
    }
    manifest = {"format": 1, "version": version, "protocol": protocol, "files": files}
    (folder / "release.json").write_text(json.dumps(manifest))


def make_release(folder, version, extra=b""):
    contents = {
        "update.py": (REPO / "release/update.py").read_bytes(),
        "firmware/znc-pendant.bin": firmware(version, extra=extra),
        "host/bin/znc-pendant": (REPO / "host/bin/znc-pendant").read_bytes(),
        "host/hal/znc-pendant.hal": b"",
        "host/znc_pendant_host/__init__.py": b"",
        "protocol/protocol.toml": b"",
    }
    for name, content in contents.items():
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)
    write_manifest(folder, version)
    return folder


class Bench:
    def __init__(self, tmp_path, monkeypatch, capsys):
        self.tmp = tmp_path
        self.capsys = capsys
        self.root = tmp_path / "root"
        self.tools = tmp_path / "tools"
        self.tools.mkdir()
        self.set_version("esptool v5.7.0\n5.7.0")
        tool = self.tools / "esptool"
        tool.write_text(FAKE_ESPTOOL.format(python=sys.executable))
        tool.chmod(0o755)
        master, slave = os.openpty()
        self.descriptors = (master, slave)
        self.port = os.ttyname(slave)
        self.linuxcnc = []
        self.holders = []
        monkeypatch.setattr(updater, "esptool_candidates", lambda: [[str(tool)]])
        monkeypatch.setattr(updater, "linuxcnc_processes", lambda: self.linuxcnc)
        monkeypatch.setattr(updater, "port_holders", lambda port: self.holders)

    def close(self):
        for descriptor in self.descriptors:
            os.close(descriptor)

    def set_version(self, text):
        (self.tools / "version").write_text(text)

    def release(self, version, extra=b"", name=None):
        return make_release(self.tmp / (name or f"zip-{version}{len(extra)}"), version, extra)

    def run(self, source, *arguments):
        self.capsys.readouterr()
        argv = ["--port", self.port, "--root", str(self.root), *arguments]
        code = updater.main(argv, source)
        output = self.capsys.readouterr()
        self.err = output.err
        self.lines = [json.loads(line) for line in output.out.splitlines()]
        return code

    def calls(self):
        path = self.tools / "calls"
        return [json.loads(line) for line in path.read_text().splitlines()] if path.exists() else []

    def name(self, link):
        path = self.root / link
        return path.resolve().name if path.is_symlink() else None

    def releases(self):
        return sorted(p.name for p in (self.root / "releases").iterdir())


@pytest.fixture
def bench(tmp_path, monkeypatch, capsys):
    b = Bench(tmp_path, monkeypatch, capsys)
    yield b
    b.close()


def test_update_flashes_then_switches(bench):
    source = bench.release(V1)
    (source / "host/bin/znc-pendant").chmod(0o644)
    assert bench.run(source) == 0
    installed = bench.root / "releases" / V1
    assert os.readlink(bench.root / "current") == f"releases/{V1}"
    assert os.access(installed / "host/bin/znc-pendant", os.X_OK)
    (call,) = bench.calls()
    assert call == [
        "--chip", "esp32", "--port", bench.port, "--baud", "460800",
        "write-flash", "0x1000", str(installed / "firmware/znc-pendant.bin"),
    ]
    steps = [line["step"] for line in bench.lines if line["state"] == "done"]
    assert steps == ["verify", "ready", "install", "flash", "switch", "prune", "update"]
    percents = [line["percent"] for line in bench.lines if line["state"] == "progress"]
    assert percents == [40, 100]
    assert all(set(x) == {"step", "state", "message", "percent"} for x in bench.lines)


def test_esptool_4_uses_underscores(bench):
    bench.set_version("esptool.py v4.7.0\n4.7.0")
    assert bench.run(bench.release(V1)) == 0
    assert bench.calls()[0][-3] == "write_flash"


@pytest.mark.parametrize("version", ["esptool.py v3.3.2\n3.3.2", "nonsense"])
def test_unusable_esptool_is_refused(bench, version):
    bench.set_version(version)
    assert bench.run(bench.release(V1)) == updater.EXIT_NO_ESPTOOL
    assert bench.name("current") is None


def test_unconfirmed_write_is_verified_separately(bench):
    (bench.tools / "quiet").touch()
    assert bench.run(bench.release(V1)) == 0
    assert [call[-3] for call in bench.calls()] == ["write-flash", "verify-flash"]


def test_failed_flash_keeps_current_and_can_be_retried(bench):
    assert bench.run(bench.release(V1)) == 0
    source = bench.release(V2)
    (bench.tools / "fail").touch()
    assert bench.run(source) == updater.EXIT_MISMATCH
    assert bench.lines[-1]["step"] == "flash"
    assert bench.lines[-1]["state"] == "failed"
    assert "Failed to connect" in bench.lines[-1]["message"]
    assert bench.name("current") == V1
    (bench.tools / "fail").unlink()
    assert bench.run(source) == 0
    assert (bench.name("current"), bench.name("previous")) == (V2, V1)


def test_esptool_output_is_logged_unchanged(bench):
    text = b"\n  Detecting chip...\r\n\n\tNote: \xc2\xb5s  \r"
    text += b"A fatal error occurred: No reply\n\n   hint"
    tool = bench.tools / "esptool"
    split = text.index(b"\r\n") + 1
    tool.write_text(
        f"#!{sys.executable}\n"
        "import sys, time\n"
        "if sys.argv[1:] == ['version']:\n    print('5.7.0')\n    sys.exit()\n"
        f"for part in ({text[:split]!r}, {text[split:]!r}):\n"
        "    sys.stdout.buffer.write(part)\n    sys.stdout.flush()\n    time.sleep(0.2)\n"
        "sys.exit(2)\n"
    )
    assert bench.run(bench.release(V1)) == 6
    logged = "\n  Detecting chip...\n\n\tNote: \u00b5s  \n"
    logged += "A fatal error occurred: No reply\n\n   hint\n"
    assert logged + "esptool exit code 2\n" in bench.err
    assert "Flashing failed: A fatal error occurred: No reply" in bench.lines[-1]["message"]


def test_release_without_the_hal_file_is_refused(bench):
    source = bench.release(V1)
    (source / "host/hal/znc-pendant.hal").unlink()
    write_manifest(source, V1)
    assert bench.run(source, "--check") == 3
    assert "host/hal/znc-pendant.hal" in bench.lines[-1]["message"]


def test_installed_release_can_flash_itself_again(bench):
    assert bench.run(bench.release(V1)) == 0
    installed = bench.root / "releases" / V1
    cache = installed / "host/znc_pendant_host/__pycache__"
    cache.mkdir()
    (cache / "x.pyc").touch()
    assert bench.run(installed) == 0
    assert len(bench.calls()) == 2
    assert (bench.name("current"), bench.name("previous")) == (V1, None)


def test_same_version_is_not_copied_again(bench):
    source = bench.release(V1)
    assert bench.run(source) == 0
    inode = (bench.root / "releases" / V1).stat().st_ino
    assert bench.run(source) == 0
    assert (bench.root / "releases" / V1).stat().st_ino == inode
    assert bench.name("previous") is None


def test_same_version_with_new_contents_keeps_the_running_release(bench):
    assert bench.run(bench.release(V1)) == 0
    before = (bench.root / "current/firmware/znc-pendant.bin").read_bytes()
    assert bench.run(bench.release(V1, b"rebuilt")) == 0
    assert (bench.name("current"), bench.name("previous")) == (f"{V1}-2", V1)
    assert (bench.root / "previous/firmware/znc-pendant.bin").read_bytes() == before


def test_leftovers_from_an_interrupted_copy_are_replaced(bench):
    partial = bench.root / "releases" / V1
    partial.mkdir(parents=True)
    (partial / "update.py").write_text("half")
    (bench.root / "releases/.new-abc").mkdir()
    assert bench.run(bench.release(V1)) == 0
    assert bench.releases() == [V1]


def test_failed_copy_leaves_nothing_behind(bench, monkeypatch):
    assert bench.run(bench.release(V1)) == 0

    def full(*args):
        raise OSError(28, "No space left on device")

    monkeypatch.setattr(updater.shutil, "copyfile", full)
    assert bench.run(bench.release(V2)) == updater.EXIT_FAILED
    assert bench.releases() == [V1]
    assert bench.name("current") == V1
    assert len(bench.calls()) == 1


def test_failed_switch_keeps_both_links(bench, monkeypatch):
    for version in (V1, V2):
        assert bench.run(bench.release(version)) == 0
    point = updater.Root.point

    def broken(self, link, target):
        if link.name == "current":
            raise OSError("broken")
        point(self, link, target)

    monkeypatch.setattr(updater.Root, "point", broken)
    assert bench.run(bench.release(V3)) == updater.EXIT_MISMATCH
    assert (bench.name("current"), bench.name("previous")) == (V2, V1)


def test_old_releases_are_pruned(bench):
    for version in (V1, V2, V3):
        assert bench.run(bench.release(version)) == 0
    (bench.root / "releases/notes").mkdir()
    assert bench.run(bench.release(V4)) == 0
    assert bench.releases() == [V3, V4, "notes"]


def test_rollback_flashes_and_can_be_undone(bench):
    for version in (V1, V2):
        assert bench.run(bench.release(version)) == 0
    assert bench.run(None, "--rollback") == 0
    assert (bench.name("current"), bench.name("previous")) == (V1, V2)
    assert bench.calls()[-1][-1] == str(bench.root / "releases" / V1 / "firmware/znc-pendant.bin")
    assert bench.run(None, "--rollback") == 0
    assert bench.name("current") == V2


def test_rollback_without_a_previous_release(bench):
    assert bench.run(bench.release(V1)) == 0
    assert bench.run(None, "--rollback") == updater.EXIT_FAILED
    assert len(bench.calls()) == 1


def test_failed_rollback_keeps_current(bench):
    for version in (V1, V2):
        assert bench.run(bench.release(version)) == 0
    (bench.tools / "fail").touch()
    assert bench.run(None, "--rollback") == updater.EXIT_MISMATCH
    assert (bench.name("current"), bench.name("previous")) == (V2, V1)


def test_damaged_previous_release_is_not_flashed(bench):
    for version in (V1, V2):
        assert bench.run(bench.release(version)) == 0
    (bench.root / "previous/firmware/znc-pendant.bin").write_bytes(b"damaged")
    assert bench.run(None, "--rollback") == updater.EXIT_BAD_RELEASE
    assert len(bench.calls()) == 2


def test_refuses_while_linuxcnc_runs(bench):
    bench.linuxcnc = ["milltask (5)"]
    assert bench.run(bench.release(V1)) == updater.EXIT_NOT_READY
    assert bench.run(bench.release(V1), "--skip-flash") == updater.EXIT_NOT_READY
    assert not bench.calls()


def test_refuses_a_busy_or_missing_port(bench):
    bench.holders = ["python3 (6)"]
    assert bench.run(bench.release(V1)) == updater.EXIT_NOT_READY
    bench.port = str(bench.tmp / "missing")
    assert bench.run(bench.release(V1)) == updater.EXIT_NOT_READY
    assert not bench.calls()


def test_refuses_a_second_updater(bench):
    source = bench.release(V1)
    bench.root.mkdir()
    with open(bench.root / "lock", "a") as handle:
        fcntl.flock(handle, fcntl.LOCK_EX)
        assert bench.run(source) == updater.EXIT_NOT_READY
    assert bench.run(source) == 0


def test_refuses_a_git_clone_as_root(bench):
    (bench.root / ".git").mkdir(parents=True)
    assert bench.run(bench.release(V1)) == updater.EXIT_FAILED
    assert not (bench.root / "releases").exists()


def test_check_and_skip_flash(bench):
    source = bench.release(V1)
    assert bench.run(source, "--check") == 0
    assert not bench.root.exists()
    assert updater.main(["--root", str(bench.root), "--skip-flash"], source) == 0
    assert bench.name("current") == V1
    assert not bench.calls()


def test_port_is_required(bench):
    with pytest.raises(SystemExit) as e:
        updater.main([], bench.tmp)
    assert e.value.code == 2


def edit(source, **changes):
    manifest = json.loads((source / "release.json").read_text())
    (source / "release.json").write_text(json.dumps({**manifest, **changes}))


def add_path(source, path):
    files = json.loads((source / "release.json").read_text())["files"]
    edit(source, files={**files, path: "0" * 64})


def replace_firmware(source, content):
    (source / "firmware/znc-pendant.bin").write_bytes(content)
    write_manifest(source, V1)


def link_file(source):
    path = source / "protocol/protocol.toml"
    path.unlink()
    path.symlink_to("/dev/null")


def link_manifest(source):
    (source / "release.json").rename(source.parent / "real.json")
    (source / "release.json").symlink_to(source.parent / "real.json")


BAD = {
    "no manifest": lambda s: (s / "release.json").unlink(),
    "not json": lambda s: (s / "release.json").write_text("{"),
    "not an object": lambda s: (s / "release.json").write_text("[]"),
    "duplicate key": lambda s: (s / "release.json").write_text('{"format":1,"format":1}'),
    "format": lambda s: edit(s, format=2),
    "boolean format": lambda s: edit(s, format=True),
    "extra key": lambda s: edit(s, other=1),
    "version path": lambda s: edit(s, version="../../x"),
    "dirty version": lambda s: edit(s, version=V1 + "+"),
    "protocol": lambda s: edit(s, protocol=0),
    "large protocol": lambda s: edit(s, protocol=65536),
    "other protocol": lambda s: edit(s, protocol=2),
    "other version": lambda s: edit(s, version=V2),
    "files": lambda s: edit(s, files=[]),
    "empty files": lambda s: edit(s, files={}),
    "parent path": lambda s: add_path(s, "host/../../x"),
    "absolute path": lambda s: add_path(s, "/etc/x"),
    "unknown folder": lambda s: add_path(s, "other/x"),
    "missing file": lambda s: (s / "host/bin/znc-pendant").unlink(),
    "listed but missing": lambda s: add_path(s, "host/x"),
    "extra file": lambda s: (s / "host/extra.py").touch(),
    "extra cache": lambda s: (s / "host/__pycache__").mkdir() or (s / "host/__pycache__/x").touch(),
    "changed file": lambda s: (s / "protocol/protocol.toml").write_text("x"),
    "link": link_file,
    "linked manifest": link_manifest,
    "linked folder": lambda s: (s / "host/x").symlink_to("/etc"),
    "not an image": lambda s: replace_firmware(s, firmware(V1, first=b"\x7f")),
    "firmware body hash": lambda s: replace_firmware(s, flip(firmware(V1), 8)),
    "firmware trailer hash": lambda s: replace_firmware(s, flip(firmware(V1), -1)),
    "no trailer": lambda s: replace_firmware(s, firmware(V1)[:-32]),
    "short firmware": lambda s: replace_firmware(s, b"\xe9\0\0\0"),
    "unaligned firmware": lambda s: replace_firmware(s, firmware(V1) + b"\0"),
    "block magic": lambda s: replace_firmware(s, firmware(V1, magic=b"ZNC-FWIX")),
    "block format": lambda s: replace_firmware(s, firmware(V1, layout=2)),
    "flash offset": lambda s: replace_firmware(s, firmware(V1, address=0)),
    "board": lambda s: replace_firmware(s, firmware(V1, board=b"other/esp32/procpu")),
    "no board": lambda s: replace_firmware(s, firmware(V1, board=b"")),
    "firmware protocol": lambda s: replace_firmware(s, firmware(V1, 2)),
    "firmware unknown protocol": lambda s: replace_firmware(s, firmware(V1, 0)),
    "firmware version": lambda s: replace_firmware(s, firmware(V2)),
    "firmware without version": lambda s: replace_firmware(s, firmware("")),
}


@pytest.mark.parametrize("damage", BAD.values(), ids=BAD.keys())
def test_bad_release_is_refused(bench, damage):
    source = bench.release(V1)
    damage(source)
    assert bench.run(source) == updater.EXIT_BAD_RELEASE
    assert bench.lines[-1]["step"] == "verify"
    assert bench.lines[-1]["state"] == "failed"
    assert not bench.root.exists()


def fake_process(proc, pid, name, *arguments):
    folder = proc / str(pid)
    (folder / "fd").mkdir(parents=True)
    (folder / "comm").write_text(name + "\n")
    (folder / "cmdline").write_bytes(b"".join(a.encode() + b"\0" for a in arguments))
    return folder


def test_process_checks(tmp_path, monkeypatch):
    monkeypatch.setattr(updater, "PROC", tmp_path)
    fake_process(tmp_path, 1, "bash", "bash", "milltask")
    fake_process(tmp_path, 2, "milltask")
    assert updater.linuxcnc_processes() == []
    fake_process(tmp_path, 3, "milltask", "milltask", "-ini", "x.ini")
    fake_process(tmp_path, 4, "linuxcncsvr", "linuxcncsvr")
    fake_process(tmp_path, 5, "python3", "python3", "-m", "znc_pendant_host", "--port", "x")
    assert sorted(updater.linuxcnc_processes()) == [
        "linuxcncsvr (4)", "milltask (3)", "pendant host (5)",
    ]


def test_port_holders_follows_links(tmp_path, monkeypatch):
    proc = tmp_path / "proc"
    monkeypatch.setattr(updater, "PROC", proc)
    holder = fake_process(proc, 7, "python3", "python3")
    other = fake_process(proc, 8, "cat", "cat")
    (other / "fd/0").symlink_to("/dev/null")
    master, slave = os.openpty()
    try:
        link = tmp_path / "by-id"
        link.symlink_to(os.ttyname(slave))
        assert updater.port_holders(str(link)) == []
        (holder / "fd/3").symlink_to(os.ttyname(slave))
        assert updater.port_holders(str(link)) == ["python3 (7)"]
    finally:
        os.close(master)
        os.close(slave)


def test_closed_output_does_not_stop_the_update(tmp_path):
    source = make_release(tmp_path / "zip", V1)
    code = (
        "import importlib.util, sys\n"
        "from pathlib import Path\n"
        "s = importlib.util.spec_from_file_location('u', sys.argv[1])\n"
        "u = importlib.util.module_from_spec(s)\n"
        "s.loader.exec_module(u)\n"
        "u.linuxcnc_processes = lambda: []\n"
        "sys.exit(u.main(['--skip-flash', '--root', sys.argv[2]], Path(sys.argv[3])))\n"
    )
    root = tmp_path / "root"
    reader, writer = os.pipe()
    os.close(reader)
    try:
        result = subprocess.run(
            [sys.executable, "-c", code, str(REPO / "release/update.py"), str(root), str(source)],
            stdout=writer,
            stderr=writer,
        )
    finally:
        os.close(writer)
    assert result.returncode == 0
    assert (root / "current").resolve().name == V1


def test_launcher_resolves_both_links(tmp_path):
    release = make_release(tmp_path / "root/releases" / V1, V1)
    launcher = release / "host/bin/znc-pendant"
    launcher.chmod(0o755)
    (tmp_path / "root/current").symlink_to(f"releases/{V1}")
    command = tmp_path / "znc-pendant"
    command.symlink_to(tmp_path / "root/current/host/bin/znc-pendant")
    (release / "host/znc_pendant_host/__main__.py").write_text("print(__file__)")
    result = subprocess.run([str(command)], capture_output=True, text=True, check=True, cwd="/")
    assert result.stdout.strip() == str(release / "host/znc_pendant_host/__main__.py")


@pytest.fixture
def repo(tmp_path, monkeypatch):
    for name, value in {
        "GIT_CONFIG_GLOBAL": "/dev/null",
        "GIT_AUTHOR_NAME": "t",
        "GIT_AUTHOR_EMAIL": "t@example.invalid",
        "GIT_COMMITTER_NAME": "t",
        "GIT_COMMITTER_EMAIL": "t@example.invalid",
    }.items():
        monkeypatch.setenv(name, value)
    folder = tmp_path / "repo"
    skipped = shutil.ignore_patterns("__pycache__", ".pytest_cache")
    shutil.copytree(REPO / "host", folder / "host", ignore=skipped)
    (folder / "protocol").mkdir()
    (folder / "protocol/protocol.toml").touch()
    (folder / "release").mkdir()
    shutil.copy(REPO / "release/update.py", folder / "release")
    subprocess.run(["git", "init", "-q", str(folder)], check=True)
    builder.git(folder, "add", "-A")
    builder.git(folder, "commit", "-qm", "x")
    builder.git(folder, "update-ref", builder.MAIN, "HEAD")
    return folder


def build(repo, tmp_path, image, version=V1, protocol=1, out="out", **options):
    path = tmp_path / "znc-pendant.bin"
    path.write_bytes(image)
    return builder.build(repo, path, tmp_path / out, version, protocol, **options)


def test_release_zip(repo, tmp_path):
    target = build(repo, tmp_path, firmware(V1))
    assert target.name == f"znc-pendant-{V1}.zip"
    assert list(target.parent.iterdir()) == [target]
    with zipfile.ZipFile(target) as archive:
        names = set(archive.namelist())
        mode = archive.getinfo("host/bin/znc-pendant").external_attr >> 16
        archive.extractall(tmp_path / "extracted")
    assert {"release.json", "update.py", "firmware/znc-pendant.bin"} <= names
    assert "protocol/protocol.toml" in names
    assert {"host/hal/znc-pendant.hal", "host/axis/znc_axisrc.py"} <= names
    assert not any(name.startswith(("host/tests", "host/sim/")) for name in names)
    assert mode == 0o100755
    assert updater.verify(tmp_path / "extracted")["version"] == V1
    again = build(repo, tmp_path, firmware(V1), out="again")
    assert again.read_bytes() == target.read_bytes()


@pytest.mark.parametrize(
    "image, version, protocol",
    [
        (firmware(V2), V1, 1),
        (firmware(V1, 2), V1, 1),
        (firmware(V1 + "+"), V1, 1),
        (flip(firmware(V1), 8), V1, 1),
        (firmware(V1, first=b"\x7f"), V1, 1),
        (firmware(V1, magic=b"ZNC-FWIX"), V1, 1),
        (firmware(V1, layout=2), V1, 1),
        (firmware(V1, address=0), V1, 1),
        (firmware(V1, board=b"other/esp32/procpu"), V1, 1),
        (firmware(V1 + "+"), V1 + "+", 1),
        (firmware("unknown"), "unknown", 1),
        (firmware(V1, 0), V1, 0),
    ],
)
def test_release_refuses_wrong_versions(repo, tmp_path, image, version, protocol):
    with pytest.raises(builder.ReleaseError):
        build(repo, tmp_path, image, version, protocol)
    assert not (tmp_path / "out").exists()


@pytest.mark.parametrize("path", ["host/hal/znc-pendant.hal", "new.txt"])
def test_release_refuses_a_dirty_tree(repo, tmp_path, path):
    (repo / path).write_text("changed")
    with pytest.raises(builder.ReleaseError, match="uncommitted"):
        build(repo, tmp_path, firmware(V1))


@pytest.mark.parametrize("fetched", [True, False])
def test_release_refuses_an_unmerged_commit(repo, tmp_path, capsys, fetched):
    if fetched:
        builder.git(repo, "commit", "-qm", "y", "--allow-empty")
    else:
        builder.git(repo, "update-ref", "-d", builder.MAIN)
    with pytest.raises(builder.ReleaseError, match="origin/main"):
        build(repo, tmp_path, firmware(V1))
    assert capsys.readouterr().err == ""
    assert build(repo, tmp_path, firmware(V1), allow_unmerged=True).exists()
    assert "warning" in capsys.readouterr().err


def test_release_accepts_a_commit_behind_main(repo, tmp_path):
    builder.git(repo, "commit", "-qm", "y", "--allow-empty")
    builder.git(repo, "update-ref", builder.MAIN, "HEAD")
    builder.git(repo, "reset", "-q", "--hard", "HEAD~1")
    assert build(repo, tmp_path, firmware(V1)).exists()

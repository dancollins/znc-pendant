import json
import os
import shutil
import subprocess

import pytest

from znc_pendant_host import definition
from znc_pendant_host.definition import PROTOCOL_FILE, UNKNOWN, versions

pytestmark = pytest.mark.skipif(shutil.which("git") is None, reason="needs git")

ENV = {
    **os.environ,
    "GIT_CONFIG_GLOBAL": os.devnull,
    "GIT_CONFIG_NOSYSTEM": "1",
    "GIT_AUTHOR_NAME": "t",
    "GIT_AUTHOR_EMAIL": "t@example.invalid",
    "GIT_COMMITTER_NAME": "t",
    "GIT_COMMITTER_EMAIL": "t@example.invalid",
}


class Repo:
    def __init__(self, path):
        self.path = path
        path.mkdir(exist_ok=True)
        self.git("init", "-q", "-b", "main")
        self.write("README", "one")
        self.root = self.commit()

    def git(self, *args):
        return subprocess.run(
            ["git", "-C", str(self.path), *args],
            env=ENV, check=True, capture_output=True, text=True,
        ).stdout.strip()

    def write(self, name, text):
        path = self.path / name
        path.parent.mkdir(exist_ok=True)
        path.write_text(text)

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "x")
        return self.git("rev-parse", "HEAD")

    def protocol(self, text):
        self.write(PROTOCOL_FILE, text)
        return self.commit()

    def versions(self):
        return versions(self.path, self.root)


@pytest.fixture
def repo(tmp_path):
    return Repo(tmp_path / "repo")


def test_counts_commits_to_the_protocol_file_only(repo):
    repo.protocol("a")
    assert repo.versions().protocol == 1
    head = repo.protocol("b")
    assert repo.versions().protocol == 2
    assert repo.versions().software == head[:7]
    repo.write("README", "two")
    repo.commit()
    assert repo.versions().protocol == 2
    assert repo.versions().problem == ""


def test_edits_elsewhere_only_mark_the_software_version(repo):
    head = repo.protocol("a")
    repo.write("README", "two")
    found = repo.versions()
    assert (found.software, found.protocol) == (head[:7] + "+", 1)


def test_uncommitted_protocol_is_unknown(repo):
    repo.write(PROTOCOL_FILE, "a")
    assert repo.versions().protocol == 0
    repo.commit()
    repo.write(PROTOCOL_FILE, "b")
    found = repo.versions()
    assert found.protocol == 0
    assert "uncommitted" in found.problem
    repo.git("add", "-A")
    assert repo.versions().protocol == 0


def test_shallow_clone_is_unknown(repo, tmp_path):
    repo.protocol("a")
    repo.protocol("b")
    clone = tmp_path / "clone"
    repo.git("clone", "-q", "--depth", "1", f"file://{repo.path}", str(clone))
    found = versions(clone, repo.root)
    assert found.protocol == 0
    assert "shallow" in found.problem


def test_full_clone_and_branch_agree(repo, tmp_path):
    repo.protocol("a")
    clone = tmp_path / "clone"
    repo.git("clone", "-q", f"file://{repo.path}", str(clone))
    assert versions(clone, repo.root).protocol == 1
    repo.git("checkout", "-q", "-b", "other")
    assert repo.versions().protocol == 1


def test_orphan_branch_is_unknown(repo):
    repo.protocol("a")
    repo.git("checkout", "-q", "--orphan", "lost")
    repo.commit()
    found = repo.versions()
    assert found.protocol == 0
    assert "first commit" in found.problem


def test_no_checkout_is_unknown(tmp_path, monkeypatch):
    monkeypatch.setenv("GIT_CEILING_DIRECTORIES", str(tmp_path.parent))
    found = versions(tmp_path)
    assert (found.software, found.protocol) == (UNKNOWN, 0)
    assert found.problem


def test_no_git_is_unknown(repo, monkeypatch, tmp_path):
    repo.protocol("a")
    monkeypatch.setenv("PATH", str(tmp_path))
    found = repo.versions()
    assert (found.software, found.protocol) == (UNKNOWN, 0)
    assert "git" in found.problem


def test_slow_git_is_unknown(repo, monkeypatch):
    def slow(*args, **kwargs):
        raise subprocess.TimeoutExpired("git", 1)

    repo.protocol("a")
    monkeypatch.setattr(definition.subprocess, "run", slow)
    assert repo.versions().protocol == 0


def test_release_file_wins_over_git(repo):
    repo.protocol("a")
    repo.write("release.json", json.dumps({"version": "abc1234", "protocol": 12}))
    found = repo.versions()
    assert (found.software, found.protocol) == ("abc1234", 12)


@pytest.mark.parametrize(
    "text",
    [
        "", "[]", "{}", '{"version": "a", "protocol": 0}', '{"version": "a", "protocol": "3"}',
        '{"version": "a", "protocol": true}', '{"version": 5, "protocol": 3}',
        '{"version": "a", "protocol": 65536}',
    ],
)
def test_bad_release_file_is_unknown(repo, text):
    repo.protocol("a")
    repo.write("release.json", text)
    found = repo.versions()
    assert (found.software, found.protocol) == (UNKNOWN, 0)
    assert found.problem

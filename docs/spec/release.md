# Releases and updates

The host program and the firmware must have the same protocol version, so they
are released and updated together, in one zip. The zip carries its own updater.
A web server (a separate project) can take the zip from the user and run the
updater; it can also be run by hand.

## Making a release

From the workspace folder, with everything committed and pushed to `main`:

```sh
west build -p -b cyd/esp32/procpu znc-pendant/app
python znc-pendant/scripts/release.py
```

`release.py` does not build the firmware. Use `-p` (a clean build) so options
from an earlier debug build are not kept; the script cannot detect those.

| Option | Meaning |
|--------|---------|
| `--firmware PATH` | Default `build/zephyr/znc-pendant.bin` in the workspace folder |
| `--out DIR` | Default `release-out` in the workspace folder |
| `--allow-unmerged` | For testing only: allow a commit that is not in `origin/main`, with a warning |

It writes `znc-pendant-<version>.zip` and prints its path. Everything except the
firmware comes from the commit, not the working tree. It refuses:

- uncommitted changes or untracked files;
- a commit that is not in `origin/main` as last fetched (it does not fetch). The
  protocol version is a commit count, so two branches can use the same number
  for different protocols;
- an unknown version or protocol (a shallow clone, for example);
- a firmware file that is damaged, for another board or flash offset, or not
  from this commit and protocol.

It then checks the zip with the updater's own checks. The same commit and
firmware file give an identical zip with the same Python and zlib.

## Zip format

There is no top folder; these are at the root of the zip:

| Path | Contents |
|------|----------|
| `release.json` | The manifest |
| `update.py` | The updater (`release/update.py` in the repository) |
| `firmware/znc-pendant.bin` | Firmware, flashed whole at 0x1000 |
| `host/` | `bin`, `znc_pendant_host`, `hal` and `axis`; no tests or simulator |
| `protocol/protocol.toml` | Protocol definition, which the host reads |

```json
{
  "format": 1,
  "version": "49185c5",
  "protocol": 3,
  "files": {"update.py": "<sha256, lower-case hex>", "...": "..."}
}
```

`version` is the git hash, 7 to 40 hex digits. `protocol` is 1 to 65535.
`files` lists every file except `release.json`.

The firmware file has a version block at a fixed offset and ends with a SHA-256
of the rest; see [Firmware image](image.md) for the layout. Its version and
protocol must match the manifest.

The hashes catch damaged or mixed-up files. They are not signatures and do not
prove who built the release.

## The updater

```sh
python3 update.py --port /dev/serial/by-id/<port> [--root DIR] [--skip-flash]
python3 update.py --check
python3 update.py --port /dev/serial/by-id/<port> [--root DIR] --rollback
```

Run it from the extracted zip, as the user that runs LinuxCNC, not with `sudo`.
It needs Python 3.11 or later on Linux and esptool 4 or later, and that user in
`dialout`. It looks for `esptool` and `esptool.py` on `PATH`, then in
`~/.local/bin` (which services often do not have on `PATH`), then
`python3 -m esptool`.

| Option | Meaning |
|--------|---------|
| `--port` | The pendant's serial port. Required except with `--check` or `--skip-flash`. |
| `--root` | Where releases are kept. Default `~/.local/share/znc-pendant`. |
| `--check` | Check the release and stop. Changes nothing and needs no port or esptool, so it can run while LinuxCNC is running. |
| `--skip-flash` | Install the host program only, for a pendant that already has this firmware. |
| `--rollback` | Go back to the previous release, firmware included. |

### Steps

| Step | What happens |
|------|--------------|
| `verify` | Checks the format, every hash, missing and extra files, paths, links, and the firmware's hash and version block. |
| `ready` | Takes the lock, finds esptool, and refuses if LinuxCNC (`milltask`, `linuxcncsvr`) or the host program is running, or the port is missing or in use. |
| `install` | Copies the release to `<root>/releases/<version>` and checks the copy. |
| `flash` | Checks again that the pendant is free, writes the firmware, and checks it against the flash. |
| `switch` | Points `<root>/current` at the new release in one atomic step, and `<root>/previous` at the old one. |
| `prune` | Deletes releases other than those two. |

`--rollback` runs `ready`, then `verify` on the previous release, then `flash`,
`switch` and `prune`. A second rollback undoes the first.

The port check only sees processes the user is allowed to inspect, so it can
miss a port held by root or another user.

### Folders

```
~/.local/share/znc-pendant/
├── current -> releases/<version>
├── previous -> releases/<version>
├── releases/<version>/       the whole contents of the zip
└── lock
```

A different build of the version that is current or previous goes in
`<version>-2` and so on, so an installed release is never overwritten. The
updater refuses a git clone as its root and never touches `~/znc-pendant`.

### Output

One JSON object per line on stdout. Every line has the same keys:

```json
{"step": "flash", "state": "progress", "message": "Writing firmware", "percent": 40}
```

| Key | Values |
|-----|--------|
| `step` | A step above, or `update` |
| `state` | `start`, `progress`, `done` or `failed` |
| `message` | Text to show the user |
| `percent` | 0 to 100 while writing firmware, otherwise `null` |

After a failure the last line has the state `failed`. After a completed update
or rollback the last line is `update`, `done`; `--check` ends with `verify`,
`done`. Trust the exit code, not the last line: a crash or wrong options may
print no JSON.

Details go to stderr, including esptool's output, line for line as it wrote it
(line endings become `\n`), and its exit code if it fails. Read both pipes the whole
time, or the updater stops when one fills up. If the reader goes away, the
updater carries on.

### Exit codes

| Code | Meaning | Pendant's firmware |
|------|---------|--------------------|
| 0 | Done | New release (unless `--check` or `--skip-flash`) |
| 1 | Failed, for example disk full or no previous release | Not touched |
| 2 | Wrong options | Not touched |
| 3 | Bad release | Not touched |
| 4 | Not ready: LinuxCNC running, port missing, in use or not permitted, or another update running | Not touched |
| 5 | No usable esptool | Not touched |
| 6 | Failed while or after flashing | May be incomplete, or not match the host |

### After a failure

`current` is unchanged after any failure. Running the same command again is
always safe, including for a version that is already installed.

After exit code 6 the pendant may not start, or may refuse to work with the
host. The ESP32's boot ROM can always be flashed again over USB. Either run the
same update again, or put back the firmware that matches `current`:

```sh
python3 ~/.local/share/znc-pendant/current/update.py --port /dev/serial/by-id/<port>
```

Do not use `--rollback` for this: it goes to the release before `current`.

Do not stop the updater during `flash`. It gives up by itself if esptool runs
for more than 10 minutes.

## One-time setup

On the LinuxCNC PC, as the user that runs LinuxCNC and with LinuxCNC stopped:

1. Install esptool: `sudo apt install pipx`, then `pipx install esptool`.
2. Extract the first release into a new folder and run its updater by hand:

   ```sh
   python3 -m zipfile -e znc-pendant-<version>.zip znc-pendant-<version>
   python3 znc-pendant-<version>/update.py --port /dev/serial/by-id/<port>
   ```

3. Follow [Machine setup](../machine-setup.md) to point the machine at the release.

`host/bin/znc-pendant` follows every link to find its own folder, so a running
host stays in one release. After this, updates need no root access.

## Machine config

The updater never reads or changes the machine's `.ini` or its own HAL files.
[Machine setup](../machine-setup.md) is the runbook for them, and lists what to
change by hand for each release.

The pendant's HAL file is part of the release. The `.ini` loads it through
`current`, so an update or rollback switches it together with the host program:

```ini
[HAL]
HALFILE = ~/.local/share/znc-pendant/current/host/hal/znc-pendant.hal

[ZNC_PENDANT]
PORT = /dev/serial/by-id/<port>
```

The serial port is the machine's own, so it stays in the `.ini`. The web server
reads it from there, must not edit the `.ini` as part of an update, and should
link to the runbook before the user confirms.

## For the web server

Uploading a release means running its code as the server's user, on the PC that
controls the machine. The upload must need a login, and must be protected
against requests from other sites (CSRF). `--check` also runs code from the
zip, so it is not a safe way to test a file from someone untrusted.

### Showing the version

The server can read the version block itself, from an uploaded `.bin` or from
`firmware/znc-pendant.bin` in the zip, to show the version, protocol and board
before installing anything. This runs no code from the upload.
[Firmware image](image.md) gives the offset and layout. Check the SHA-256 at the
end of the file first. It detects corruption only; it is not a signature.

The server depends on the block's position and format 1, so neither changes
without changing the server first.

### Installing a `.bin` on its own

This is for a firmware change that leaves the protocol alone, or a test build.
The updater only takes the whole zip, so the server runs esptool itself:

1. Check the SHA-256, magic, format, board and flash offset. Refuse the file if
   any is wrong.
2. Compare its protocol with the host's, and warn if they differ or the
   firmware's is 0. The host's is `host_protocol` in the status file, or, when
   that is missing, `protocol` in `<root>/current/release.json`. If neither is
   there, say it could not be checked. With a mismatch the pendant can still be
   updated, but it shows `UPDATE NEEDED` and does not connect until the host
   matches.
3. Follow steps 3 to 6 of the [sequence](#sequence), with esptool in place of
   the updater. Read the status file before stopping LinuxCNC, because the host
   removes it when it exits. Check that nothing else has the port open.
4. Write the whole file at 0x1000, hash included (esptool 5 spelling; esptool 4
   uses `write_flash`):

   ```sh
   esptool --chip esp32 --port <port> --baud 460800 write-flash 0x1000 znc-pendant.bin
   ```

   After a failure, write it again: the pendant may not start until it succeeds.

Hold an exclusive `flock` on `<root>/lock` while doing this, so it cannot run at
the same time as the updater. `<root>/current` does not change, so it no longer
says which firmware is on the pendant; the status file does. Installing or
rolling back a zip afterwards works as usual.

### Extracting the zip

The updater cannot protect against a bad zip while it is being extracted, so
the server must:

- limit the upload size, the number of entries and the total extracted size,
  counting bytes as they are written, not from the zip's headers (16 MiB and
  1000 entries is plenty);
- extract into a new, empty folder that only its user can access, outside
  `<root>` and not served over HTTP;
- refuse absolute paths, `..`, backslashes, duplicate names, links, and
  anything else that is not a regular file or folder;
- not change the contents or add files, since the updater refuses extra ones.

File modes do not matter: the updater sets them.

### Sequence

1. Take the upload and extract it.
2. Run `python3 update.py --check`. Stop and show the message if it fails.
   LinuxCNC can still be running.
3. Show the version and ask the user to confirm. Refuse if a program is running
   or the machine is moving.
4. Stop LinuxCNC and wait until it has fully exited. Exit code 4 straight after
   this can mean it is still closing; wait a few seconds and try again.
5. Run `python3 update.py --port <port>` with an argument list, not through a
   shell. Show each JSON line. Use the same port as `[ZNC_PENDANT]PORT`
   in the machine's `.ini`. Do not run it with a short timeout, and do not
   let a closed browser tab or a server restart kill it.
6. On exit code 0, start LinuxCNC. On 1 to 5 the pendant was not touched and
   the old release is still in place, so start LinuxCNC again and show the
   message. On 6, offer to run the update again or to put back the current
   release's firmware (above) before starting LinuxCNC.
7. Delete the extracted folder.
8. Check the link in the status file (below).

For a rollback, do steps 3 to 6 with
`python3 <root>/current/update.py --port <port> --rollback`.

### Status file

While it runs, the host keeps `$XDG_RUNTIME_DIR/znc-pendant.json` up to date:

| Key | Meaning |
|-----|---------|
| `host_version` | Host's git version |
| `host_protocol` | Host's protocol version |
| `link` | `true` while the pendant is connected |
| `pendant_version` | Firmware's git version |
| `pendant_protocol` | Firmware's protocol version |

A version is `null` when it is not known. The host removes the file when it
exits normally; after a crash an old one can remain. The server must run as the
same user to find it.

## Tests

`host/tests/test_release.py` runs the updater with a fake esptool and fake
process checks, and builds releases from a temporary repository. It never opens
the pendant's serial port.

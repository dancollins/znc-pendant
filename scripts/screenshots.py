import argparse
import base64
import subprocess
from pathlib import Path

from PIL import Image


def capture(exe):
    out = subprocess.run(
        [exe, "--stop_at=30"], capture_output=True, text=True, timeout=120, check=False
    ).stdout
    shots = {}
    name = None
    for line in out.splitlines():
        if line.startswith("SHOT-BEGIN "):
            _, name, w, h = line.split()
            shots[name] = (int(w), int(h), bytearray())
        elif line.startswith("SHOT-END "):
            name = None
        elif name is not None:
            shots[name][2].extend(base64.b64decode(line))
    return shots


def save(shots, outdir, scale):
    outdir.mkdir(parents=True, exist_ok=True)
    for name, (w, h, data) in shots.items():
        rgb = bytearray(len(data))
        rgb[0::3], rgb[1::3], rgb[2::3] = data[2::3], data[1::3], data[0::3]
        img = Image.frombytes("RGB", (w, h), bytes(rgb))
        if scale > 1:
            img = img.resize((w * scale, h * scale), Image.Resampling.NEAREST)
        path = outdir / f"{name}.png"
        img.save(path)
        print(path)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--exe", default="build-sim/zephyr/zephyr.exe")
    p.add_argument("--out", default="znc-pendant/docs/screenshots")
    p.add_argument("--scale", type=int, default=2)
    a = p.parse_args()
    save(capture(a.exe), Path(a.out), a.scale)


if __name__ == "__main__":
    main()

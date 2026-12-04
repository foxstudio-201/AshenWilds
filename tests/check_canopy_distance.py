"""Compare the same authored leaf cells across the eighth chunk boundary."""
from pathlib import Path
import sys

from PIL import Image, ImageChops, ImageStat

from check_cape_art import Replay
from check_inventory import fixture, quit_world


def capture(exe, profile, folder, camera_z):
    path = fixture(profile, folder)
    edits = []
    for x in range(60, 86, 2):
        for y in range(89, 101, 2):
            z = -116
            key = (1 << 60) | (x << 34) | ((z & 0xffffff) << 10) | (y + 300)
            edits.append(f"{key} 9")
    path.write_text(
        'ASHEN_WORLD_5\n"Canopy boundary" 1 527 1 1 1\n'
        f"72.5 92.5 {camera_z} 0 0 0 100 0\n"
        f"{len(edits)} 0 0 0 " + "0 0 " * 36 + "300 0 1 15\n"
        + "\n".join(edits) + "\n", encoding="utf8")
    (folder / "graphics.cfg").write_text(
        "AWG2\nviewDistance 5\nwindowWidth 1280\nwindowHeight 720\nrenderScale 2\n"
        "fog 0\nclouds 0\nshadows 0\nbloom 0\nbounce 0\nrays 0\nvsync 0\n")
    replay = Replay()
    for key in (257, 264, 257, 257):
        replay.key(key)
    replay.shot(420)
    quit_world(replay)
    replay.run(exe, folder, "--resume-replay")
    with Image.open(folder / "frame-01.png") as image:
        return image.convert("RGB").crop((555, 311, 725, 398))


def difference(a, b):
    return sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 3


def run(exe, profile, root):
    near = capture(exe, profile, root / "ring8", 15.98)
    far = capture(exe, profile, root / "ring9", 16.02)
    control = capture(exe, profile, root / "ring9-control", 16.06)
    change, drift = difference(near, far), difference(far, control)
    assert change > max(1., 4 * drift), (change, drift)
    print(f"PASS: leaf transition at chunk 9 ({change:.2f}), same-ring drift {drift:.2f}")


if __name__ == "__main__":
    run(*(Path(p).resolve() for p in sys.argv[1:]))

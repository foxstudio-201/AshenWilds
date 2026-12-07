"""Mine a block inside a sealed deep cave and capture the exposed faces."""
from pathlib import Path
import sys
from PIL import Image, ImageStat

from check_cape_art import Replay
from check_inventory import fixture, open_world, quit_world


def voxel_key(x, y, z):
    return ((y + 300) * 160 + z) * 160 + x


def run(exe, source, cave_save, output):
    world = fixture(source, output)
    rows = cave_save.read_text("utf-8").splitlines()
    fields = rows[3].split()
    edits_count, water_count = int(fields[0]), int(fields[1])
    edits = dict(tuple(map(int, row.split())) for row in rows[4:4 + edits_count])
    water = rows[4 + edits_count:4 + edits_count + water_count]

    x0, y0, z0 = 46, -84, 112
    assert edits.get(voxel_key(x0, y0, z0)) != 0, "replay fixture already has a mined floor"
    fields[0] = str(len(edits))
    fields[1] = str(water_count)
    fields[2:4] = ["0", "0"]
    fields[4:6] = ["3", "1"]
    fields[76:] = ["100", "0", "0", "15"]
    rows[1] = '"Deep chamber" 0 138921 1 1'
    rows[2] = "46.5 -84 113.84 0 -0.88 1 100 0"
    rows[3] = " ".join(fields)
    world.write_text("\n".join(rows[:4] + [f"{k} {v}" for k, v in edits.items()] + water) + "\n", "utf-8")

    replay = Replay()
    open_world(replay)
    replay.shot(20)
    replay.f += 3
    replay.event(replay.f, 6, 0)
    replay.shot(1)
    replay.shot(2)
    replay.f += 70
    replay.event(replay.f, 5, 0)
    replay.shot(20)
    quit_world(replay)
    replay.run(exe, output, "--resume-replay")

    saved = world.read_text("utf-8").splitlines()
    count = int(saved[3].split()[0])
    after = dict(tuple(map(int, row.split())) for row in saved[4:4 + count])
    assert after[voxel_key(x0, y0, z0)] == 0, "deep-cave target block was not mined"
    for frame in (2, 3, 4, 5):
        with Image.open(output / f"frame-{frame:02d}.png") as screenshot:
            exposed = screenshot.convert("RGB").crop((450, 250, 820, 520))
            means = ImageStat.Stat(exposed).mean
            assert max(means) < 25, (frame, means)
    log = output.with_suffix(".log").read_text(errors="replace").lower()
    assert "failed to compile" not in log and "shader compilation failed" not in log
    print("PASS: mined a deep-cave block; captured its newly exposed, flood-lit faces.")


if __name__ == "__main__":
    run(*(Path(arg).resolve() for arg in sys.argv[1:5]))

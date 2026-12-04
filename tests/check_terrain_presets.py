from pathlib import Path
import sys

from check_cape_art import Replay
from check_world_modes import profile


def run(exe, source, output):
    seed = "-4172144997902289642"
    for preset, name in enumerate(("Default", "Superflat", "LargeBiomes", "Amplified", "FloatingIslands")):
        folder = output / name
        profile(source, folder)
        replay = Replay()
        replay.key(257)
        replay.key(257)
        replay.f += 40
        replay.click(575, 365)
        replay.text(name)
        replay.click(830, 267)
        replay.click(814, 341)
        replay.text(seed)
        if preset == 4:
            replay.click(867, 403)
        else:
            for _ in range(preset):
                replay.click(1134, 403)
        replay.shot()
        replay.click(810, 551)
        replay.shot(390)
        replay.key(256)
        replay.click(630, 447)
        replay.key(265)
        replay.key(257)
        replay.run(exe, folder, "--resume-replay")
        save, = (folder / "worlds").glob("*.realm")
        header, recipe = save.read_text("utf8").splitlines()[:2]
        assert header == "ASHEN_WORLD_5" and recipe == f'"{name}" 1 {seed} 1 1 {preset}', (header, recipe)
        log = folder.with_suffix(".log").read_text("utf8", errors="replace")
        assert f"playable seed {seed}" in log, name
        print(f"PASS: {name} created and entered with seed {seed}", flush=True)


if __name__ == "__main__":
    run(*(Path(argument).resolve() for argument in sys.argv[1:]))

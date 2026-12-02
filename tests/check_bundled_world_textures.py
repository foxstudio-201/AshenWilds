from pathlib import Path
from shutil import copytree
from tempfile import TemporaryDirectory
from unittest.mock import patch
import os
import sys

from PIL import Image, ImageChops, ImageStat
from check_cape_art import Replay
from check_cave_mining import voxel_key
from check_inventory import fixture, quit_world


def paint_test_tile(path):
    with Image.open(path) as original:
        tile = Image.new("RGBA", original.size, (255, 0, 255, 255))
        tile.putalpha(original.convert("RGBA").getchannel("A"))
    tile.save(path)


def render(exe, source, profile, appdata):
    save = fixture(source, profile)
    rows = next((source/"worlds").glob("*.realm")).read_text("utf-8").splitlines()
    edits = {voxel_key(x,145,z):1 for x in range(38,55) for z in range(97,121)}
    for x,kind in enumerate((9,10,19,20,21,22,279),43):
        edits[voxel_key(x,146,109)] = kind
    fields = rows[3].split()
    fields[:4] = [str(len(edits)),"0","0","0"]
    fields[4:76] = ["0"]*72
    fields[76:] = ["305","0","0","15"]
    data = [rows[0], '"Bundle trial" 1 138921 1 1', "46.5 146.0001 114.4 0 -0.12 0 100 0",
            " ".join(fields), *(f"{k} {v}" for k,v in edits.items())]
    save.write_text("\n".join(data)+"\n","utf-8")
    replay = Replay()
    replay.key(257)
    replay.shot(16)
    for key in (264,257,257):
        replay.key(key)
    replay.shot(150)
    quit_world(replay)
    with patch.dict(os.environ, {"LOCALAPPDATA":str(appdata)}):
        replay.run(exe, profile, "--resume-replay")
    log = profile.with_suffix(".log").read_text(errors="replace").replace("\\","/").lower()
    assert "/media/" not in log and "failed to compile" not in log
    for name in ("leaves","bark","grass","fern","wild_sharp_grass"):
        assert f"assets/textures/world/tiles/{name}.png" in log,name
    assert float(save.read_text("utf-8").splitlines()[3].split()[76]) > 305
    frames = []
    for n in (1,2):
        with Image.open(profile/f"frame-{n:02d}.png") as shot:
            frames.append(shot.convert("RGB"))
    return frames


def run(exe, source):
    with TemporaryDirectory(prefix="ashen-world-tiles-") as temp:
        work = Path(temp)
        portable = work/"game"
        copytree(exe.parent, portable)
        appdata = work/"userdata"
        appdata.mkdir()
        baseline = render(portable/exe.name, source, work/"baseline", appdata)
        media = appdata/"AshenWilds/media"
        key = "0123456789abcdef"
        decoy = media/key/"textures"
        decoy.mkdir(parents=True)
        (media/"active.txt").write_text(key+"\n","ascii")
        tiles = portable/"assets/textures/world/tiles"
        for name in ("grass","leaves","bark","fern","realm_atlas"):
            with Image.open(tiles/(name+".png")) as original:
                Image.new("RGBA",original.size,"magenta").save(decoy/(name+".png"))
        conflict = render(portable/exe.name, source, work/"conflict", appdata)
        for a,b in zip(baseline,conflict):
            assert max(ImageStat.Stat(ImageChops.difference(a,b)).mean)<.75
        for name in ("grass","leaves","masonry"):
            paint_test_tile(tiles/(name+".png"))
        local = render(portable/exe.name, source, work/"edited", appdata)
        changes = [max(ImageStat.Stat(ImageChops.difference(a,b)).mean) for a,b in zip(baseline,local)]
        assert min(changes)>2,changes
        print(f"PASS: title and gameplay ignore the old active pack and respond to edits in world/tiles. RGB differences {changes}.")


if __name__ == "__main__":
    run(*(Path(p).resolve() for p in sys.argv[1:3]))

"""Import the four additional Berk breeds from the 0.16.10 Fabric port asset archive.

blender -b -P import_dragons.py -- <port.jar> <blend output> <game dragon folder> --berk-port
"""
import io
import json
from pathlib import Path
import struct
import tempfile
from zipfile import ZipFile

import numpy as np

from paint_dragon_skins import area_sample, read_image, save_image


BREEDS = ("hotburple", "rumblehorn", "changewing", "thunderdrum")


def wing_poses(rig):
    """Use this species' authored folded and gliding poses for both bank directions."""
    stream = io.BytesIO(rig.read_bytes())
    def integer(fmt):
        return struct.unpack("<" + fmt, stream.read(struct.calcsize("<" + fmt)))[0]
    def string():
        return stream.read(integer("H")).decode().lower()
    assert stream.read(4) == b"DRG1"
    joints, clips = integer("I"), integer("I")
    names, rest, sides = [], [], []
    for i in range(joints):
        name = string()
        parent = integer("i")
        names.append(name)
        side = sides[parent] if parent >= 0 else None
        if name.startswith(("leftwing", "lefthindwing")):
            side = "left"
        if name.startswith(("rightwing", "righthindwing")):
            side = "right"
        sides.append(side)
        rest.append(stream.read(40))
        stream.seek(integer("I") * 36, 1)
    poses = {}
    for _ in range(clips):
        state = string().split(".")[-1]
        stream.read(4)
        tracks = integer("H")
        frame = rest.copy()
        for _ in range(tracks):
            joint, count = integer("H"), integer("H")
            frame[joint] = stream.read(40)
            stream.seek((count - 1) * 40, 1)
        poses[state] = frame
    roll, fold = bytearray(b"ROL1"), bytearray(b"FLD1")
    for i, side in enumerate(sides):
        if side is None:
            continue
        name = names[i].encode()
        key = struct.pack("<H", len(name)) + name
        tucked, open_wing = poses["idle"][i], poses["glide"][i]
        fold.extend(key + tucked)
        roll.extend(key + (tucked + open_wing if side == "left" else open_wing + tucked))
    rig.with_suffix(".fold").write_bytes(fold)
    rig.with_suffix(".roll").write_bytes(roll)


def import_breeds(archive, blends, game, convert):
    assets = "assets/isleofberk/"
    with ZipFile(archive) as pack, tempfile.TemporaryDirectory() as work:
        def model(path):
            return json.loads(pack.read(assets + "geckolib/models/" + path + ".geo.json"))["minecraft:geometry"][0]
        for name in BREEDS:
            entries = json.loads(pack.read(f"data/isleofberk/dragon_variants/{name}.json"))["variants"]
            textures = list(dict.fromkeys(entry["name"] for entry in entries))
            skins = []
            for index, texture in enumerate(textures):
                source = Path(work) / (texture + ".png")
                source.write_bytes(pack.read(f"{assets}textures/dragons/{name}/{texture}.png"))
                relative = Path(name + ".png") if index == 0 else Path("skins") / f"{name}_{texture}.png"
                pixels = area_sample(read_image(source)).round().clip(0,255).astype(np.uint8)
                (game / relative).parent.mkdir(parents=True, exist_ok=True)
                save_image(game / relative, pixels)
                if index:
                    skins.append(relative.as_posix())
            (game / (name + ".skins")).write_text("\n".join(skins) + "\n", encoding="utf8")
            animations = json.loads(pack.read(f"{assets}geckolib/animations/dragons/{name}.animation.json"))
            convert(name, model("dragons/" + name), game / (name + ".png"), animations["animations"],
                    blends / (name + ".blend"), dragon=True)
            wing_poses(game / (name + ".rig"))

            egg = "egg_" + name
            texture = game / "textures/egg" / name / (egg + ".png")
            texture.parent.mkdir(parents=True, exist_ok=True)
            texture.write_bytes(pack.read(f"{assets}textures/egg/{name}/{egg}.png"))
            dimensions = struct.unpack(">II", texture.read_bytes()[16:24])
            shape = {(64,32): "large", (64,33): "medium"}[dimensions]
            (blends / "eggs").mkdir(exist_ok=True)
            convert(egg, model(f"egg/{shape}_egg_model"), texture, {}, blends / "eggs" / (egg + ".blend"), egg=True)
        notices = game / "berk-port"
        notices.mkdir(exist_ok=True)
        for name in ("NOTICE.md", "LICENSE_isleofberk"):
            (notices / name).write_bytes(pack.read(name))

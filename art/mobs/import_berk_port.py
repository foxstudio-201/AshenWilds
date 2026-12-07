"""Import the four additional Berk breeds from the 0.16.10 Fabric port asset archive.

blender -b -P import_dragons.py -- <port.jar> <blend output> <game dragon folder> --berk-port
"""
import io
import json
from pathlib import Path
import struct
from zipfile import ZipFile

import bpy
from mathutils import Quaternion, Vector

from paint_dragon_skins import read_image, save_image
from berk_dragon_art import FLIGHTS, paint_coat, rebuild_geometry


BREEDS = ("hotburple", "rumblehorn", "changewing", "thunderdrum")


def reference_poses(path, size):
    stream = io.BytesIO(path.read_bytes()[4:])
    poses = {}
    while marker := stream.read(2):
        name = stream.read(int.from_bytes(marker,"little")).decode()
        poses[name] = stream.read(size)
    return poses


def rig_tracks(rig):
    stream=io.BytesIO(rig.read_bytes())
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
    return names,rest,sides,poses


def wing_poses(rig):
    names,rest,sides,poses=rig_tracks(rig)
    roll, fold = bytearray(b"ROL1"), bytearray(b"FLD1")
    reference, scale, _ = FLIGHTS[rig.stem]
    source_names,source_rest,_,_=rig_tracks(rig.with_name(reference+".rig"))
    bind=dict(zip(source_names,source_rest))
    old_fold = reference_poses(rig.with_name(reference+".fold"),40)
    old_roll = reference_poses(rig.with_name(reference+".roll"),80)
    # Use the template artist's ground and banking angles on the matching chain.
    # Translation comes from the new, resized skeleton (especially the shoulder).
    def retarget(value, i):
        p0=struct.unpack_from("<3f",bind[names[i]])
        p1=struct.unpack_from("<3f",rest[i])
        p=struct.unpack_from("<3f",value)
        return struct.pack("<3f",*(b+(v-a)*scale for a,b,v in zip(p0,p1,p)))+value[12:]
    for i, side in enumerate(sides):
        if side is None:
            continue
        name = names[i].encode()
        key = struct.pack("<H", len(name)) + name
        tucked, open_wing = poses["idle"][i], poses["glide"][i]
        bank = tucked + open_wing if side == "left" else open_wing + tucked
        if names[i] in old_fold:
            tucked = retarget(old_fold[names[i]],i)
            source_bank = old_roll[names[i]]
            bank = retarget(source_bank[:40],i)+retarget(source_bank[40:],i)
        fold.extend(key + tucked)
        roll.extend(key + bank)
    rig.with_suffix(".fold").write_bytes(fold)
    rig.with_suffix(".roll").write_bytes(roll)


def set_blender_ground_pose(name,model,game):
    """Keep the breathing idle, with the same wing origins and angles as the game."""
    rig=bpy.data.objects[name]
    action=rig.animation_data.action.copy()
    action.name=name+".ground_idle"
    rig.animation_data.action=action
    rig.animation_data.action_slot=action.slots[0]
    bag=action.layers[0].strips[0].channelbag(action.slots[0])
    fold=reference_poses(game/(name+".fold"),40)
    bpy.context.scene.frame_set(1)
    for pb in rig.pose.bones:
        if pb.name.lower() not in fold:continue
        p=struct.unpack("<10f",fold[pb.name.lower()])
        local=pb.parent.bone.matrix_local.inverted()@pb.bone.matrix_local
        rest_q=local.to_quaternion()
        correction=rest_q.inverted()@Quaternion((p[6],*p[3:6]))@pb.rotation_quaternion.inverted()
        for prop,count in (("rotation_quaternion",4),("location",3),("scale",3)):
            path=pb.path_from_id(prop)
            curves=[bag.fcurves.find(path,index=i) for i in range(count)]
            times=sorted({1.,*(k.co.x for curve in curves if curve for k in curve.keyframe_points)})
            current=tuple(getattr(pb,prop))
            values=[tuple(curve.evaluate(t) if curve else val for curve,val in zip(curves,current)) for t in times]
            offset=rest_q.inverted()@(Vector(p[:3])-local.translation)-pb.location
            scale=Vector(p[7:])-pb.scale
            for curve in curves:
                if curve:bag.fcurves.remove(curve)
            curves=[bag.fcurves.new(path,index=i) for i in range(count)]
            for t,v in zip(times,values):
                v=correction@Quaternion(v) if prop=="rotation_quaternion" else Vector(v)+(offset if prop=="location" else scale)
                for curve,component in zip(curves,v):
                    curve.keyframe_points.insert(t,component,options={"FAST"}).interpolation="LINEAR"
            for curve in curves:curve.update()
    bpy.context.scene.frame_set(1)
    bpy.context.scene["asset_source"]="Ashen Wilds sculpture with Isle of Berk body animation and wing rigs"
    bpy.ops.wm.save_as_mainfile(filepath=str(model),compress=True)


def import_breeds(archive, blends, game, convert):
    assets = "assets/isleofberk/"
    with ZipFile(archive) as pack:
        def model(path):
            return json.loads(pack.read(assets + "geckolib/models/" + path + ".geo.json"))["minecraft:geometry"][0]
        for name in BREEDS:
            entries = json.loads(pack.read(f"data/isleofberk/dragon_variants/{name}.json"))["variants"]
            textures = list(dict.fromkeys(entry["name"] for entry in entries))
            skins = []
            template=FLIGHTS[name][0]
            reference_pixels=read_image(game/(template+".png"))
            for index, texture in enumerate(textures):
                relative = Path(name + ".png") if index == 0 else Path("skins") / f"{name}_{texture}.png"
                pixels = paint_coat(name,index,reference_pixels)
                (game / relative).parent.mkdir(parents=True, exist_ok=True)
                save_image(game / relative, pixels)
                if index:
                    skins.append(relative.as_posix())
            (game / (name + ".skins")).write_text("\n".join(skins) + "\n", encoding="utf8")
            animations = json.loads(pack.read(f"{assets}geckolib/animations/dragons/{name}.animation.json"))
            geometry = model("dragons/"+name)
            wing_clips = json.loads(pack.read(f"{assets}geckolib/animations/dragons/{template}.animation.json"))["animations"]
            rebuild_geometry(name,geometry,model("dragons/"+template),animations["animations"],wing_clips)
            convert(name, geometry, game / (name + ".png"), animations["animations"],
                    blends / (name + ".blend"), dragon=True)
            wing_poses(game / (name + ".rig"))
            set_blender_ground_pose(name,blends/(name+".blend"),game)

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

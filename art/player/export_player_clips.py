"""Bake the evaluated Player rig and Blender clips into the two runtime GLBs.

Run with Blender in background, passing the Player/blend directory after --.
"""
import json
import math
import struct
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix

source = Path(sys.argv[sys.argv.index("--") + 1])
out = Path(__file__).resolve().parents[2] / "assets/models"
scene_axis = Matrix.Rotation(-math.pi / 2, 4, "X")
clips = {}
for folder in ("simple", "controll/One-Handed Sword"):
    for file in sorted((source / "animation" / folder).glob("*.blend")):
        if file.stem.startswith("Player"):
            continue
        bpy.ops.wm.open_mainfile(filepath=str(file), use_scripts=False)
        scene = bpy.context.scene
        rig = bpy.data.objects["Armature"]
        frames = []
        for frame in range(scene.frame_start, scene.frame_end + 1):
            scene.frame_set(frame)
            frames.append({b.name: b.matrix.copy() for b in rig.pose.bones if b.bone.use_deform})
        clips[file.stem] = frames, scene.render.fps / scene.render.fps_base

# A saved pose can contain unkeyed joint edits. Read it before setting any frames.
bpy.ops.wm.open_mainfile(filepath=str(source / "Player_Nam - Copy.blend"), use_scripts=False)
rig = bpy.data.objects["Armature"].evaluated_get(bpy.context.evaluated_depsgraph_get())
clips["BlockCarry"] = ([{b.name: b.matrix.copy() for b in rig.pose.bones if b.bone.use_deform}], 24)

for gender, name in (("Nam", "player"), ("Nu", "player_female")):
    bpy.ops.wm.open_mainfile(filepath=str(source / f"Player_{gender}.blend"), use_scripts=False)
    rig = bpy.data.objects["Armature"]
    if bpy.context.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.select_all(action="DESELECT")
    rig.data.pose_position = "REST"
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.parent == rig and not o.hide_render]
    # Bake metre units into the mesh and bind skeleton for raylib's skin loader.
    for mesh in meshes:
        transform = mesh.matrix_world.copy()
        mesh.parent = None
        mesh.data = mesh.data.copy()
        mesh.data.transform(transform, shape_keys=True)
        if mesh.name.startswith("Mí mắt"):
            # Carry the Blender blink shape deltas in the unused second UV set.
            keys = mesh.data.shape_keys
            keys.animation_data_clear()
            basis, *shapes = keys.key_blocks
            for shape in shapes:
                shape.value = 0
            blink_uv = mesh.data.uv_layers.new(name="BlinkDelta", do_init=False)
            for loop in mesh.data.loops:
                i = loop.vertex_index
                dz = sum(shape.data[i].co.z - basis.data[i].co.z for shape in shapes)
                blink_uv.data[loop.index].uv = (dz, 0)
        if gender == "Nam" and mesh.name == "Ngực":
            # This mesh includes weights for the Blender gender switch. The game
            # ships separate bodies, so the male chest follows its rigid torso.
            vertices = list(range(len(mesh.data.vertices)))
            for group in mesh.vertex_groups:
                group.remove(vertices)
            mesh.vertex_groups["spine_02"].add(vertices, 1.0, "REPLACE")
        mesh.matrix_world = Matrix.Identity(4)
        mesh.select_set(True)
    scale = rig.matrix_world.copy()
    rig.animation_data_clear()
    rig.data.transform(scale)
    rig.matrix_world = Matrix.Identity(4)
    for mesh in meshes:
        mesh.parent = rig
    rig.select_set(True)
    bpy.context.view_layer.update()
    file = out / (name + ".glb")
    bpy.ops.export_scene.gltf(filepath=str(file), use_selection=True, export_def_bones=True,
                              export_animations=False, export_skins=True, export_morph=False,
                              export_rest_position_armature=True)
    data = file.read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    doc = json.loads(data[20:20 + size])
    buf = bytearray(data[28 + size:])
    def accessor(values, kind):
        arr = np.array(values, dtype="<f4")
        offset = len(buf)
        buf.extend(arr.tobytes())
        view = len(doc["bufferViews"])
        doc["bufferViews"].append(dict(buffer=0, byteOffset=offset, byteLength=arr.nbytes))
        entry = dict(bufferView=view, componentType=5126, count=len(arr), type=kind)
        if kind == "SCALAR":
            entry.update(min=[float(arr.min())], max=[float(arr.max())])
        doc["accessors"].append(entry)
        return len(doc["accessors"]) - 1
    nodes = doc["nodes"]
    parents = {j:i for i,node in enumerate(nodes) for j in node.get("children", [])}
    joints = doc["skins"][0]["joints"]
    doc["animations"] = []
    for clip, (frames, fps) in clips.items():
        anim = dict(name=clip, channels=[], samplers=[])
        if len(frames) == 1:
            frames = frames * 2
        time = accessor([i/fps for i in range(len(frames))], "SCALAR")
        for joint in joints:
            bone = nodes[joint]["name"]
            if bone not in frames[0]:
                continue
            parent = nodes[parents[joint]]["name"] if joint in parents else None
            tracks = [[], [], []]
            previous = None
            for pose in frames:
                local = pose[parent].inverted() @ pose[bone] if parent in pose else scene_axis @ pose[bone]
                loc, rot, scl = local.decompose()
                if previous:
                    rot.make_compatible(previous)
                previous = rot.copy()
                tracks[0].append(tuple(loc * scale.to_scale().x))
                tracks[1].append((rot.x, rot.y, rot.z, rot.w))
                tracks[2].append(tuple(scl))
            for channel, values, kind in zip(("translation","rotation","scale"),tracks,("VEC3","VEC4","VEC3")):
                anim["channels"].append(dict(sampler=len(anim["samplers"]),target=dict(node=joint,path=channel)))
                anim["samplers"].append(dict(input=time,output=accessor(values,kind),interpolation="LINEAR"))
        doc["animations"].append(anim)
    doc["buffers"][0]["byteLength"] = len(buf)
    meta = json.dumps(doc,separators=(",",":")).encode()
    meta += b" " * (-len(meta)%4)
    file.write_bytes(struct.pack("<4sII",b"glTF",2,28+len(meta)+len(buf)) +
                     struct.pack("<I4s",len(meta),b"JSON") + meta + struct.pack("<I4s",len(buf),b"BIN\0") + buf)

"""Export the wing pose saved at frame 1, using Blender in background factory-startup mode.

blender -b --factory-startup --python export_roll_wings.py -- path/to/light_fury.blend
"""
import math
from pathlib import Path
import struct
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector


directory = Path(__file__).resolve().parents[2] / "assets/models/mobs/dragon"
axes = Matrix.Rotation(math.pi / 2, 4, "X")
mirror = Matrix.Diagonal(Vector((-1, 1, 1, 1)))
half_roll = Matrix.Diagonal(Vector((-1, -1, 1, 1)))


def is_shoulder(name):
    return name.startswith(("leftwing", "rightwing")) or name in {
        "leftarmbase", "rightarmbase", "wingal", "wingar"}


def spar_frame(data, rest, side):
    # Use the two cap centers, not the corners of the bounding box. Inclined
    # claws have a different longitudinal and thickness axis on each rig.
    centers = [sum((Vector(v[:3]) for v in data[k:k+6]), Vector()) / 6 for k in range(0, 36, 6)]
    start, end = max(((a, b) for i, a in enumerate(centers) for b in centers[:i]),
                     key=lambda pair: (pair[0] - pair[1]).length_squared)
    if start.length_squared > end.length_squared:
        start, end = end, start
    along = (end - start).normalized()
    up = rest.to_quaternion().inverted() @ Vector((0, side, 0))
    normals = [Vector(v[3:6]) for v in data[::6]]
    normal = max((n for n in normals if abs(n.dot(along)) < .5), key=lambda n: n.dot(up))
    across = normal.cross(along).normalized()
    frame = Matrix((along, across, along.cross(across))).transposed().to_4x4()
    frame.translation = start
    return frame


def read_rig(path):
    names, parents, roots, local, bind = [], [], [], [], []
    spars = {}
    with path.open("rb") as stream:
        magic, count, _ = struct.unpack("<3I", stream.read(12))
        assert magic == 0x31475244
        for i in range(count):
            size, = struct.unpack("<H", stream.read(2))
            name = stream.read(size).decode().lower()
            parent, x, y, z, qx, qy, qz, qw, sx, sy, sz, vertices = struct.unpack("<i10fI", stream.read(48))
            m = Matrix.LocRotScale(Vector((x, y, z)), Quaternion((qw, qx, qy, qz)), Vector((sx, sy, sz)))
            root = roots[parent] if parent >= 0 else -1
            roots.append(i if root < 0 and is_shoulder(name) else root)
            names.append(name)
            parents.append(parent)
            local.append(m)
            bind.append(bind[parent] @ m if parent >= 0 else m)
            if vertices == 36 and name.startswith(("rib.", "wingupper.", "wingelbow.")):
                data = list(struct.iter_unpack("<9f", stream.read(36 * vertices)))
                side = 1 if bind[roots[i]].translation.x > 0 else -1
                spars[i] = spar_frame(data, bind[i], side)
            else:
                stream.seek(36 * vertices, 1)
    return names, parents, roots, local, bind, spars


def opposite(name):
    for left, right in (("left", "right"), (".l", ".r"), ("farm2", "farm3"), ("tip2", "tip3")):
        if left in name:
            return name.replace(left, right)
        if right in name:
            return name.replace(right, left)
    raise ValueError(f"No matching wing joint for {name}")


def saved_wings(path):
    # Loading into a library without linking the armature into the evaluated scene
    # preserves the artist's saved Pose Mode edits, including unkeyed rib rotations.
    with bpy.data.libraries.load(str(path)) as (source, target):
        target.objects = ["light_fury"]
        target.scenes = source.scenes[:1]
    if target.scenes[0].frame_current != 1:
        raise ValueError("The saved reference must be on frame 1")
    rig = target.objects[0]
    result = {}
    for bone in rig.pose.bones:
        chain = [bone, *bone.parent_recursive]
        shoulders = [p for p in chain if is_shoulder(p.name.lower())]
        if not shoulders or shoulders[-1].name.lower() != "rightwingbase":
            continue
        chest = shoulders[-1].parent
        neutral = chest.bone.matrix_local @ chest.matrix.inverted() @ bone.matrix
        rest = bone.bone.matrix_local
        deform = axes.inverted() @ neutral @ rest.inverted() @ axes
        name = bone.name.lower()
        point = axes.inverted() @ neutral.translation
        result[name] = deform, point

        # Rotate the lower wing half a turn about the longitudinal line
        # between the two shoulder sockets. The opposite tips retain their
        # fore/aft position and fan spacing when seen from the side.
        socket = axes.inverted() @ shoulders[-1].bone.head_local
        other_socket = mirror @ socket
        other_point = other_socket + half_roll.to_3x3() @ (point - socket)
        other_deform = half_roll @ deform @ half_roll
        result[opposite(name)] = other_deform, other_point
    return result


def reference_joint(name, side, rib_count, root, parent, at_wrist):
    if name.startswith("rib."):
        rank = int(name.split(".")[2])
        index = 1 + round(5 * (rank - 1) / max(1, rib_count - 1))
        tip = ".tip" if name.endswith(".tip") and index == 6 else ""
        return f"rib.{side}.{index:02}{tip}"
    if root:
        return "wingupper." + side
    if at_wrist or "claw" in name:
        return "wingwrist." + side
    if parent:
        return "wingelbow." + side
    return "wingupper." + side


def fit_spar(goal, frame):
    # A rotated, non-uniformly scaled parent can introduce shear. The game
    # stores TRS, so fit the two cap centers and the fan plane in parent space.
    def basis(direction, chord):
        along = direction.normalized()
        normal = along.cross(chord).normalized()
        return Matrix((along, normal.cross(along), normal)).transposed()

    linear = goal.to_3x3()
    shaft, chord = frame.to_3x3().col[:2]
    scale = goal.to_scale()
    stretch = Matrix.Diagonal(scale)
    target = linear @ shaft
    rotation = basis(target, linear @ chord) @ basis(stretch @ shaft, stretch @ chord).transposed()
    scale *= target.length / (stretch @ shaft).length
    origin = goal @ frame.translation - rotation @ (Matrix.Diagonal(scale) @ frame.translation)
    return origin, rotation.to_quaternion(), scale


def export(path, reference):
    names, parents, roots, local, bind, spars = read_rig(path)
    rib_counts = {}
    for i, name in enumerate(names):
        if name.startswith("rib.") and not name.endswith(".tip"):
            root = roots[i]
            rib_counts[root] = max(rib_counts.get(root, 0), int(name.split(".")[2]))
    if not rib_counts:
        raise ValueError(f"No wing ribs in {path.name}")
    exact = path.stem == "light_fury"
    fury = path.stem in ("night_fury", "light_fury", "night_light")
    wrist = {root: bind[names.index(f"rib.{side}.01")].translation for root in rib_counts
             for side in ["l" if bind[root].translation.x < 0 else "r"]}
    tracks = {}
    for reflected in (True, False):
        solved = bind.copy()
        for i, name in enumerate(names):
            root = roots[i]
            if root < 0:
                continue
            p = parents[i]
            side = "l" if bind[root].translation.x < 0 else "r"
            source = name if fury else reference_joint(
                name, side, rib_counts[root], i == root, p == root,
                (bind[i].translation - wrist[root]).length < .4 * (wrist[root] - bind[root].translation).length)
            deformation, point = reference[opposite(source) if reflected else source]
            if reflected:
                deformation = mirror @ deformation @ mirror
                point = mirror @ point
            world = deformation @ bind[i]
            # Same rig: reproduce every saved anchor in the neutral chest frame.
            # Other rigs: use the same swing and twist, keeping their own bone lengths.
            world.translation = point if exact else solved[p] @ local[i].translation
            solved[i] = world

        # Match each actual upper rod to its lower partner. The cap frames
        # preserve the local shaft and chord axes even on asymmetric bind rigs.
        # Carry helper joints and the membrane attachments with their parents.
        keys = {}
        for i in range(len(names)):
            if roots[i] >= 0:
                keys[i] = (solved[parents[i]].inverted() @ solved[i]).decompose()
        actual = bind.copy()
        for i, key in keys.items():
            actual[i] = actual[parents[i]] @ Matrix.LocRotScale(*key)
        mates = {i: names.index(opposite(names[i])) for i in spars}
        for i, name in enumerate(names):
            if roots[i] < 0:
                continue
            p = parents[i]
            upper = (bind[roots[i]].translation.x > 0) == reflected
            key = keys[i]
            if upper and i in spars:
                mate = mates[i]
                pivot = actual[roots[i]].translation
                partner = actual[roots[mate]].translation
                around = Matrix.Translation(pivot) @ half_roll @ Matrix.Translation(-partner)
                goal = actual[p].inverted() @ around @ actual[mate] @ spars[mate] @ spars[i].inverted()
                key = fit_spar(goal, spars[i])
            actual[i] = actual[p] @ Matrix.LocRotScale(*key)
            xyz, q, scale = key
            tracks.setdefault(name, []).append((*xyz, q.x, q.y, q.z, q.w, *scale))
    data = bytearray(b"ROL1")
    for name, poses in tracks.items():
        key = name.encode()
        data.extend(struct.pack("<H", len(key)) + key)
        for pose in poses:
            data.extend(struct.pack("<10f", *pose))
    path.with_suffix(".roll").write_bytes(data)
    print(f"{path.stem}: {len(tracks)} wing joints")


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from dragon_membranes import wings

    reference = saved_wings(Path(sys.argv[sys.argv.index("--") + 1]).resolve())
    for path in sorted(directory.glob("*.rig")):
        if path.stem in wings and path.stem != "stinger":
            export(path, reference)

"""Export the Night Fury frame-1 wing fold into each dragon's own skeleton.

blender -b --factory-startup --disable-autoexec --python export_fold_wings.py -- path/to/night_fury.blend
"""
import sys
from pathlib import Path
import struct

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from dragon_membranes import wings
from export_roll_wings import axes, directory, read_rig


def open_model(path):
    bpy.ops.wm.open_mainfile(filepath=str(path), use_scripts=False)
    bpy.context.scene.frame_set(1)


def read_reference(path):
    open_model(path)
    names, parents, roots, _, bind, spars = read_rig(directory / "night_fury.rig")
    bones = {b.name.lower(): b for b in bpy.data.objects["night_fury"].pose.bones}
    world = bind.copy()
    for i, name in enumerate(names):
        if roots[i] < 0:
            continue
        chest = bones[names[parents[roots[i]]]]
        bone = bones[name]
        # Remove the chest's idle animation. The runtime supplies its own chest pose.
        neutral = chest.bone.matrix_local @ chest.matrix.inverted() @ bone.matrix
        world[i] = axes.inverted() @ neutral @ bone.bone.matrix_local.inverted() @ axes @ bind[i]
    return (dict(zip(names, bind)), dict(zip(names, world)),
            {names[i]: rail_orientation(world[i] @ frame) for i, frame in spars.items()})


def rail_orientation(matrix):
    # Preserve the actual shaft and membrane plane under nonuniform parent scale.
    shaft, across = matrix.to_3x3().col[:2]
    shaft = shaft.normalized()
    normal = shaft.cross(across).normalized()
    return Matrix((shaft, normal.cross(shaft), normal)).transposed().to_quaternion()


def caps(label, side, near):
    pair, _, index = label.partition(":")
    names = pair.split("|")
    bone = names[0] if side == "l" else names[-1].replace("left", "right")
    obj = bpy.data.objects[f"{bone}.cube.{int(index or 0)+1:02d}"]
    centers = [axes.inverted() @ (obj.matrix_world @ f.center) for f in obj.data.polygons]
    a, b = max(((a, b) for i, a in enumerate(centers) for b in centers[:i]),
               key=lambda ends: (ends[1] - ends[0]).length_squared)
    if (b - near).length_squared < (a - near).length_squared:
        a, b = b, a
    return obj.vertex_groups[0].name.lower(), a, b


def aim(start, end, goal_start, direction):
    q = (end - start).normalized().rotation_difference(direction.normalized())
    m = q.to_matrix().to_4x4()
    m.translation = goal_start - q @ start
    return m


def palm_direction(plan, side, start, end, pivot, direction, ref_rails, initial=None):
    # Short wings on a broad chest need more lateral clearance. Leave space
    # for the innermost rib to point back towards the body at the authored angle.
    sign = -1 if side == "l" else 1
    near = initial.inverted() @ end if initial is not None else end
    _, knuckle, tip = caps("Rib.L.01|Rib.R.01", side, near)
    inward = max(0., -sign * (ref_rails["rib." + side + ".01"] @ Vector((1, 0, 0))).x)
    radius = 0.
    for name, index in zip(plan.flank[::2], plan.flank[1::2]):
        obj = bpy.data.objects[f"{name}.cube.{index+1:02d}"]
        radius = max(radius, *(sign * (axes.inverted() @ (obj.matrix_world @ v.co)).x for v in obj.data.vertices))
    heading = direction.normalized()
    offset = aim(start, end, pivot, heading) @ (initial @ knuckle if initial is not None else knuckle)
    reach = (end - start).length
    # The single-arm fan sweeps directly alongside the chest during a stride.
    clearance = .36 if initial is not None else .055
    extra = max(0., radius + (inward + clearance) * (tip - knuckle).length - sign * offset.x)
    if extra > 0 and reach > 0:
        lateral = min(.95, sign * heading.x + extra / reach)
        tangent = Vector((0, heading.y, heading.z)).normalized()
        heading = Vector((sign * lateral, 0, 0)) + tangent * (1 - lateral*lateral)**.5
    return heading


def retarget(path, rig, ref, folder):
    names, parents, roots, local, bind, spars = rig
    ref_bind, ref_world, ref_rails = ref
    solved = bind.copy()
    if path.stem in ("night_fury", "light_fury", "night_light"):
        for i, name in enumerate(names):
            if roots[i] < 0:
                continue
            parent = names[parents[i]]
            ref_local = ref_world[parent].inverted() @ ref_world[name]
            ref_rest = ref_bind[parent].inverted() @ ref_bind[name]
            solved[i] = solved[parents[i]] @ local[i] @ ref_rest.inverted() @ ref_local
        return solved

    open_model(folder / (path.stem + ".blend"))
    plan = wings[path.stem]
    short_wing = {}
    if not plan.fore:
        arm = bpy.data.objects[path.stem]
        action = next(a for a in bpy.data.actions if a.name.lower().endswith(".glide"))
        arm.animation_data.action = action
        arm.animation_data.action_slot = action.slots[0]
        bpy.context.scene.frame_set(1)
        bones = {b.name.lower(): b for b in arm.pose.bones}
        for i, name in enumerate(names):
            if roots[i] < 0:
                continue
            chest = bones[names[parents[roots[i]]]]
            bone = bones[name]
            neutral = chest.bone.matrix_local @ chest.matrix.inverted() @ bone.matrix
            short_wing[i] = axes.inverted() @ neutral @ bone.bone.matrix_local.inverted() @ axes
    for root in sorted(set(roots) - {-1}):
        side = "l" if bind[root].translation.x < 0 else "r"
        s, e, w = [ref_world[role + "." + side].translation for role in ("wingupper", "wingelbow", "wingwrist")]
        upper, shoulder, elbow = caps(plan.upper, side, bind[root].translation)
        fore, fore_base, wrist = caps(plan.fore, side, elbow) if plan.fore else (upper, shoulder, elbow)
        if not plan.fore:
            # Retain the single short carrier's axial roll as it draws inward.
            # This rig lacks the separate elbow which turns the long Fury wing.
            native = short_wing[names.index(upper)]
            a, b = native @ shoulder, native @ wrist
            span = b - a
            # Match the reference's ratio of lateral reach to limb length.
            span.x *= abs((w - s).x) / ((e - s).length + (w - e).length)
            span = palm_direction(plan, side, a, b, a, span, ref_rails, native)
            upper_move = palm_move = aim(a, b, a, span) @ native
        elif upper == fore:
            # One rigid piece cannot bend at an imaginary elbow. Aim its wrist
            # beside the flank and keep both ends on the same solid spar.
            direction = palm_direction(plan, side, shoulder, wrist, shoulder, w - s, ref_rails)
            upper_move = palm_move = aim(shoulder, wrist, shoulder, direction)
        else:
            upper_move = aim(shoulder, elbow, shoulder, e - s)
            socket = upper_move @ fore_base
            direction = palm_direction(plan, side, fore_base, wrist, socket, w - e, ref_rails)
            palm_move = aim(fore_base, wrist, socket, direction)
        ranks = [i for i in spars if roots[i] == root and not names[i].endswith(".tip")]
        last_ref = sum(k.startswith("rib." + side + ".") and not k.endswith(".tip") for k in ref_rails)
        for i, name in enumerate(names):
            if roots[i] != root:
                continue
            p = parents[i]
            if i in spars:
                rank = int(name.split(".")[2])
                u = 1 + (last_ref - 1) * (rank - 1) / max(1, len(ranks) - 1)
                lo = int(u)
                prefix = "rib." + side + "."
                orient = ref_rails[f"{prefix}{lo:02}"].slerp(ref_rails[f"{prefix}{min(lo+1,last_ref):02}"], u - lo)
                attach = palm_move
                if name.endswith(".tip"):
                    orient = ref_rails.get(f"{prefix}{last_ref:02}.tip", orient)
                    attach = solved[p] @ bind[p].inverted()
                frame = spars[i]
                q = orient @ rail_orientation(frame).inverted()
                if short_wing:
                    carried = palm_move @ short_wing[root].inverted() @ short_wing[i] @ bind[i]
                    current = rail_orientation(carried @ frame)
                    shaft = Vector((1, 0, 0))
                    steer = (current @ shaft).rotation_difference(orient @ shaft)
                    q = steer @ carried.to_quaternion()
                solved[i] = q.to_matrix().to_4x4()
                solved[i].translation = attach @ (bind[i] @ frame.translation) - q @ frame.translation
            elif name == upper or i == root:
                solved[i] = upper_move @ bind[i]
            elif name == fore:
                solved[i] = palm_move @ bind[i]
            elif short_wing:
                solved[i] = palm_move @ short_wing[root].inverted() @ short_wing[i] @ bind[i]
            elif p in spars or (parents[p] >= 0 and parents[p] in spars):
                solved[i] = solved[p] @ local[i]
            else:
                # Some rigs parent their knuckles to the shoulder even though
                # the geometry meets the wrist. Keep these sockets with the palm.
                solved[i] = palm_move @ bind[i]
    return solved


def export(reference_path):
    ref = read_reference(reference_path)
    for path in sorted(directory.glob("*.rig")):
        if path.stem not in wings:
            continue
        rig = read_rig(path)
        names, parents, roots, _, _, _ = rig
        if all(r < 0 for r in roots):
            continue
        world = retarget(path, rig, ref, reference_path.parent)
        data = bytearray(b"FLD1")
        for i, name in enumerate(names):
            if roots[i] < 0:
                continue
            m = world[parents[i]].inverted() @ world[i]
            pos, q, scale = m.decompose()
            encoded = name.encode()
            data.extend(struct.pack("<H", len(encoded)) + encoded)
            data.extend(struct.pack("<10f", *pos, q.x, q.y, q.z, q.w, *scale))
        path.with_suffix(".fold").write_bytes(data)
        print(f"{path.stem}: {sum(r >= 0 for r in roots)} folded wing joints")


if __name__ == "__main__":
    export(Path(sys.argv[sys.argv.index("--") + 1]).resolve())

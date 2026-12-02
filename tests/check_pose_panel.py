"""Run in Blender on either editable Wayfarer file."""
from pathlib import Path
from math import radians
import sys

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "art/player"))
import wayfarer_pose as pose

if not hasattr(bpy.types, "WAYFARER_PT_pose"):
    pose.register()
rig = bpy.data.objects["Armature"]
view = bpy.context.view_layer


def vertex_position(group):
    skin = bpy.data.objects.get("Wayfarer")
    if skin is None:
        skin = next(obj for obj in bpy.data.collections["Body and facial features"].objects
                    if obj.name.startswith(group + " - "))
    index = skin.vertex_groups[group].index
    vertex = next(v for v in skin.data.vertices if any(g.group == index for g in v.groups))
    evaluated = skin.evaluated_get(bpy.context.evaluated_depsgraph_get())
    return evaluated.matrix_world @ evaluated.data.vertices[vertex.index].co


def release(limb):
    assert bpy.ops.wayfarer.release_limb(part=limb) == {"FINISHED"}
    assert pose.controls(rig, limb)[-1].influence == 0.0


for part in pose.BODY:
    assert bpy.ops.wayfarer.select_control(part=part) == {"FINISHED"}
    assert bpy.context.active_pose_bone.name == part
assert not rig.hide_get() and rig.data.pose_position == "POSE"

for limb in pose.LIMBS:
    goal, pole, joint, end, ik = pose.controls(rig, limb)
    assert goal.custom_shape and pole.custom_shape and ik.influence == 0
    mirror = pose.controls(rig, limb[:-1] + ("R" if limb.endswith("L") else "L"))[3]
    opposite = mirror.head.copy()
    start = vertex_position(end.name)
    desired = end.head + Vector((0, -8, 11))
    pose.place_control(goal, desired)
    view.update()
    assert ik.influence == 1.0 and (end.head - desired).length < .15, limb
    assert (vertex_position(end.name) - start).length > 4, limb
    assert (mirror.head - opposite).length < .005, limb
    assert bpy.ops.wayfarer.select_control(part=limb, pole=True) == {"FINISHED"}
    assert bpy.context.active_pose_bone == pole
    hinge = joint.head.copy()
    pose.place_control(pole, pole.head + Vector((15, 0, 0)))
    view.update()
    assert (joint.head - hinge).length > 1 and (end.head - desired).length < .15, limb
    goal[pose.BLEND] = .5
    rig.update_tag()
    view.update()
    assert abs(ik.influence - .5) < 1e-5, limb
    release(limb)
    assert (vertex_position(end.name) - start).length < .01, limb
    goal[pose.BLEND] = 1.0

for limb in pose.LIMBS:
    pad = rig.pose.bones["WFR_" + limb]
    _, _, _, end, ik = pose.controls(rig, limb)
    start = vertex_position(end.name)
    pad.location = (0, -2, 3)
    view.update()
    assert ik.influence == 1 and (vertex_position(end.name) - start).length > 4, limb
    release(limb)
    assert (vertex_position(end.name) - start).length < .01, limb

for limb in pose.LIMBS:
    goal, _, joint, end, _ = pose.controls(rig,limb)
    other = pose.controls(rig,limb[:-1] + ("R" if limb.endswith("L") else "L"))[3]
    turn = rig.pose.bones[pose.turn_name(limb)]
    assert turn.custom_shape and turn.custom_shape_transform == end and not turn.bone.use_deform
    for with_ik in (False,True):
        if with_ik:
            bpy.ops.wayfarer.select_control(part=limb)
            pose.place_control(goal,end.head + Vector((0,-8,10)))
            view.update()
        before = vertex_position(end.name)
        pivot, hinge, opposite = end.head.copy(), joint.head.copy(), other.matrix.copy()
        assert bpy.ops.wayfarer.select_control(part=limb,turn=True) == {"FINISHED"}
        assert bpy.context.active_pose_bone == turn and (turn.head - pivot).length < .01
        turn.rotation_euler.x = radians(28)
        view.update()
        assert (vertex_position(end.name) - before).length > .3, limb
        assert (end.head-pivot).length < .005 and (joint.head-hinge).length < .005
        assert (other.head-opposite.translation).length < .005
        assert abs(other.matrix.to_quaternion().dot(opposite.to_quaternion())) > .99999
        turn.rotation_euler.x = 0
        view.update()
        assert (vertex_position(end.name) - before).length < .01
        release(limb)

for limb in ("leg.L","leg.R"):
    goal, pole, knee, foot, _ = pose.controls(rig,limb)
    board = rig.pose.bones["WFR_" + limb]
    for source in ("target","panel","board"):
        if source == "panel":
            bpy.ops.wayfarer.select_control(part=limb)
        start = knee.head.copy()
        sole = foot.matrix.to_quaternion()
        origin = foot.head.copy()
        for height in (1, 13.5, 30, 13.5, 1):
            if source == "board":
                board.location.z = height/3
            else:
                pose.place_control(goal, origin + Vector((0,0,height)))
            view.update()
            assert (foot.head-goal.head).length < .04
            assert abs(knee.head.x-start.x) < 1 and knee.head.y < start.y - 4, (limb,source,height)
            assert abs(sole.dot(foot.matrix.to_quaternion())) > .9999
        release(limb)

for key, joint, axis, distance in (("gaze","eye.L",0,7), ("gaze","eye.R",0,7),
                                  ("brow.L","brow.L",2,4), ("brow.R","brow.R",2,4),
                                  ("blink.L","lid.L",2,-6), ("blink.R","lid.R",2,-6)):
    start = vertex_position(joint)
    assert bpy.ops.wayfarer.select_control(part="WFR_" + key) == {"FINISHED"}
    bpy.context.active_pose_bone.location[axis] = distance
    view.update()
    assert (vertex_position(joint) - start).length > 1, key
    if key.startswith("blink"):
        assert rig.pose.bones[joint].matrix.to_scale().y > 10
    assert bpy.ops.wayfarer.release_limb(part=key) == {"FINISHED"}
    assert (vertex_position(joint) - start).length < .01, key

mouth=bpy.data.objects.get("Wayfarer") or bpy.data.objects["Mouth • pixel"]
group=mouth.vertex_groups["Sprite.0"].index
poly=next(p for p in mouth.data.polygons if any(g.group==group for g in mouth.data.vertices[p.vertices[0]].groups))
def mouth_uv():
    return mouth.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.uv_layers.active.data[poly.loop_start].uv.copy()
start=mouth_uv()
bpy.ops.wayfarer.face_style(prop="mouth_style",step=3)
bpy.ops.wayfarer.select_control(part="WFR_jaw")
bpy.context.active_pose_bone.location.z=-6
view.update()
assert (mouth_uv()-start-Vector((3/8,-2/8))).length<.0001
bpy.ops.wayfarer.release_limb(part="jaw")
bpy.ops.wayfarer.face_style(prop="mouth_style",step=-3)
assert (mouth_uv()-start).length<.0001

for control,moving,stationary in (("hips_lower","thigh.L","head"),("spine_01","head","thigh.R")):
    from mathutils import Quaternion
    driver=rig.pose.bones[control]
    start=driver.matrix_basis.copy()
    orientation=lambda name:rig.pose.bones[name].matrix.to_quaternion()
    before,other=orientation(moving),orientation(stationary)
    driver.rotation_quaternion=Quaternion((0,1,0),.5)
    view.update()
    assert abs(before.dot(orientation(moving)))<.99 and abs(other.dot(orientation(stationary)))>.99999,control
    driver.matrix_basis=start
    view.update()

bpy.ops.wayfarer.body_type(female=True)
rig["chest_left"],rig["chest_right"]=.7,1.3
rig.update_tag()
view.update()
assert abs(rig.pose.bones["breast.L"].scale.x-.7)<.0001 and abs(rig.pose.bones["breast.R"].scale.x-1.3)<.0001
scene=bpy.context.scene
scene.frame_set(1)
rig.location.z+=4
scene.frame_set(2)
assert rig.pose.bones["WFR_sway.L"].location.length>.1
rig.location.z-=4
bpy.ops.wayfarer.body_type(female=False)
assert rig.pose.bones["breast.L"].scale.x<.002

for clip in ("WalkForward", "Sit", "SwimFast"):
    action = bpy.data.actions.get(clip)
    if not action:
        continue
    rig.animation_data.action = action
    rig.animation_data.action_slot = action.slots[0]
    bpy.context.scene.frame_set(8)
    for limb in pose.LIMBS:
        goal, _, joint, end, _ = pose.controls(rig, limb)
        bones = (joint.parent, joint, end)
        previous = [b.matrix.copy() for b in bones]
        assert bpy.ops.wayfarer.select_control(part=limb) == {"FINISHED"}
        assert bpy.context.active_pose_bone == goal
        for old, bone in zip(previous, bones):
            assert (old.translation - bone.head).length < .05
            assert abs(old.to_quaternion().dot(bone.matrix.to_quaternion())) > .9999
        release(limb)
print("PASS: four independent wrist/ankle pivots, bilateral forward knee bends, contact orientation, pose board and clip matching")

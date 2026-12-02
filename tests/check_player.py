"""Run with blender -b art/player/Wayfarer.blend --python-exit-code 1 -P tests/check_player.py."""
import bpy

rig = bpy.data.objects["Armature"]
skin = bpy.data.objects["Wayfarer"]
actions = bpy.data.actions
expected = {"Fly", "Idle", "Jump", "Roll", "RunForward", "RunBackward", "Sit", "WalkForward", "WalkBackward"}
expected.update(("Crouch","CrouchWalk","LieBack","Prone","Crawl","FlyIdle","FlyLeft","FlyRight"))
expected.update(("TreadWater","SwimSlow","SwimFast","DiveDown","BreakBlock","PlaceBlock"))
assert set(actions.keys()) == expected
assert sum(b.use_deform for b in rig.data.bones)==46
assert sum(not b.use_deform and b.name.startswith("IK_") for b in rig.data.bones)==8
assert all(not b.use_deform for b in rig.data.bones if b.name.startswith("WFR_"))
deform={g.index for g in skin.vertex_groups if (b:=rig.data.bones.get(g.name)) and b.use_deform}
assert all(abs(sum(g.weight for g in v.groups if g.group in deform)-1)<1e-5 for v in skin.data.vertices)
for side, sign in (("L", 1), ("R", -1)):
    for part in ("eye","lid","brow","lip_corner"):
        assert rig.data.bones[f"{part}.{side}"].use_deform
    for part in ("forearm","shin"):
        joint=rig.pose.bones[f"{part}.{side}"]
        ik=next(c for c in joint.constraints if c.type=="IK")
        assert ik.chain_count==2 and not ik.use_stretch
        assert not rig.data.bones[ik.subtarget].use_deform and not rig.data.bones[ik.pole_subtarget].use_deform
    joints = [rig.data.bones[f"{name}.{side}"] for name in ("upperarm", "forearm", "hand")]
    assert all(abs(b.head_local.x - sign * 25.7) < .001 for b in joints)
    assert all((a.tail_local - b.head_local).length < .001 for a, b in zip(joints, joints[1:]))
    fingers = [rig.data.bones[f"{name}.{side}"].head_local for name in ("index", "middle", "ring", "pinky")]
    assert all(a.y < b.y for a, b in zip(fingers, fingers[1:]))
    assert abs(fingers[0].x - fingers[-1].x) < .001
    assert rig.data.bones[f"thumb.{side}"].tail_local.y < fingers[0].y

groups = {g.name: [] for g in skin.vertex_groups}
for vertex in skin.data.vertices:
    groups[skin.vertex_groups[vertex.groups[0].group].name].append(vertex.index)
digit_groups = [name for name in groups if name.startswith(("thumb.","index.","middle.","ring.","pinky.","ball."))]
assert not digit_groups, f"runtime skin must use seamless mittens and boots, found {digit_groups}"
print(f"Rig: {len(rig.data.bones)} bones, {len(skin.data.vertices)} weighted vertices")
for name in sorted(expected):
    action=actions[name]
    rig.animation_data.action=action
    rig.animation_data.action_slot=action.slots[0]
    ends=[]; clearance=[]; elbows=[]; sole_heights=[]; knee_heights=[]; ankle_travel=[]
    last=int(action.frame_range[1])
    step=1 if name.startswith("Crouch") else 3
    for frame in sorted(set(range(1,last+1,step))|{last}):
        bpy.context.scene.frame_set(frame)
        vertices=skin.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices
        low=lambda g:min(vertices[i].co.z for i in groups[g])
        clearance.append(min(v.co.z for v in vertices))
        if frame in (1,last): ends.append([v.co.copy() for v in vertices])
        if name=="Sit":
            assert low("hand.L")<3.5 and min(low("thigh.L"),low("thigh.R"))<3
        if name=="Prone":
            assert low("hips_lower")<2 and max(low("forearm.L"),low("forearm.R"))<4
        if name=="Crawl": assert low("hips_lower")<8
        if name.startswith("Crouch"):
            soles=[low(f"foot.{side}") for side in ("L","R")]
            knee=min(rig.pose.bones["shin."+side].head.z for side in ("L","R"))
            shoulder=rig.pose.bones["neck"].head
            hip=rig.pose.bones["pelvis"].head
            assert (hip.y-shoulder.y)/(shoulder.z-hip.z)>.42, "torso must hinge forward"
            assert knee>25 and min(soles)<.4 and min(soles)>-.01
            if name=="Crouch": assert max(soles)<.4
            sole_heights.append(soles)
            knee_heights.append(knee)
            ankle_travel.append(rig.pose.bones["foot.L"].head.y)
        elbows.append((rig.pose.bones["forearm.L"].head-rig.pose.bones["forearm.R"].head).y)
    assert max((a-b).length for a,b in zip(*ends))<.006, name
    assert min(clearance)>-.01
    if name.startswith("Fly"): assert min(clearance)>20 and max(clearance)-min(clearance)>7
    if name=="Crawl": assert max(elbows)-min(elbows)>16
    if name=="CrouchWalk":
        for side in (0,1):
            assert any(pair[side]>7 and pair[1-side]<.4 for pair in sole_heights)
        assert max(ankle_travel)-min(ankle_travel)>25
    if sole_heights:
        print(f"{name}: support sole max {max(map(min,sole_heights)):.2f} cm, minimum knee height {min(knee_heights):.2f} cm")
    print(f"{name}: {last} frames, min/max clearance {min(clearance):.2f}..{max(clearance):.2f} cm")

# Move each authoring target with IK enabled and verify its end effector follows.
from mathutils import Vector
rig.animation_data.action=actions["Idle"]
rig.animation_data.action_slot=actions["Idle"].slots[0]
bpy.context.scene.frame_set(1)
for side in ("L","R"):
    for mid,end in (("forearm","hand"),("shin","foot")):
        middle=rig.pose.bones[f"{mid}.{side}"]
        constraint=next(c for c in middle.constraints if c.type=="IK")
        target=rig.pose.bones[constraint.subtarget]
        wanted=rig.pose.bones[f"{end}.{side}"].head.copy()+Vector((0,-6,9))
        matrix=target.matrix.copy();matrix.translation=wanted;target.matrix=matrix
        constraint.influence=1
        bpy.context.view_layer.update()
        error=(rig.pose.bones[f"{end}.{side}"].head-wanted).length
        assert error<.75,(mid,side,error)
        constraint.influence=0
print("All four Blender IK targets passed.")

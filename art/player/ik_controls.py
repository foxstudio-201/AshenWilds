"""Add optional two-link IK controls to the editable Blender rig (centimetres)."""
import bpy
from mathutils import Vector
from pose_board import install_board, open_pose_layout


def install_ik(rig):
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    chains = []
    for side, sign in (("L", 1), ("R", -1)):
        for limb, middle, end, pole_offset in (
            ("arm", "forearm", "hand", (sign*12, 32, 0)),
            ("leg", "shin", "foot", (0, -48, 2)),
        ):
            eff = rig.data.edit_bones[end+"."+side]
            joint = rig.data.edit_bones[middle+"."+side]
            for label, loc in (("target", eff.head.copy()), ("pole", joint.head+Vector(pole_offset))):
                control = rig.data.edit_bones.new(f"IK_{limb}_{label}.{side}")
                control.head = loc
                control.tail = loc + Vector((0,0,6))
                control.use_deform = False
            chains.append((limb, middle+"."+side, side))
    bpy.ops.object.mode_set(mode="POSE")
    collection=rig.data.collections.new("IK targets and poles")
    for limb, joint, side in chains:
        target=f"IK_{limb}_target.{side}"
        pole=f"IK_{limb}_pole.{side}"
        for name in (target, pole):
            collection.assign(rig.data.bones[name])
            rig.data.bones[name].color.palette="THEME04"
        constraint=rig.pose.bones[joint].constraints.new("IK")
        constraint.name=f"{limb.title()} contact IK"
        constraint.target=rig
        constraint.subtarget=target
        constraint.pole_target=rig
        constraint.pole_subtarget=pole
        constraint.chain_count=2
        constraint.use_stretch=False
        constraint.influence=0.0
    bpy.ops.object.mode_set(mode="OBJECT")
    install_board(rig)
    open_pose_layout(rig)

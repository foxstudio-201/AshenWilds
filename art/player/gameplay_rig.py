from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here))
from motion import animate

scene = bpy.context.scene
rig = bpy.data.objects["Armature"]
anim = rig.animation_data
library = ("Idle", "Idle_LookAround", "WalkForward", "WalkBackward", "RunForward",
           "Crouch", "CrouchWalk", "Jump", "Fall", "FlyIdle", "Fly", "FlyLeft", "FlyRight",
           "FlyUp", "FlyDown", "FlyBackward", "TreadWater", "SwimSlow", "SwimFast", "SwimUp", "SwimBack", "DiveDown",
           "BreakBlock", "PlaceBlock")
body = [obj for obj in rig.children if obj.get("source_part") and obj.visible_get()]
feet = [obj for obj in body if obj.vertex_groups[0].name.startswith("foot.")]
face = next(obj for obj in rig.children if "Pixel face" in obj.name)
if rig.mode != 'OBJECT':
    bpy.ops.object.mode_set(mode='OBJECT')


def neutral():
    anim.action = None
    for bone in rig.pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
    rig.update_tag()
    bpy.context.view_layer.update()


def assign(action):
    anim.action = action
    anim.action_slot = action.slots[0]


def make_actions(path):
    from pose_board import editable_rest_pose, face_only_board, show_body_segments
    face_only_board(rig)
    show_body_segments(rig)
    for track in anim.nla_tracks:
        track.mute = True
    for name in library:
        if name in bpy.data.actions:
            continue
        neutral()
        animate(rig, name, feet)
    editable_rest_pose(rig, scene)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode='POSE')
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True, copy=True)


def native_model(path):
    for track in anim.nla_tracks:
        track.mute = True
    rig["Auto Blink"] = False
    rig["chest_spring"] = False
    neutral()
    scale = 1.836 / max((obj.matrix_world @ v.co).z for obj in body for v in obj.data.vertices)
    deform = [b for b in rig.data.bones if b.use_deform]
    deltas = {}
    for name in library:
        neutral()
        action = bpy.data.actions[name]
        assign(action)
        samples = []
        for frame in range(round(action.frame_range[0]), round(action.frame_range[1])+1):
            scene.frame_set(frame)
            sample = {}
            for b in deform:
                pb = rig.pose.bones[b.name]
                posed, rest = pb.matrix, b.matrix_local
                if b.parent:
                    assert b.parent.use_deform
                    posed = pb.parent.matrix.inverted_safe() @ posed
                    rest = b.parent.matrix_local.inverted_safe() @ rest
                loc, rot, size = (rest.inverted_safe() @ posed).decompose()
                if b.name.startswith("breast.") or b.name=="chest_wrap":
                    size=Vector((1,1,1))
                sample[b.name] = (loc * scale, rot, size)
            samples.append(sample)
        deltas[name] = samples
    neutral()
    arm = bpy.data.objects.new("Traveler", rig.data.copy())
    scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    for b in list(arm.data.edit_bones):
        if not b.use_deform:
            arm.data.edit_bones.remove(b)
    bpy.ops.object.mode_set(mode='OBJECT')
    arm.data.transform(Matrix.Scale(scale,4))

    skin = face.data.materials[0]
    meshes = []
    deps = bpy.context.evaluated_depsgraph_get()
    for side in ("L","R"):
        mask=face.modifiers["Full blink."+side]
        for prop in ("show_viewport","show_render"):
            face.driver_remove(mask.path_from_id(prop))
        face.modifiers.remove(mask)
    for src in [*(obj for obj in body if obj["source_part"].lower()!="tai"),face]:
        obj = src.copy()
        obj.animation_data_clear()
        obj.modifiers.clear()
        obj.parent = arm
        obj.matrix_parent_inverse = Matrix.Identity(4)
        obj.matrix_basis = Matrix.Identity(4)
        scene.collection.objects.link(obj)
        obj.data = bpy.data.meshes.new_from_object(src.evaluated_get(deps), preserve_all_data_layers=True, depsgraph=deps)
        uv = obj.data.uv_layers.active or obj.data.uv_layers.new()
        for name in [layer.name for layer in obj.data.uv_layers if layer.name!=uv.name]:
            obj.data.uv_layers.remove(obj.data.uv_layers[name])
        uv.name="UVMap"
        if src != face:
            obj.data.materials.clear()
            obj.data.materials.append(skin)
            # The fitted rig already carries the UVs of the painted source body.
        else:
            for side in ("L","R"):
                rig.pose.bones["WFR_blink."+side].location.z=-6
            rig.update_tag()
            bpy.context.view_layer.update()
            closed=src.evaluated_get(deps).data
            aperture={g.index for g in src.vertex_groups if g.name.startswith("Eye aperture.")}
            blink=obj.data.uv_layers.new(name="BlinkDelta")
            for loop in obj.data.loops:
                index=loop.vertex_index
                v=obj.data.vertices[index]
                delta=(closed.vertices[index].co-v.co)*scale
                behind=.023 if any(g.group in aperture and g.weight>0 for g in v.groups) else 0.
                blink.data[loop.index].uv=(delta.z,1+delta.y+behind)
            obj.data.uv_layers.active_index=0
            uv.active_render=True
            for side in ("L","R"):
                rig.pose.bones["WFR_blink."+side].location.z=0
            rig.update_tag()
            bpy.context.view_layer.update()
        obj.data.transform(Matrix.Scale(scale,4) @ src.matrix_world)
        obj.modifiers.new("Skin","ARMATURE").object = arm
        meshes.append(obj)
    for action in list(bpy.data.actions):
        bpy.data.actions.remove(action,do_unlink=True)
    for name, samples in deltas.items():
        action = bpy.data.actions.new(name)
        action.use_fake_user = True
        arm.animation_data_create().action = action
        for bone in arm.pose.bones:
            previous = None
            for index, sample in enumerate(samples):
                loc,rot,size = sample[bone.name]
                if previous:
                    rot.make_compatible(previous)
                for key, value in (("location",loc), ("rotation_quaternion",rot), ("scale",size)):
                    setattr(bone,key,value)
                    bone.keyframe_insert(data_path=key,frame=index+1,group=bone.name)
                previous=rot
    arm.animation_data.action = None
    for bone in arm.pose.bones:
        bone.matrix_basis=Matrix.Identity(4)
    bpy.ops.object.select_all(action='DESELECT')
    for obj in meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=meshes[0]
    bpy.ops.object.join()
    mesh=meshes[0]
    mesh.name="Traveler Body"
    arm.select_set(True)
    bpy.context.view_layer.objects.active=arm
    scene.use_preview_range=False
    scene.frame_start=1
    scene.frame_end=max(len(samples) for samples in deltas.values())
    scene.unit_settings.scale_length=1
    scene.frame_set(1)
    result=bpy.ops.export_scene.gltf(filepath=str(path),use_selection=True,export_animation_mode="ACTIONS",
            export_force_sampling=True,export_frame_range=False,export_morph=False,export_optimize_animation_size=True,
            export_yup=True,export_rest_position_armature=True)
    assert result=={'FINISHED'}


mode, destination = sys.argv[sys.argv.index("--")+1:]
if mode == "author":
    make_actions(Path(destination))
elif mode == "export":
    native_model(Path(destination))
else:
    raise ValueError(mode)

"""Export the selected Wayfarer rig with metre-space geometry and animation."""
from pathlib import Path
import bpy
from mathutils import Matrix


def export_fbx(folder):
    rig=bpy.data.objects["Armature"]
    mesh=bpy.data.objects["Wayfarer"]
    scene=bpy.context.scene
    action=rig.animation_data.action
    slot=rig.animation_data.action_slot
    start,end,frame=scene.frame_start,scene.frame_end,scene.frame_current
    mode=rig.mode
    female,spring=rig["female"],rig["chest_spring"]
    args=dict(use_selection=True,use_armature_deform_only=True,add_leaf_bones=False,
              bake_anim_use_all_actions=False,bake_anim_use_nla_strips=False,bake_anim_simplify_factor=0.0,
              mesh_smooth_type="FACE",axis_forward="-Y",axis_up="Z")
    try:
        if mode!="OBJECT": bpy.ops.object.mode_set(mode="OBJECT")
        rig["female"],rig["chest_spring"]=True,False
        rig.update_tag()
        bpy.ops.object.select_all(action="DESELECT")
        rig.select_set(True)
        mesh.select_set(True)
        bpy.context.view_layer.update()
        folder.mkdir(parents=True,exist_ok=True)
        bpy.ops.export_scene.fbx(filepath=str(folder/"SK_Wayfarer.fbx"),path_mode="COPY",embed_textures=True,bake_anim=False,**args)
        mesh.select_set(False)
        for clip in bpy.data.actions:
            rig.animation_data.action=clip
            rig.animation_data.action_slot=clip.slots[0]
            scene.frame_start,scene.frame_end=map(int,clip.frame_range)
            scene.frame_set(scene.frame_start)
            bpy.ops.export_scene.fbx(filepath=str(folder/("A_"+clip.name+".fbx")),bake_anim=True,**args)
    finally:
        rig["female"],rig["chest_spring"]=female,spring
        rig.animation_data.action=action
        if slot: rig.animation_data.action_slot=slot
        scene.frame_start,scene.frame_end=start,end
        scene.frame_set(frame)
        rig.update_tag()
        bpy.context.view_layer.objects.active=rig
        if mode=="POSE": bpy.ops.object.mode_set(mode="POSE")


def export_native(path):
    rig = bpy.data.objects["Armature"]
    mesh = bpy.data.objects["Wayfarer"]
    scene = bpy.context.scene
    curves = []
    distances = []
    for bone in rig.pose.bones:
        for constraint in bone.constraints:
            if constraint.name == "Board travel":
                props = [bound + "_" + axis for bound in ("min", "max") for axis in "xyz"]
            elif constraint.name.startswith("Wayfarer board "):
                bounds = ["from_min_", "from_max_"]
                if constraint.map_to == "LOCATION":
                    bounds += ["to_min_", "to_max_"]
                props = [bound + axis for bound in bounds for axis in "xyz"]
            else:
                continue
            distances.extend((constraint, prop) for prop in props)
    for action in bpy.data.actions:
        for layer in action.layers:
            for strip in layer.strips:
                for bag in strip.channelbags:
                    curves.extend(fc for fc in bag.fcurves if fc.data_path.endswith(".location"))
    def resize(factor):
        matrix = Matrix.Scale(factor, 4)
        mesh.data.transform(matrix,shape_keys=True)
        rig.data.transform(matrix)
        for constraint, prop in distances:
            setattr(constraint, prop, getattr(constraint, prop) * factor)
        for curve in curves:
            for key in curve.keyframe_points:
                key.co.y *= factor
                key.handle_left.y *= factor
                key.handle_right.y *= factor
            curve.update()
        scene.frame_set(scene.frame_current)
        bpy.context.view_layer.update()
    old_units = scene.unit_settings.scale_length
    original_mode = rig.mode
    if original_mode == "POSE":
        bpy.ops.object.mode_set(mode="OBJECT")
    controls = [bone for bone in rig.pose.bones if bone.name.startswith(("IK_", "WFR_"))]
    offsets = [(bone, bone.location.copy(), bone.get("ik_pinned"), bone.get("ik_blend")) for bone in controls]
    rotations = []
    for bone in controls:
        if bone.name.startswith("WFR_turn_") or "_target." in bone.name:
            channel = {"QUATERNION": "rotation_quaternion", "AXIS_ANGLE": "rotation_axis_angle"}.get(bone.rotation_mode, "rotation_euler")
            rotations.append((bone, channel, tuple(getattr(bone, channel))))
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    mesh.select_set(True)
    defaults = {"female":True,"chest_left":1.0,"chest_right":1.0,"chest_spring":False,
                "eye_style":0,"mouth_style":0,"brow_style":0}
    saved = {key:rig[key] for key in defaults if key in rig}
    proportion = mesh.data.shape_keys.key_blocks.get("Female proportions") if mesh.data.shape_keys else None
    muted = proportion.mute if proportion else False
    try:
        if proportion: proportion.mute=True
        for key in saved:
            rig[key]=defaults[key]
        for bone, channel, _ in rotations:
            neutral = {"rotation_quaternion": (1,0,0,0), "rotation_axis_angle": (0,0,1,0)}
            setattr(bone,channel,neutral.get(channel,(0,0,0)))
        for bone, _, pinned, _ in offsets:
            bone.location = (0, 0, 0)
            if pinned is not None:
                bone["ik_pinned"] = False
                bone["ik_blend"] = 1.0
        rig.update_tag()
        scene.unit_settings.scale_length = 1
        resize(.01)
        bpy.ops.export_scene.gltf(filepath=str(path), use_selection=True,
                                  export_def_bones=True, export_morph=False, export_animation_mode="ACTIONS", export_force_sampling=True)
    finally:
        resize(100)
        if proportion: proportion.mute=muted
        for key,value in saved.items():
            rig[key]=value
        scene.unit_settings.scale_length = old_units
        for bone, location, pinned, weight in offsets:
            bone.location = location
            if pinned is not None:
                bone["ik_pinned"] = pinned
                bone["ik_blend"] = weight
        for bone, channel, rotation in rotations:
            setattr(bone,channel,rotation)
        rig.update_tag()
        if original_mode == "POSE":
            bpy.context.view_layer.objects.active = rig
            bpy.ops.object.mode_set(mode="POSE")
        bpy.context.view_layer.update()


if __name__ == "__main__":
    export_native(Path(__file__).resolve().parents[2] / "assets/models/player.glb")

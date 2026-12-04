from math import cos, pi, radians, sin

import bpy
from mathutils import Euler, Matrix

from wayfarer_pose import LIMBS, bind_ik_weight, configure_rig, controls, turn_name


PADS = {
    "gaze": (91, 161), "brow.R": (69, 151), "brow.L": (113, 151),
    "blink.R": (69, 133), "blink.L": (113, 133), "jaw": (91, 132),
    "arm.R": (71, 101), "arm.L": (111, 101), "leg.R": (71, 75), "leg.L": (111, 75),
}


def widget(name, paths, refresh=False):
    obj = bpy.data.objects.get(name)
    if obj and not refresh:
        return obj
    vertices, edges = [], []
    for path in paths:
        start = len(vertices)
        vertices.extend((x, 0, z) for x, z in path)
        edges.extend((i-1, i) for i in range(start+1, len(vertices)))
    mesh = obj.data if obj else bpy.data.meshes.new(name)
    if obj:
        mesh.clear_geometry()
    mesh.from_pydata(vertices, edges, [])
    mesh.update()
    return obj or bpy.data.objects.new(name, mesh)


def rect(x, z, half_width, half_height):
    return [(x-half_width,z-half_height), (x+half_width,z-half_height),
            (x+half_width,z+half_height), (x-half_width,z+half_height), (x-half_width,z-half_height)]


def text_paths(label, x, z, size):
    strokes = {
        "A": ("03752","35"), "B": ("0678543","345210"), "D": ("06785210",),
        "E": ("8602","34"), "F": ("860","34"), "G": ("876301254",),
        "H": ("06","28","35"), "I": ("68","71","02"), "J": ("68210",),
        "K": ("06","832"), "L": ("602",), "N": ("0628",), "O": ("03785210",),
        "R": ("0678543","42"), "T": ("68","71"), "W": ("60428",),
        "Y": ("648","41"), "Z": ("6802",), " ": (),
    }
    advance = size * .83
    left = x - ((len(label)-1)*advance + size*.58)/2
    paths = []
    for letter in label:
        for stroke in strokes[letter]:
            paths.append([(left + int(p)%3*size*.29, z + int(p)//3*size*.5) for p in stroke])
        left += advance
    return paths


def board_frame():
    name = "Wayfarer pose board outline"
    paths = [rect(91, 156, 39, 33), [(52,174),(130,174)]]
    for label,x,z,size in (("WAYFARER",91,178,8), ("GAZE",91,169,3.8),
                           ("BROW",69,158,3.8), ("BROW",113,158,3.8),
                           ("BLINK",69,141,3.8), ("BLINK",113,141,3.8), ("JAW",91,141,3.8)):
        paths.extend(text_paths(label,x,z,size))
    for name_, (x,z) in PADS.items():
        if name_ in LIMBS:
            continue
        if name_ == "gaze":
            paths.append(rect(x,z,9,6))
        else:
            paths.append([(x,z-6),(x,z+4)])
    return widget(name,paths,refresh=True)


def face_only_board(rig):
    frame = rig.pose.bones.get("WFR_frame")
    if frame:
        frame.custom_shape = board_frame()
        arm = rig.data
        unused = arm.collections.get("Legacy limb pads") or arm.collections.new("Legacy limb pads")
        unused.is_visible = False
        for limb in LIMBS:
            pad = arm.bones.get("WFR_" + limb)
            if pad:
                unused.assign(pad)
                for collection in list(pad.collections):
                    if collection != unused:
                        collection.unassign(pad)
                pad.hide = True


def set_shape(bone, shape, color):
    bone.custom_shape = shape
    bone.use_custom_shape_bone_size = False
    bone.color.palette = "CUSTOM"
    bone.color.custom.normal = color
    bone.color.custom.select = (1.0, .75, .25)
    bone.color.custom.active = (1.0, .96, .73)


def mapping(owner, rig, control, channels, mode="LOCATION"):
    name = "Wayfarer board " + mode
    c = owner.constraints.get(name) or owner.constraints.new("TRANSFORM")
    c.name, c.target, c.subtarget = name, rig, "WFR_" + control
    c.owner_space = c.target_space = "LOCAL"
    c.map_from, c.map_to = "LOCATION", mode
    c.use_motion_extrapolate = control in LIMBS
    if mode == "SCALE":
        c.mix_mode_scale = "MULTIPLY"
    else:
        c.mix_mode = "ADD"
    for axis, source, low, high, new_low, new_high in channels:
        setattr(c,"map_to_" + axis + "_from",source.upper())
        setattr(c,"from_min_" + source,low)
        setattr(c,"from_max_" + source,high)
        suffix = "_scale" if mode == "SCALE" else ""
        setattr(c,"to_min_" + axis + suffix,new_low)
        setattr(c,"to_max_" + axis + suffix,new_high)


def turn_widget():
    name = "Wayfarer wrist and ankle ring"
    existing = bpy.data.objects.get(name)
    if existing:
        return existing
    vertices, edges = [], []
    for plane in ("xy", "xz"):
        start = len(vertices)
        for i in range(32):
            x, y = cos(i*pi/16), sin(i*pi/16)
            vertices.append((x,y,0) if plane=="xy" else (x,0,y))
            edges.append((start+i,start+(i+1)%32))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices,edges,[])
    mesh.update()
    return bpy.data.objects.new(name,mesh)


def configure_turn(rig, limb, shape):
    _, _, joint, end, _ = controls(rig,limb)
    turn = rig.pose.bones[turn_name(limb)]
    turn.rotation_mode = "XYZ"
    turn.lock_location = turn.lock_scale = (True,True,True)
    set_shape(turn,shape,(.32,.94,.88) if limb.endswith(".L") else (1,.66,.33))
    turn.custom_shape_transform = end
    radius = 6 if limb.startswith("arm") else 8
    turn.custom_shape_scale_xyz = (radius,)*3
    turn.custom_shape_translation = (0,8 if limb.startswith("arm") else 11,0)
    turn.custom_shape_wire_width = 1.6
    pivot = turn.constraints.get("Contact pivot") or turn.constraints.new("COPY_LOCATION")
    pivot.name, pivot.target, pivot.subtarget = "Contact pivot", rig, joint.name
    pivot.head_tail = 1.0
    pivot.owner_space = pivot.target_space = "POSE"
    local = end.constraints.get("Wrist or ankle turn") or end.constraints.new("COPY_ROTATION")
    local.name, local.target, local.subtarget = "Wrist or ankle turn", rig, turn.name
    local.owner_space = local.target_space = "LOCAL"
    local.mix_mode = "AFTER"
    contact = end.constraints.get("Contact orientation") or end.constraints.new("COPY_ROTATION")
    contact.name, contact.target, contact.subtarget = "Contact orientation", rig, turn.name
    contact.owner_space = contact.target_space = "POSE"
    bind_ik_weight(contact, rig, limb)


def add_turn_bones(rig):
    edits = rig.data.edit_bones
    for limb,(_,_,end_name) in LIMBS.items():
        end = edits[end_name]
        group, side = limb.split(".")
        turn = edits.get(turn_name(limb)) or edits.new(turn_name(limb))
        turn.head, turn.tail, turn.roll = end.head.copy(), end.tail.copy(), end.roll
        turn.parent = edits[f"IK_{group}_target.{side}"]
        turn.use_deform = False


def configure_limb_controls(rig):
    configure_rig(rig)
    shape = turn_widget()
    collection = rig.data.collections["Wayfarer • Pose board"]
    for limb in LIMBS:
        collection.assign(rig.data.bones[turn_name(limb)])
        configure_turn(rig,limb,shape)


def show_body_segments(rig):
    """Expose the actual joints, without exposing overlapping internal rig helpers."""
    arm = rig.data
    collection_name = "Xương từng đoạn (FK)"
    segments = arm.collections.get(collection_name) or arm.collections.new(collection_name)
    segments.is_visible = True
    rig.show_in_front = True
    arm.display_type = "STICK"
    names = ["hips_lower" if "hips_lower" in arm.bones else "pelvis",
             "spine_01", "spine_02", "neck", "head"]
    for side in ("L", "R"):
        for segment in ("clavicle", "upperarm", "forearm", "hand", "thigh", "shin", "foot", "breast"):
            names.append(f"{segment}.{side}")
    for name in names:
        pose = rig.pose.bones.get(name)
        if pose is None:
            continue
        bone = pose.bone
        segments.assign(bone)
        # A driver controls male/female visibility for the chest.
        if not name.startswith("breast."):
            bone.hide = False
        bone.hide_select = False
        pose.custom_shape = None

    # A single collection switch can hide all in-body IK widgets without
    # affecting the facial controls on the separate board.
    ik = arm.collections.get("IK targets and poles")
    board = arm.collections.get("Wayfarer • Pose board")
    if ik and board:
        ik.is_visible = False
        for limb in LIMBS:
            turn = arm.bones.get(turn_name(limb))
            if turn:
                ik.assign(turn)
                if board in list(turn.collections):
                    board.unassign(turn)


def editable_rest_pose(rig, scene):
    """Leave the character at rig rest while keeping pose bones and actions editable."""
    animation = rig.animation_data
    if animation:
        if animation.action:
            animation.action.use_fake_user = True
            animation.action = None
        for track in animation.nla_tracks:
            track.mute = True
    scene.use_preview_range = False
    scene.frame_set(scene.frame_start)
    rig.data.pose_position = "POSE"
    for bone in rig.pose.bones:
        bone.matrix_basis = Matrix.Identity(4)
        if "ik_pinned" in bone:
            bone["ik_pinned"] = False
    rig.update_tag()
    bpy.context.view_layer.update()


def install_board(rig):
    if bpy.context.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    rig.hide_set(False)
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    for key,(x,z) in {"frame": (0,0), **PADS}.items():
        name = "WFR_" + key
        bone = rig.data.edit_bones.get(name) or rig.data.edit_bones.new(name)
        bone.head, bone.tail = (x,0,z), (x,2,z)
        bone.use_deform = False
    add_turn_bones(rig)
    bpy.ops.object.mode_set(mode="OBJECT")
    bones = rig.pose.bones
    board = rig.data.collections.get("Wayfarer • Pose board") or rig.data.collections.new("Wayfarer • Pose board")
    inner = rig.data.collections.get("Wayfarer • Deform bones") or rig.data.collections.new("Wayfarer • Deform bones")
    for bone in rig.data.bones:
        if bone.name.startswith("WFR_"):
            board.assign(bone)
        elif bone.use_deform and bone.name not in ("pelvis","spine_02","head","root"):
            inner.assign(bone)
    inner.is_visible = False
    frame = bones["WFR_frame"]
    set_shape(frame,board_frame(),(.85,.95,1))
    frame.custom_shape_wire_width = 1.25
    frame.bone.hide_select = True
    disc = [(2.5*cos(i*pi/8),2.5*sin(i*pi/8)) for i in range(17)]
    knob = widget("Wayfarer pose dial",[disc,[(-3.7,0),(3.7,0)],[(0,-3.7),(0,3.7)]])
    for key in PADS:
        bone = bones["WFR_" + key]
        color = (.14,.83,.81) if key.endswith(".L") else (.98,.52,.24) if key.endswith(".R") else (.88,.77,.36)
        set_shape(bone,knob,color)
        bone.custom_shape_wire_width = 2.0
        bone.lock_rotation = bone.lock_scale = (True,True,True)
        if key in LIMBS:
            goal = controls(rig,key)[0]
            mapping(goal,rig,key,[("x","x",-1,1,-3,3),("y","z",-1,1,-3,3),("z","y",-1,1,3,-3)])
        else:
            bone.lock_location = (key != "gaze",True,False)
            c = bone.constraints.get("Board travel") or bone.constraints.new("LIMIT_LOCATION")
            c.name, c.owner_space, c.use_transform_limit = "Board travel","LOCAL",True
            for axis,low,high in (("x",-7,7),("z",-6,0 if key.startswith("blink") or key=="jaw" else 4)):
                setattr(c,"use_min_" + axis,True)
                setattr(c,"use_max_" + axis,True)
                setattr(c,"min_" + axis,low)
                setattr(c,"max_" + axis,high)
    for side in ("L","R"):
        mapping(bones["eye."+side],rig,"gaze",[("x","x",-7,7,2.1,-2.1),("z","z",-6,4,-1.5,1.)])
        mapping(bones["brow."+side],rig,"brow."+side,[("y","z",-6,4,-2.3,2.3)])
        lid = bones["lid."+side]
        mapping(lid,rig,"blink."+side,[("y","z",-6,0,-4.1,0),("z","z",-6,0,1.6,0)])
        mapping(lid,rig,"blink."+side,[("y","z",-6,0,12.5,1)],"SCALE")
    jaw = bones["jaw"]
    delta = jaw.bone.matrix_local.to_3x3().transposed().col[2] * -3.8
    mapping(jaw,rig,"jaw",[(axis,"z",-6,0,delta[i],0) for i,axis in enumerate("xyz")])
    mapping(bones["mouth_inner"],rig,"jaw",[("y","z",-6,0,-1.8,0)])
    mapping(bones["mouth_inner"],rig,"jaw",[("y","z",-6,0,5.8,1)],"SCALE")
    for key,radius,height in (("root",33,0),("pelvis",23,6),("spine_02",26,9),("head",26,43)):
        path = [(radius*cos(pi*i/24),radius*.72*sin(pi*i/24)) for i in range(49)]
        bone = bones[key]
        set_shape(bone,widget("Wayfarer ring "+key,[path]),(.88,.68,.28))
        bone.custom_shape_translation = (0,height,0)
    configure_limb_controls(rig)
    face_only_board(rig)


def set_pose_view(space):
    space.lens = 50
    space.clip_start = 1
    view = space.region_3d
    view.view_perspective = "PERSP"
    view.view_rotation = Euler((radians(83),0,radians(-15))).to_quaternion()
    view.view_distance = 320
    view.view_location = (25,0,94)


def open_pose_layout(rig):
    face_only_board(rig)
    show_body_segments(rig)
    rig.data.pose_position = "POSE"
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="POSE")
    for bone in rig.pose.bones:
        bone.select = False
    rig.data.bones.active = None
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.show_region_ui = True
            set_pose_view(space)
            space.shading.type, space.shading.color_type = "SOLID", "TEXTURE"
            space.overlay.show_extras = space.overlay.show_floor = space.overlay.show_relationship_lines = False
            space.overlay.show_axis_x = space.overlay.show_axis_y = False

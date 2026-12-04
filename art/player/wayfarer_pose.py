bl_info = {
    "name": "Wayfarer Pose",
    "author": "The Ashen Wilds",
    "version": (1, 4, 0),
    "blender": (5, 3, 0),
    "location": "3D Viewport > Sidebar > Wayfarer",
    "description": "Pose the Wayfarer character with hand and foot targets",
    "category": "Rigging",
}

from math import atan2, pi, radians

import bpy
from bpy.app.handlers import persistent
from mathutils import Matrix, Quaternion, Vector


LIMBS = {
    "arm.L": ("Tay trái", "forearm.L", "hand.L"),
    "arm.R": ("Tay phải", "forearm.R", "hand.R"),
    "leg.L": ("Chân trái", "shin.L", "foot.L"),
    "leg.R": ("Chân phải", "shin.R", "foot.R"),
}
BODY = {"hips_lower": "Hông", "spine_01": "Thân trên", "head": "Đầu"}
LEGACY_BODY = {"pelvis": "Hông", "spine_02": "Ngực", "head": "Đầu"}
STYLES = {"mouth_style": ("Cười nhẹ", "Ngang", "Cười lộ răng", "Trễ môi", "Mở"),
          "eye_style": ("Tự nhiên", "Xếch", "Tròn"), "brow_style": ("Tự nhiên", "Mảnh", "Đậm", "Cong")}
spring_state = {}
FACE = {"gaze": "Hướng nhìn", "brow.L": "Mày trái", "brow.R": "Mày phải",
        "blink.L": "Mí trái", "blink.R": "Mí phải", "jaw": "Miệng"}
BLEND = "ik_blend"
PIN = "ik_pinned"


def turn_name(limb):
    return "WFR_turn_" + LIMBS[limb][2]


def bind_ik_weight(constraint, rig, limb):
    goal, pole, _, _, _ = controls(rig,limb)
    driver = constraint.driver_add("influence").driver
    driver.type = "SCRIPTED"
    while driver.variables:
        driver.variables.remove(driver.variables[0])
    sources = [("w",goal.path_from_id(f'["{BLEND}"]')), ("pin",goal.path_from_id(f'["{PIN}"]'))]
    channels = [("t",goal),("p",pole)]
    pad = rig.pose.bones.get("WFR_" + limb)
    if pad:
        channels.append(("b",pad))
    for prefix,bone in channels:
        sources.extend((prefix+axis,bone.path_from_id("location")+f"[{i}]") for i,axis in enumerate("xyz"))
    for name,path in sources:
        variable = driver.variables.new()
        variable.name = name
        variable.type = "SINGLE_PROP"
        variable.targets[0].id = rig
        variable.targets[0].data_path = path
    travel = "+".join(f"{prefix}{axis}*{prefix}{axis}" for prefix,_ in channels for axis in "xyz")
    driver.expression = f"w if pin or {travel}>1e-12 else 0"


def controls(rig, limb):
    group, side = limb.split(".")
    _, joint, end = LIMBS[limb]
    bones = rig.pose.bones
    goal = bones[f"IK_{group}_target.{side}"]
    pole = bones[f"IK_{group}_pole.{side}"]
    ik = next(c for c in bones[joint].constraints if c.type == "IK" and c.subtarget == goal.name)
    return goal, pole, bones[joint], bones[end], ik


def wayfarer(obj):
    return (obj is not None and obj.type == "ARMATURE" and
            all(f"IK_{group}_{kind}.{side}" in obj.pose.bones
                for group in ("arm", "leg") for kind in ("target", "pole") for side in ("L", "R")))


def find_rig(context):
    obj = context.active_object
    if obj:
        rig = obj if obj.type == "ARMATURE" else obj.find_armature()
        if wayfarer(rig):
            return rig
    rigs = [obj for obj in context.view_layer.objects if wayfarer(obj)]
    return rigs[0] if len(rigs) == 1 else None


def control_shape(pole):
    name = "Wayfarer bend diamond" if pole else "Wayfarer contact box"
    existing = bpy.data.objects.get(name)
    if existing:
        return existing
    if pole:
        verts = [(1,0,0), (-1,0,0), (0,1,0), (0,-1,0), (0,0,1), (0,0,-1)]
        edges = [(i,j) for i in range(6) for j in range(i+1,6) if i//2 != j//2]
    else:
        verts = [(x,y,z) for x in (-1,1) for y in (-1,1) for z in (-1,1)]
        edges = [(i,i^bit) for i in range(8) for bit in (1,2,4) if not i&bit]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, edges, [])
    mesh.update()
    return bpy.data.objects.new(name, mesh)


def configure_rig(rig):
    box, diamond = control_shape(False), control_shape(True)
    rig.show_in_front = True
    for limb in LIMBS:
        goal, pole, joint, end, ik = controls(rig,limb)
        if BLEND not in goal:
            goal[BLEND] = float(ik.influence) if ik.influence else 1.0
            goal[PIN] = bool(ik.influence)
            upper = joint.parent.bone
            axis = (end.bone.head_local - upper.head_local).normalized()
            offset = pole.bone.head_local - upper.head_local
            outward = offset - axis * offset.dot(axis)
            x = upper.matrix_local.col[0].xyz
            ik.pole_angle = atan2(axis.dot(outward.cross(x)), x.dot(outward))
        goal.id_properties_ui(BLEND).update(min=0.0, max=1.0, subtype="FACTOR", default=1.0)
        for bone,shape,size in ((goal,box,4.2), (pole,diamond,3.4)):
            bone.custom_shape = shape
            bone.use_custom_shape_bone_size = False
            bone.custom_shape_scale_xyz = (size,)*3
            bone.color.palette = "CUSTOM"
            bone.color.custom.normal = (.14,.83,.81) if limb.endswith(".L") else (.98,.52,.24)
            bone.color.custom.select = (1,.75,.25)
            bone.color.custom.active = (1,.96,.73)
        bind_ik_weight(ik,rig,limb)
        if limb.startswith("leg"):
            joint.lock_ik_y = joint.lock_ik_z = True
            bend = joint.constraints.get("Knee bend plane") or joint.constraints.new("LIMIT_ROTATION")
            bend.name = "Knee bend plane"
            bend.owner_space = "LOCAL"
            bend.use_limit_x = True
            bend.min_x, bend.max_x = radians(.75), pi
            joint.constraints.move(joint.constraints.find(bend.name), 0)
            bind_ik_weight(bend, rig, limb)
    rig.update_tag()


def select_bone(context, rig, bone):
    if context.mode != "OBJECT" and context.object != rig:
        bpy.ops.object.mode_set(mode="OBJECT")
    if context.mode != "OBJECT" and rig.mode != "POSE":
        bpy.ops.object.mode_set(mode="OBJECT")
    if context.view_layer.objects.active != rig or rig.mode != "POSE":
        bpy.ops.object.select_all(action="DESELECT")
        rig.hide_set(False)
        rig.select_set(True)
        context.view_layer.objects.active = rig
        bpy.ops.object.mode_set(mode="POSE")
    rig.data.pose_position = "POSE"
    rig.show_in_front = True
    ik_widgets = rig.data.collections.get("IK targets and poles")
    if ik_widgets and ik_widgets in list(bone.bone.collections):
        ik_widgets.is_visible = True
    for pb in rig.pose.bones:
        pb.select = False
    bone.select = True
    rig.data.bones.active = bone.bone
    context.view_layer.update()


def place_control(bone, position):
    matrix = bone.matrix.copy()
    matrix.translation = position
    bone.matrix = matrix


def engage(context, rig, limb):
    goal,pole,joint,end,ik = controls(rig,limb)
    snap = ik.influence < 1.e-6
    if snap:
        wrist = end.head.copy()
        elbow = joint.head.copy()
        shoulder = joint.parent.head.copy()
        axis = (wrist-shoulder).normalized()
        upper_basis = joint.parent.matrix.to_3x3()
        column = max(range(3), key=lambda i: axis.cross(upper_basis.col[i]).length_squared)
        before = upper_basis.col[column].copy()
        offset = elbow-shoulder
        bend = offset-axis*offset.dot(axis)
        if bend.length < .1:
            offset = pole.bone.head_local-joint.bone.head_local
            bend = offset-axis*offset.dot(axis)
        distance = (pole.bone.head_local-joint.bone.head_local).length
        turn_control = rig.pose.bones.get(turn_name(limb))
        if turn_control:
            delta = end.matrix.to_quaternion() @ turn_control.matrix.to_quaternion().inverted()
            goal.matrix = Matrix.LocRotScale(wrist, delta @ goal.matrix.to_quaternion(), goal.matrix.to_scale())
        else:
            place_control(goal,wrist)
        place_control(pole,elbow+bend.normalized()*distance)
    goal[PIN] = True
    if goal[BLEND] == 0:
        goal[BLEND] = 1.0
    rig.update_tag()
    context.view_layer.update()
    if snap and axis.length_squared > 0.0:
        after = joint.parent.matrix.col[column].xyz
        projected = after - axis * after.dot(axis)
        turn = atan2(axis.dot(after.cross(before)), projected.dot(before))
        if abs(turn) > 1e-5:
            place_control(pole, shoulder + Quaternion(axis, turn) @ (pole.head - shoulder))
            context.view_layer.update()


class WAYFARER_OT_select(bpy.types.Operator):
    bl_idname = "wayfarer.select_control"
    bl_label = "Chọn điều khiển"
    bl_options = {"REGISTER", "UNDO"}
    part: bpy.props.StringProperty()
    pole: bpy.props.BoolProperty(default=False)
    turn: bpy.props.BoolProperty(default=False)

    def execute(self, context):
        rig = find_rig(context)
        if not rig:
            return {"CANCELLED"}
        if self.part.startswith("WFR_") and self.part[4:] in (*LIMBS,*FACE):
            bone = rig.pose.bones.get(self.part)
            if not bone:
                return {"CANCELLED"}
            select_bone(context,rig,bone)
            if self.part[4:] in LIMBS:
                engage(context,rig,self.part[4:])
            return {"FINISHED"}
        if self.part not in (*LIMBS,*BODY,*LEGACY_BODY) or (self.part not in LIMBS and self.part not in rig.pose.bones):
            return {"CANCELLED"}
        if self.part in LIMBS:
            goal,pole,_,_,_ = controls(rig,self.part)
            if self.turn:
                turn = rig.pose.bones.get(turn_name(self.part))
                if not turn:
                    return {"CANCELLED"}
                select_bone(context,rig,turn)
                return {"FINISHED"}
            if BLEND not in goal:
                configure_rig(rig)
            select_bone(context,rig,pole if self.pole else goal)
            engage(context,rig,self.part)
        else:
            select_bone(context,rig,rig.pose.bones[self.part])
        return {"FINISHED"}


class WAYFARER_OT_release(bpy.types.Operator):
    bl_idname = "wayfarer.release_limb"
    bl_label = "Trả chi về clip"
    bl_options = {"REGISTER", "UNDO"}
    part: bpy.props.StringProperty()

    def execute(self, context):
        rig = find_rig(context)
        if not rig:
            return {"CANCELLED"}
        pad = rig.pose.bones.get("WFR_" + self.part)
        if pad:
            pad.location = (0,0,0)
        if self.part in FACE and pad:
            context.view_layer.update()
            return {"FINISHED"}
        if self.part not in LIMBS:
            return {"CANCELLED"}
        goal,pole,_,_,_ = controls(rig,self.part)
        goal.location = pole.location = (0,0,0)
        goal.matrix_basis = Matrix.LocRotScale(goal.location,Quaternion(),goal.scale)
        turn = rig.pose.bones.get(turn_name(self.part))
        if turn:
            turn.rotation_euler = (0,0,0)
        goal[PIN] = False
        rig.update_tag()
        context.view_layer.update()
        return {"FINISHED"}


class WAYFARER_OT_reset_pose(bpy.types.Operator):
    bl_idname = "wayfarer.reset_pose"
    bl_label = "Đặt lại tư thế"
    bl_description = "Về dáng nghỉ để tạo mẫu. Nhấn I để lưu các xương đã chọn ở khung hiện tại"
    bl_options = {"UNDO"}

    @classmethod
    def poll(cls, context):
        return context.mode in {"OBJECT", "POSE"} and find_rig(context) is not None

    def execute(self, context):
        rig = find_rig(context)
        driven = {}
        if rig.animation_data:
            for curve in rig.animation_data.drivers:
                driven.setdefault(curve.data_path, set()).add(curve.array_index)
        for bone in rig.pose.bones:
            rotation = {"QUATERNION": "rotation_quaternion", "AXIS_ANGLE": "rotation_axis_angle"}.get(
                bone.rotation_mode, "rotation_euler")
            neutral = {"rotation_quaternion": (1, 0, 0, 0), "rotation_axis_angle": (0, 0, 1, 0)}.get(
                rotation, (0, 0, 0))
            for prop, values in (("location", (0, 0, 0)), (rotation, neutral), ("scale", (1, 1, 1))):
                driven_axes = driven.get(bone.path_from_id(prop), ())
                channel = getattr(bone, prop)
                for axis, value in enumerate(values):
                    if axis not in driven_axes and channel[axis] != value:
                        channel[axis] = value
            if PIN in bone:
                bone[PIN] = False
        for side in ("L", "R"):
            spring_state.pop((rig.as_pointer(), side), None)
        rig.update_tag(refresh={"OBJECT"})
        context.view_layer.update()
        return {"FINISHED"}


class WAYFARER_OT_body(bpy.types.Operator):
    bl_idname = "wayfarer.body_type"
    bl_label = "Chọn dáng người"
    bl_options = {"UNDO"}
    female: bpy.props.BoolProperty()

    def execute(self,context):
        rig=find_rig(context)
        if not rig or "female" not in rig:
            return {"CANCELLED"}
        rig["female"]=self.female
        for side in ("L","R"):
            rig.pose.bones["WFR_sway."+side].location=(0,0,0)
            spring_state.pop((rig.as_pointer(),side),None)
        rig.update_tag()
        context.view_layer.update()
        return {"FINISHED"}


class WAYFARER_OT_style(bpy.types.Operator):
    bl_idname = "wayfarer.face_style"
    bl_label = "Chọn nét mặt"
    bl_options = {"UNDO"}
    prop: bpy.props.StringProperty()
    step: bpy.props.IntProperty(default=1)

    def execute(self,context):
        rig=find_rig(context)
        if self.prop not in STYLES or not rig or self.prop not in rig:
            return {"CANCELLED"}
        rig[self.prop]=(rig[self.prop]+self.step)%len(STYLES[self.prop])
        rig.update_tag()
        context.view_layer.update()
        return {"FINISHED"}


class WAYFARER_PT_pose(bpy.types.Panel):
    bl_label = "Tư thế nhân vật"
    bl_idname = "WAYFARER_PT_pose"
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "Wayfarer"

    @classmethod
    def poll(cls, context):
        return find_rig(context) is not None

    def draw(self, context):
        rig = find_rig(context)
        pb = context.active_pose_bone if context.object == rig else None
        layout = self.layout
        layout.operator("wayfarer.reset_pose", icon="LOOP_BACK")
        if "female" in rig:
            row=layout.row(align=True)
            for female,label in ((False,"Nam"),(True,"Nữ")):
                row.operator("wayfarer.body_type",text=label,depress=rig["female"]==female).female=female
            if rig["female"]:
                box=layout.box()
                box.prop(rig,'["chest_left"]',text="Ngực trái",slider=True)
                box.prop(rig,'["chest_right"]',text="Ngực phải",slider=True)
                box.prop(rig,'["chest_spring"]',text="Lò xo khi chuyển động")
            for prop,label in (("eye_style","Mắt"),("brow_style","Mày"),("mouth_style","Miệng")):
                row=layout.row(align=True)
                row.label(text=label)
                left=row.operator("wayfarer.face_style",text="",icon="TRIA_LEFT")
                left.prop,left.step=prop,-1
                row.label(text=STYLES[prop][rig[prop]])
                row.operator("wayfarer.face_style",text="",icon="TRIA_RIGHT").prop=prop
        widgets = rig.data.collections.get("IK targets and poles")
        if widgets:
            layout.prop(widgets,"is_visible",text="Hiện tay nắm IK")
        grid = layout.grid_flow(columns=2,even_columns=True,align=True)
        for part,(label,_,_) in LIMBS.items():
            goal,pole,_,_,_ = controls(rig,part)
            turn = rig.pose.bones.get(turn_name(part))
            grid.operator("wayfarer.select_control",text=label,depress=pb is not None and pb in (goal,pole,turn)).part = part
        row = layout.row(align=True)
        for part,label in (BODY if "hips_lower" in rig.pose.bones else LEGACY_BODY).items():
            row.operator("wayfarer.select_control",text=label,depress=bool(pb and pb.name==part)).part = part
        if "WFR_frame" in rig.pose.bones:
            face = layout.grid_flow(columns=3, even_columns=True, align=True)
            for part,label in FACE.items():
                name = "WFR_" + part
                face.operator("wayfarer.select_control",text=label,depress=bool(pb and pb.name==name)).part = name
        if not pb:
            return
        if pb.name.startswith("WFR_") and not pb.name.startswith("WFR_turn_"):
            part = pb.name[4:]
            box = layout.box()
            if part in FACE:
                box.label(text=FACE[part])
                if part == "gaze":
                    box.prop(pb,"location",index=0,text="Ngang")
                box.prop(pb,"location",index=2,text="Dọc")
            elif part in LIMBS:
                box.label(text=LIMBS[part][0])
                box.prop(pb,"location",text="Dịch")
                box.prop(controls(rig,part)[0],f'["{BLEND}"]',text="Mức IK",slider=True)
                if turn_name(part) in rig.pose.bones:
                    button = box.operator("wayfarer.select_control",text="Xoay bàn tay" if part.startswith("arm") else "Xoay bàn chân")
                    button.part, button.turn = part, True
            else:
                return
            box.operator("wayfarer.release_limb",text="Về tư thế gốc",icon="LOOP_BACK").part = part
            return
        for part,(label,_,_) in LIMBS.items():
            goal,pole,joint,end,ik = controls(rig,part)
            if pb in (joint.parent,joint,end) and ik.influence > 1.e-6:
                layout.operator("wayfarer.release_limb",text="Nhả IK để xoay từng đoạn",icon="UNPINNED").part = part
                break
            turn = rig.pose.bones.get(turn_name(part))
            if pb not in (goal,pole,turn):
                continue
            box = layout.box()
            box.label(text=label)
            row = box.row(align=True)
            for is_pole,title in ((False,"Điểm đích"), (True,"Hướng gập")):
                button = row.operator("wayfarer.select_control",text=title,depress=pb==(pole if is_pole else goal))
                button.part,button.pole = part,is_pole
            if turn:
                button = box.operator("wayfarer.select_control",text="Xoay bàn tay" if part.startswith("arm") else "Xoay bàn chân",depress=pb==turn)
                button.part,button.turn = part,True
            if pb == turn:
                box.prop(pb,"rotation_euler",text="Xoay")
            else:
                box.prop(pb,"location",text="Dịch cục bộ")
            if BLEND in goal:
                box.prop(goal,f'["{BLEND}"]',text="Mức IK",slider=True)
            box.operator("wayfarer.release_limb",text="Trả chi về clip",icon="LOOP_BACK").part = part
            return
        layout.label(text=BODY.get(pb.name,pb.name))
        channel = {"QUATERNION":"rotation_quaternion","AXIS_ANGLE":"rotation_axis_angle"}.get(pb.rotation_mode,"rotation_euler")
        layout.prop(pb,channel,text="Xoay")


def show_sidebar():
    for window in bpy.context.window_manager.windows:
        with bpy.context.temp_override(window=window):
            if not find_rig(bpy.context):
                continue
            for area in window.screen.areas:
                if area.type == "VIEW_3D" and area.spaces.active.show_region_ui:
                    for region in area.regions:
                        if region.type == "UI":
                            region.active_panel_category = "Wayfarer"
                    area.tag_redraw()


@persistent
def on_load(_):
    spring_state.clear()
    if not bpy.app.background and not bpy.app.timers.is_registered(show_sidebar):
        bpy.app.timers.register(show_sidebar,first_interval=.4)


@persistent
def spring_frame(scene, depsgraph=None):
    frame=scene.frame_current_final
    for rig in scene.objects:
        if rig.type!="ARMATURE" or "chest_spring" not in rig:
            continue
        chest=rig.pose.bones["spine_02"]
        basis=rig.matrix_world @ chest.matrix @ chest.bone.matrix_local.inverted()
        for side in ("L","R"):
            helper=rig.pose.bones["WFR_sway."+side]
            bone=rig.data.bones["breast."+side]
            anchor=basis @ bone.head_local
            key=(rig.as_pointer(),side)
            previous=spring_state.get(key)
            if not rig["female"] or not rig["chest_spring"]:
                if helper.location.length_squared: helper.location=(0,0,0)
                spring_state.pop(key,None)
                continue
            if previous and frame==previous[0]:
                continue
            if not previous or not 0<frame-previous[0]<=1.01 or (anchor-previous[1]).length>35:
                tip,vel=anchor.copy(),Vector((0,0,0))
            else:
                _,tip,vel=previous
                dt=(frame-previous[0])*scene.render.fps_base/scene.render.fps
                steps=max(1,int(dt*120)+1)
                for _ in range(steps):
                    vel+=((anchor-tip)*155-vel*20)*(dt/steps)
                    tip+=vel*(dt/steps)
                lag=tip-anchor
                if lag.length>1.8: tip=anchor+lag.normalized()*1.8
            helper.location=(basis @ bone.matrix_local).to_3x3().inverted_safe() @ (tip-anchor)
            spring_state[key]=(frame,tip,vel)


classes = (WAYFARER_OT_select, WAYFARER_OT_release, WAYFARER_OT_reset_pose, WAYFARER_OT_body, WAYFARER_OT_style, WAYFARER_PT_pose)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.app.handlers.load_post.append(on_load)
    bpy.app.handlers.frame_change_post.append(spring_frame)
    on_load(None)


def unregister():
    if bpy.app.timers.is_registered(show_sidebar):
        bpy.app.timers.unregister(show_sidebar)
    bpy.app.handlers.load_post.remove(on_load)
    bpy.app.handlers.frame_change_post.remove(spring_frame)
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)

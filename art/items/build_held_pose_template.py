"""blender -b -P this_file -- <Male1.blend> <output.blend>"""
import math
import subprocess
import importlib
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector


male, output = [Path(p).resolve() for p in sys.argv[sys.argv.index("--") + 1:]]
project = Path(__file__).resolve().parents[2]
exporter = Path(__file__).with_name("export_held_pose.py")
editor_file = Path(__file__).with_name("held_item_editor.py")
build_folder = "out/win64-058"


def object_in(scene, name, data=None, parent=None):
    obj = bpy.data.objects.new(name, data)
    scene.collection.objects.link(obj)
    obj.parent = parent
    return obj


def reference(scene, name, transform, parent=None):
    obj = object_in(scene, name, parent=parent)
    obj.matrix_basis = transform
    obj.empty_display_size = .018
    obj.hide_select = True
    return obj


def prepare_control(obj, role):
    obj["held_pose_control"] = role
    obj["display_scale"] = 1.
    obj.lock_scale = (True,) * 3
    return obj


bpy.ops.wm.read_factory_settings(use_empty=True)
first = bpy.context.scene
first.name = "01 • Tay và vật phẩm | Góc thứ nhất"
third = bpy.data.scenes.new("02 • Nhân vật và vật phẩm | Góc thứ ba")
first["held_view"]="first"
third["held_view"]="third"
window = bpy.context.window

# Use the shipping player's actual forearm triangles and normalized wrist pivot
# from RealmView::BindViewArm. glTF import converts Y-up coordinates to Blender.
bpy.ops.import_scene.gltf(filepath=str(project / "assets/models/player.glb"))
rig = next(o for o in first.objects if o.type=="ARMATURE")
body = next(o for o in first.objects if o.type=="MESH" and o.vertex_groups)
hand_head = rig.matrix_world @ rig.data.bones["hand.R"].head_local
body_coords = [body.matrix_world @ v.co for v in body.data.vertices]
bottom = min(v.z for v in body_coords)
player_scale = 1.83 / (max(v.z for v in body_coords)-bottom)
forearm = rig.data.bones["forearm.R"]
names = {b.name for b in [forearm,*forearm.children_recursive]}
indices = {v.index for v in body.data.vertices if v.groups and
           body.vertex_groups[max(v.groups,key=lambda g:g.weight).group].name in names}
arm_mesh = body.data.copy()
bm = bmesh.new()
bm.from_mesh(arm_mesh)
bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.index not in indices], context="VERTS")
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
bm.to_mesh(arm_mesh)
bm.free()
arm_mesh.transform(body.matrix_world)
coords = [v.co for v in arm_mesh.vertices]
lo, hi = (Vector(tuple(fn(p[i] for p in coords) for i in range(3))) for fn in (min,max))
wrist_center = (lo+hi)*.5
wrist_center.z = lo.z+.31*(hi.z-lo.z)
arm_mesh.transform(Matrix.Scale(.57/(hi.z-lo.z),4) @ Matrix.Translation(-wrist_center))
for obj in list(first.objects):
    bpy.data.objects.remove(obj,do_unlink=True)

# Bake an editable-file copy of the dressed Male1 in its reference position.
# Calibrate its grip to the game skeleton; its source file is never written.
with bpy.data.libraries.load(str(male)) as (available, loaded):
    loaded.scenes = [available.scenes[0]]
source_scene = loaded.scenes[0]
window.scene = source_scene
source_rig = next(o for o in source_scene.objects if o.type=="ARMATURE" and "hand.R" in o.data.bones)
source_rig.data.pose_position = "REST"
bpy.context.view_layer.update()
source_hand = source_rig.matrix_world @ source_rig.data.bones["hand.R"].head_local
art_scale = hand_head.z/source_hand.z
player_frame = Matrix.Translation((0,0,-bottom*player_scale)) @ Matrix.Scale(player_scale,4)
art_frame = player_frame @ Matrix.Translation(hand_head-source_hand*art_scale) @ Matrix.Scale(art_scale,4)
deps = bpy.context.evaluated_depsgraph_get()
for obj in source_scene.objects:
    if obj.type!="MESH" or obj.hide_render or not obj.visible_get():
        continue
    evaluated = obj.evaluated_get(deps)
    mesh = bpy.data.meshes.new_from_object(evaluated)
    part = object_in(third, "Male1 • " + obj.name, mesh)
    part.matrix_world = art_frame @ evaluated.matrix_world
    part.hide_select = True
window.scene = first
bpy.data.scenes.remove(source_scene)

# The game catalog supplies the wrist and grip matrices for the selected item.
wrist_base = reference(first,"Điểm gốc cổ tay",Matrix.Identity(4))
hand = prepare_control(object_in(first,"TAY • góc thứ nhất",arm_mesh,parent=wrist_base),"wrist")
third_socket = player_frame @ hand_head + Vector((0,-.09,-.075))
controls = {}
for scene,role in [(first,"first"),(third,"third")]:
    label = "góc thứ nhất" if role=="first" else "góc thứ ba"
    ref = reference(scene,"Điểm nắm • "+label,Matrix.Identity(4),hand if role=="first" else None)
    shared = prepare_control(object_in(scene,"CHUNG • "+label,parent=ref),"common_"+role)
    shared.empty_display_size = .055
    obj = prepare_control(object_in(scene,"VẬT PHẨM • "+label,parent=shared),role)
    obj.empty_display_size = .1
    obj.instance_type = "COLLECTION"
    controls[role] = obj
config = controls["first"]
config["held_template_version"]=2
config["game_project"]=project.as_posix()
config["build_folder"]=build_folder
config["third_socket"]=list(third_socket)
sys.path.insert(0,str(editor_file.parent))
editor=importlib.import_module("held_item_editor")
editor.register()
editor.open_catalog_item(3)
editor.restore_common()
third_item=controls["third"]


def camera_and_studio(scene, is_first):
    world = bpy.data.worlds.new(scene.name)
    world.use_nodes = True
    sky = world.node_tree.nodes["Background"]
    sky.inputs["Color"].default_value = (.14,.17,.21,1)
    sky.inputs["Strength"].default_value = .65
    scene.world = world
    camera = object_in(scene,"Camera • "+scene.name[:2],bpy.data.cameras.new(scene.name))
    scene.camera = camera
    camera.hide_select = True
    if is_first:
        camera.rotation_euler=(math.pi/2,0,0)
        camera.data.sensor_fit="VERTICAL"
        camera.data.lens=camera.data.sensor_height/(2*math.tan(math.radians(25)))
        camera.data.clip_start=.015
        target=Vector((.3,1,0))
    else:
        target = Vector((-.09,0,.93))
        camera.location = (-2.95,-4.8,2.05)
        camera.rotation_euler = (target-camera.location).to_track_quat("-Z","Y").to_euler()
        camera.data.type="ORTHO"
        camera.data.ortho_scale=3.72
    for name,offset,energy,size in [("Key",(-2.2,-3,4),310,3),("Fill",(1.8,-1,2),130,3),("Rim",(1,2,2.8),200,2)]:
        data=bpy.data.lights.new(name,"AREA")
        light=object_in(scene,name,data)
        light.location=target+Vector(offset)
        light.rotation_euler=(target-light.location).to_track_quat("-Z","Y").to_euler()
        data.energy=energy
        data.shape="DISK"
        data.size=size
        light.hide_select=True
        light.hide_set(True,view_layer=scene.view_layers[0])
    scene.render.engine="CYCLES"
    scene.cycles.samples=5
    scene.cycles.use_denoising=True
    scene.render.resolution_x=960
    scene.render.resolution_y=540
    scene.render.resolution_percentage=100
    scene.frame_end=96
    scene.frame_set(1)


for scene,active in [(third,third_item),(first,hand)]:
    window.scene=scene
    scene.transform_orientation_slots[0].type="LOCAL"
    camera_and_studio(scene,scene==first)
    bpy.ops.object.select_all(action="DESELECT")
    active.select_set(True)
    bpy.context.view_layer.objects.active=active
for area in window.screen.areas:
    if area.type=="VIEW_3D":
        space=area.spaces.active
        space.region_3d.view_perspective="CAMERA"
        space.region_3d.view_camera_zoom=8
        space.shading.type="MATERIAL"
        space.show_region_ui=True
        space.overlay.show_floor=False
        space.overlay.show_axis_x=False
        space.overlay.show_axis_y=False
        space.overlay.show_relationship_lines=False
        space.overlay.show_cursor=False
    elif area.type=="PROPERTIES":
        area.spaces.active.context="OBJECT"
window.workspace.name="Chỉnh hướng cầm"
manual=bpy.data.texts.new("Hướng dẫn")
manual.write("Mở file mẫu, vào thanh bên (N) → Vật phẩm → Chọn vật phẩm.\n"
             "Chọn item từ game hoặc nhập model với ID mới. Chọn Tay, Chung hoặc Riêng, rồi G dịch / R xoay.\n"
             "Đổi góc nhìn bằng nút trong bảng. Xuất riêng cho item, cho tất cả item hoặc cho cổ tay.\n"
             "Ctrl+S lưu cả bản nháp trong file Blender. Trên máy chưa cài bảng, có thể mở bằng Mo mau cam vat pham.cmd.\n")
bpy.data.texts.load(str(editor_file)).name="Bat bang vat pham.py"
bpy.data.texts.load(str(exporter)).name="Xuat tu the.py"
bpy.ops.outliner.orphans_purge(do_recursive=True)
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=str(output),compress=True)
# Keep the command relative to this template so paths with spaces/Unicode survive cmd.exe.
cmd = subprocess.list2cmdline([bpy.app.binary_path])+' "%~dp0'+output.name+'" --python '+subprocess.list2cmdline([str(editor_file)])
(output.parent/"Mo mau cam vat pham.cmd").write_text("@echo off\n"+cmd+"\n",encoding="utf8")
cmd = subprocess.list2cmdline([bpy.app.binary_path])+' -b "%~dp0'+output.name+'" --disable-autoexec --python-exit-code 1 -P '+subprocess.list2cmdline([str(exporter)])+' -- ITEM'
(output.parent/"Cap nhat tu the cam.cmd").write_text("@echo off\n"+cmd+"\nif errorlevel 1 pause\n",encoding="utf8")

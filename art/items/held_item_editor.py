"""Ashen Wilds held-item authoring panel for Blender."""
from pathlib import Path
import math
import runpy
import struct
import subprocess
from tempfile import TemporaryDirectory

import bpy
from bpy.app.handlers import persistent
from bpy.props import EnumProperty, IntProperty, StringProperty
from bpy_extras.io_utils import ImportHelper
from mathutils import Matrix, Quaternion, Vector


BASIS=Matrix.Rotation(math.pi/2,4,"X")
entries={}
choices=[]
catalog_stamp=None
installed_project=None


def controls():
    return {o["held_pose_control"]:o for o in bpy.data.objects if "held_pose_control" in o}


def tool_paths(cfg):
    project = Path(bpy.path.abspath(cfg["game_project"])).resolve()
    build = (project / cfg["build_folder"]).resolve()
    if installed_project is not None and (project != installed_project or not build.is_relative_to(project)):
        raise ValueError("Đường dẫn game trong mẫu khác với dự án đã cài bảng Vật phẩm.")
    return project, build


def catalog_dir():
    return Path(bpy.path.abspath(controls()["first"]["game_project"]))/"build/held-item-catalog"


def catalog():
    global catalog_stamp
    folder=catalog_dir()
    path=folder/"items.tsv"
    stamp=(str(path),path.stat().st_mtime_ns)
    if catalog_stamp==stamp:
        return entries
    vi=Path(controls()["first"]["game_project"])/"assets/ui/vi.tsv"
    labels=dict(line.split("\t",1) for line in vi.read_text(encoding="utf-8-sig").splitlines() if "\t" in line)
    records={}
    for line in path.read_text(encoding="utf8").splitlines():
        key,name,numbers,image=line.split("\t")
        vals=list(map(float,numbers.split()))
        if len(vals)!=51:
            raise ValueError(f"Dữ liệu góc cầm hỏng tại ID {key}")
        frames=[]
        for start in (3,19,35):
            m=Matrix([vals[i:i+4] for i in range(start,start+16,4)]).transposed()
            frames.append(BASIS @ m @ BASIS.inverted())
        anchor=BASIS @ (Vector(vals[:3])-Vector((.5,0,.5)))
        records[int(key)]=(labels.get(name,name),anchor,*frames,image)
    entries.clear()
    entries.update(records)
    catalog_stamp=stamp
    return entries


def pose_path(name):
    return Path(controls()["first"]["game_project"])/"assets/models/items/held_poses"/name


def read_pose(path):
    result={}
    if path.exists():
        for line in path.read_text(encoding="ascii").splitlines():
            role,*raw=line.split()
            x,y,z,qx,qy,qz,qw=map(float,raw)
            result[role]=[* (BASIS @ Vector((x,y,z))),
                          *(BASIS.to_quaternion() @ Quaternion((qw,qx,qy,qz)) @ BASIS.to_quaternion().inverted())]
    return result


def set_pose(obj, values):
    obj.location=values[:3]
    obj.rotation_euler=Quaternion(values[3:]).to_euler()


IDENTITY=(0,0,0,1,0,0,0)


def restore_common():
    c=controls()
    for role,pose in read_pose(pose_path("default.pose")).items():
        set_pose(c["common_"+role],pose)
    set_pose(c["wrist"],read_pose(pose_path("wrist.pose")).get("wrist",IDENTITY))


def item_mesh(folder,item_id,image):
    name=f"Catalog • {item_id}"
    collection=next((c for c in bpy.data.collections if c.get("native_item")==item_id),None)
    if collection and collection.get("catalog_version")==str(catalog_stamp):
        return collection
    raw=(folder/f"{item_id}.mesh").read_bytes()
    count,=struct.unpack_from("<I",raw)
    if count%3 or not count or len(raw)!=4+32*count:
        raise ValueError(f"Mesh không hợp lệ cho ID {item_id}")
    vertices=[]
    uv=[]
    for x,y,z,nx,ny,nz,u,v in struct.iter_unpack("<8f",memoryview(raw)[4:]):
        vertices.append((x-.5,.5-z,y))
        uv.append((u,1-v))
    mat_name="Held catalog • "+image
    mat=bpy.data.materials.get(mat_name)
    if not mat:
        mat=bpy.data.materials.new(mat_name)
        mat.use_nodes=True
        node=mat.node_tree.nodes.new("ShaderNodeTexImage")
        node.image=bpy.data.images.load(str(folder/image),check_existing=True)
        node.image.pack()
        node.interpolation="Closest"
        bsdf=mat.node_tree.nodes.get("Principled BSDF")
        mat.node_tree.links.new(node.outputs["Color"],bsdf.inputs["Base Color"])
        mat.node_tree.links.new(node.outputs["Alpha"],bsdf.inputs["Alpha"])
        bsdf.inputs["Roughness"].default_value=.85
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(vertices,[],[(i,i+1,i+2) for i in range(0,count,3)])
    layer=mesh.uv_layers.new()
    for loop in mesh.loops:
        layer.data[loop.index].uv=uv[loop.vertex_index]
    mesh.materials.append(mat)
    if collection:
        for old in list(collection.objects):
            collection.objects.unlink(old)
            if not old.users:
                bpy.data.objects.remove(old)
    else:
        collection=bpy.data.collections.new(name)
    collection["catalog_version"]=str(catalog_stamp)
    collection["native_item"]=item_id
    collection.objects.link(bpy.data.objects.new(name,mesh))
    return collection


def imported(item_id):
    return next((c for c in bpy.data.collections if c.get("import_id")==item_id),None)


def switch(item_id, collection, reference_id):
    c=controls()
    cfg=c["first"]
    if "drafts" not in cfg:
        cfg["drafts"]={}
    old=cfg.get("item_id")
    if old:
        cfg["drafts"][str(old)]={r:[*c[r].location,*c[r].rotation_euler.to_quaternion()] for r in ("first","third")}
    poses=cfg["drafts"].get(str(item_id))
    if poses is None:
        poses=read_pose(pose_path(f"{item_id}.pose"))
    label,anchor,arm,fp,tp,_=catalog()[reference_id]
    collection.instance_offset=anchor
    c["wrist"].parent.matrix_basis=arm
    for role,frame in (("first",fp),("third",tp)):
        obj=c[role]
        origin,rotation,scale=frame.decompose()
        if role=="third":
            origin+=Vector(cfg["third_socket"])
        shared=c["common_"+role]
        shared.parent.matrix_basis=Matrix.Translation(origin) @ rotation.to_matrix().to_4x4()
        obj.instance_collection=collection
        obj.scale=scale
        obj["display_scale"]=scale.x
        set_pose(obj,poses.get(role,IDENTITY))
    cfg["item_id"]=item_id
    cfg["reference_id"]=reference_id
    cfg["item_label"]=collection.get("source_name",label)
    bpy.context.view_layer.update()


def open_catalog_item(item_id):
    custom=imported(item_id)
    if custom:
        switch(item_id,custom, item_id if item_id in catalog() else custom["reference_id"])
        return
    row=catalog()[item_id]
    switch(item_id,item_mesh(catalog_dir(),item_id,row[-1]),item_id)


def import_item(path,item_id):
    if not 1<=item_id<=65535:
        raise ValueError("Nhập ID vật phẩm trong khoảng 1–65535.")
    cfg=controls()["first"]
    reference_id=item_id if item_id in catalog() else cfg["reference_id"]
    window=bpy.context.window
    original=window.scene
    staging=None
    try:
        if path.suffix.lower()==".blend":
            with bpy.data.libraries.load(str(path)) as (available,loaded):
                if not available.scenes:
                    raise ValueError("File Blender không có scene.")
                loaded.scenes=[available.scenes[0]]
            staging=loaded.scenes[0]
            window.scene=staging
        else:
            staging=bpy.data.scenes.new("Held item import")
            window.scene=staging
            ops={".glb":bpy.ops.import_scene.gltf,".gltf":bpy.ops.import_scene.gltf,
                 ".fbx":bpy.ops.wm.fbx_import,".obj":bpy.ops.wm.obj_import}
            if path.suffix.lower() not in ops:
                raise ValueError("Chọn file Blender, FBX, glTF hoặc OBJ.")
            result=ops[path.suffix.lower()](filepath=str(path))
            if 'FINISHED' not in result:
                raise ValueError("Blender chưa nhập được model.")
        objects={o for o in staging.objects if o.visible_get() and not o.hide_render and
                 (o.type=="MESH" or o.instance_type=="COLLECTION")}
        if not objects:
            raise ValueError("Model không có mesh hiển thị.")
        for obj in tuple(objects):
            while obj.parent:
                obj=obj.parent
                objects.add(obj)
        collection=bpy.data.collections.new(f"Item {item_id} • {path.stem}")
        for obj in objects:
            collection.objects.link(obj)
        collection["source_name"]=path.stem
        collection["reference_id"]=reference_id
    finally:
        window.scene=original
        if staging:
            bpy.data.scenes.remove(staging)
    previous=imported(item_id)
    switch(item_id,collection,reference_id)
    collection.use_fake_user=True
    collection["import_id"]=item_id
    if previous:
        del previous["import_id"]
        previous.use_fake_user=False
    bpy.ops.file.pack_all()


def search_items(self,context):
    return choices


class HELD_OT_pick(bpy.types.Operator):
    bl_idname="held.pick"
    bl_label="Tìm vật phẩm theo tên hoặc ID"
    bl_property="item"
    item: EnumProperty(items=search_items)

    def invoke(self,context,event):
        try:
            rows={i:r[0] for i,r in catalog().items()}
            rows.update({c["import_id"]:c["source_name"] for c in bpy.data.collections if "import_id" in c})
            choices[:]=[(str(i),f"{name}  ·  {i}","") for i,name in sorted(rows.items(),key=lambda row:row[1].casefold())]
            context.window_manager.invoke_search_popup(self)
            return {'RUNNING_MODAL'}
        except Exception as err:
            self.report({'ERROR'},str(err))
            return {'CANCELLED'}

    def execute(self,context):
        try:
            open_catalog_item(int(self.item))
            return {'FINISHED'}
        except Exception as err:
            self.report({'ERROR'},str(err))
            return {'CANCELLED'}


class HELD_OT_import(bpy.types.Operator,ImportHelper):
    bl_idname="held.import_model"
    bl_label="Nhập model vật phẩm"
    filename_ext=""
    filter_glob: StringProperty(default="*.blend;*.fbx;*.obj;*.gltf;*.glb",options={'HIDDEN'})
    item_id: IntProperty(name="ID vật phẩm",min=0,max=65535)

    def draw(self,context):
        self.layout.prop(self,"item_id")
        self.layout.label(text="ID mới dùng kiểu cầm của mẫu đang xem.")
        self.layout.label(text="Tâm đáy model là gốc. 1 m tương ứng 1 block.")

    def execute(self,context):
        try:
            import_item(Path(self.filepath),self.item_id)
            return {'FINISHED'}
        except Exception as err:
            self.report({'ERROR'},str(err))
            return {'CANCELLED'}


class HELD_OT_control(bpy.types.Operator):
    bl_idname="held.control"
    bl_label="Chọn điều khiển"
    role: StringProperty()

    def execute(self,context):
        obj=controls()[self.role]
        scene=next(s for s in bpy.data.scenes if obj.name in s.objects)
        context.window.scene=scene
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        context.view_layer.objects.active=obj
        return {'FINISHED'}


class HELD_OT_export(bpy.types.Operator):
    bl_idname="held.export_pose"
    bl_label="Áp dụng tư thế vào game"
    scope: StringProperty()

    def execute(self,context):
        try:
            project, _ = tool_paths(controls()["first"])
            script=project/"art/items/export_held_pose.py"
            runpy.run_path(str(script))["export_poses"](self.scope)
            self.report({'INFO'},"Đã cập nhật tư thế trong game.")
            return {'FINISHED'}
        except Exception as err:
            self.report({'ERROR'},str(err))
            return {'CANCELLED'}


class HELD_OT_refresh(bpy.types.Operator):
    bl_idname="held.refresh_catalog"
    bl_label="Đọc lại danh mục từ bản game"

    def execute(self,context):
        cfg=controls()["first"]
        try:
            _, build = tool_paths(cfg)
            exe=build/"Release/AshenWilds.exe"
            folder=catalog_dir()
            folder.mkdir(parents=True,exist_ok=True)
            with TemporaryDirectory(dir=folder.parent) as tmp:
                stage=Path(tmp)
                subprocess.run([str(exe),"--export-held-catalog",str(stage)],check=True)
                if not (stage/"items.tsv").stat().st_size:
                    raise ValueError("Bản game trả về danh mục trống.")
                for f in stage.iterdir():
                    if f.name!="items.tsv":
                        f.replace(folder/f.name)
                (stage/"items.tsv").replace(folder/"items.tsv")
            for mat in bpy.data.materials:
                if mat.name.startswith("Held catalog • ") and mat.use_nodes:
                    for node in mat.node_tree.nodes:
                        if node.type=="TEX_IMAGE" and node.image:
                            node.image.filepath=str(catalog_dir()/mat.name.split(" • ",1)[1])
                            if node.image.packed_file:
                                node.image.unpack(method='USE_ORIGINAL')
                            node.image.reload()
                            node.image.pack()
            open_catalog_item(cfg["item_id"])
            self.report({'INFO'},f"Đã đọc {len(catalog())} vật phẩm.")
            return {'FINISHED'}
        except Exception as err:
            self.report({'ERROR'},str(err))
            return {'CANCELLED'}


class HELD_PT_editor(bpy.types.Panel):
    bl_label="Hướng cầm vật phẩm"
    bl_idname="HELD_PT_editor"
    bl_space_type="VIEW_3D"
    bl_region_type="UI"
    bl_category="Vật phẩm"

    @classmethod
    def poll(cls,context):
        return context.scene and context.scene.get("held_view") in ("first","third")

    def draw(self,context):
        c=controls()
        cfg=c["first"]
        ui=self.layout
        ui.label(text=f'{cfg["item_label"]}  ·  {cfg["item_id"]}')
        row=ui.row(align=True)
        row.operator("held.pick",text="Chọn vật phẩm",icon="VIEWZOOM")
        row.operator("held.refresh_catalog",text="",icon="FILE_REFRESH")
        ui.operator("held.import_model",text="Nhập model mới…",icon="IMPORT")
        ui.separator()
        role=context.scene["held_view"]
        row=ui.row(align=True)
        for key,title in (("first","Góc thứ nhất"),("third","Góc thứ ba")):
            row.operator("held.control",text=title,depress=key==role).role=key
        for target,title,scope in [(role,"Riêng vật phẩm này","ITEM"),("common_"+role,"Mọi vật phẩm","COMMON"),("wrist","Tay góc thứ nhất","WRIST")]:
            row=ui.split(factor=.64,align=True)
            row.operator("held.control",text=title,depress=context.active_object==c[target]).role=target
            row.operator("held.export_pose",text="Áp dụng").scope=scope


classes=(HELD_OT_pick,HELD_OT_import,HELD_OT_control,HELD_OT_export,HELD_OT_refresh,HELD_PT_editor)


def show_panel():
    for window in bpy.context.window_manager.windows:
        if not window.scene or window.scene.get("held_view") not in ("first", "third"):
            continue
        for area in window.screen.areas:
            if area.type != "VIEW_3D":
                continue
            area.spaces.active.show_region_ui = True
            region = next((r for r in area.regions if r.type == "UI"), None)
            if region:
                try:
                    region.active_panel_category = HELD_PT_editor.bl_category
                except RuntimeError:
                    pass
            area.tag_redraw()


@persistent
def on_file_open(_unused):
    if not bpy.app.background and not bpy.app.timers.is_registered(show_panel):
        bpy.app.timers.register(show_panel, first_interval=0.4)


def register():
    # The template's .cmd or Text Editor can also request this panel.
    if getattr(bpy.types, HELD_PT_editor.bl_idname, None) is not None:
        return
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.app.handlers.load_post.append(on_file_open)
    on_file_open(None)


def unregister():
    if on_file_open not in bpy.app.handlers.load_post:
        return
    bpy.app.handlers.load_post.remove(on_file_open)
    if bpy.app.timers.is_registered(show_panel):
        bpy.app.timers.unregister(show_panel)
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)


if __name__=="__main__":
    register()

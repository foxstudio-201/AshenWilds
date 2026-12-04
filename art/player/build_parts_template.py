"""Build an editable, packed parts library from the same meshes the game reads."""
from pathlib import Path
import sys
import math
import bpy

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paint import COLS, ROWS, KINDS
from pixel_hair import cut, hair_bind_point, tone

bpy.ops.wm.open_mainfile(filepath=str(HERE / "Wayfarer.blend"))
scene = bpy.context.scene
rig = bpy.data.objects["Armature"]
if rig.mode != "OBJECT":
    bpy.ops.object.mode_set(mode="OBJECT")
rig.data.pose_position = "REST"
body = bpy.data.objects["Wayfarer"]
bpy.ops.object.select_all(action="DESELECT")
body.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.mesh.separate(type="LOOSE")
bpy.ops.object.mode_set(mode="OBJECT")

def collection(name, parent):
    result = bpy.data.collections.new(name)
    parent.children.link(result)
    return result

def move(obj, dest):
    for group in list(obj.users_collection):
        group.objects.unlink(obj)
    dest.objects.link(obj)

body_parts = collection("Body and facial features", scene.collection)
for obj in list(bpy.context.selected_objects):
    if obj.type != "MESH":
        continue
    mesh = obj.data
    joint = obj.vertex_groups[mesh.vertices[0].groups[0].group].name
    uv = mesh.uv_layers.active.data[mesh.polygons[-1].loop_start].uv
    tile = min(ROWS - 1, int((1 - uv.y) * ROWS)) * COLS + min(COLS - 1, int(uv.x * COLS))
    material=mesh.materials[mesh.polygons[-1].material_index]
    pixel_names=("mouth","mouth","mouth","eye white","brow","iris","lid","chest wrap")
    obj.name = joint + " - " + (pixel_names[min(7,int((1-uv.y)*8))] if material.name=="Wayfarer pixel features" else KINDS[tile])
    if KINDS[tile]=="ear" and material.name!="Wayfarer pixel features":
        bpy.data.objects.remove(obj,do_unlink=True)
    else:
        move(obj,body_parts)
required={"head - nose","head - mouth","eye.L - iris","eye.R - iris","chest_wrap - chest wrap"}
assert required.issubset(body_parts.objects.keys())
wardrobe = collection("Wardrobe styles", scene.collection)
before = set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=str(HERE.parents[1] / "assets/models/wardrobe/wardrobe.glb"))
styles = {}
# glTF import may already compensate for the source scene's centimetre unit.
imported = [obj for obj in set(bpy.data.objects) - before if obj.type == "MESH"]
hair_height = max((obj.matrix_world @ v.co).z for obj in imported if obj.name.startswith("Hair1|") for v in obj.data.vertices)
multiplier = 100 if hair_height < 3 else 1
for obj in imported:
    style, bone, *_ = obj.name.split("|")
    if style not in styles:
        styles[style] = collection(style, wardrobe)
        styles[style].hide_viewport = styles[style].hide_render = style not in {"Hair1","Ear1","Shirt1","Trousers1","Boots1"}
    if style.startswith("Hair"):
        # Keep the editable library in quads. The renderer triangulates each cell.
        points,quads=cut(int(style[4:]),obj.name.split("|")[-1])
        canonical=[hair_bind_point(p) for p in points]
        old=obj.data
        local_height=max(v.co.z for v in old.vertices)
        factor=local_height/max(p[1] for p in canonical)
        mesh=bpy.data.meshes.new(style+" square cells")
        mesh.from_pydata([(x*factor,-z*factor,y*factor) for x,y,z in canonical],[],quads)
        for mat in old.materials:mesh.materials.append(mat)
        uv=mesh.uv_layers.new(name="Weave")
        for face in mesh.polygons:
            shade=tone(face.vertices,points)
            coord=((1+62*(shade+.5)/8)/128,.75)
            for loop in face.loop_indices:uv.data[loop].uv=coord
        obj.data=mesh
        if not old.users:bpy.data.meshes.remove(old)
    obj.scale *= multiplier
    move(obj, styles[style])
    obj["attachment_bone"] = bone
    group = obj.vertex_groups.new(name="hips_lower" if bone=="pelvis" else bone)
    group.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")
    obj.parent = rig
    obj.modifiers.new("Wayfarer rig", "ARMATURE").object = rig

# The same original underlayer is visible in each non-bald style collection.
original=next(obj for obj in styles["Hair1"].objects if obj.name.endswith("|lining"))
for name,group in styles.items():
    if name.startswith("Hair") and name!="Hair1":group.objects.link(original)

# Rest pattern of the simulated cape. Keep the split hem and UVs used for artwork.
for style in range(1,4):
    verts, faces, coords = [], [], []
    for y in range(13):
        for x in range(10):
            u,v=x/9,y/12
            gx=(u-.5)*(.37+v*.21)
            gy=1.352-v*(.52 if style==1 else .97)+.027*v*v*abs(2*u-1)
            gz=-.174-v*.135-.022*math.sin(u*5*math.pi)*v-.018*(1-abs(2*u-1))
            verts.append((gx*100,-gz*100,gy*100))
            coords.append((1-u,1-v))
            i=y*10+x
            if x<9 and y<12 and not (style==3 and y>=7 and x==4):
                faces.extend([(i,i+1,i+10),(i+1,i+11,i+10)])
    mesh=bpy.data.meshes.new(f"Cape{style} cloth")
    mesh.from_pydata(verts,[],faces)
    uv=mesh.uv_layers.new(name="Artwork")
    for loop in mesh.loops:uv.data[loop.index].uv=coords[loop.vertex_index]
    obj=bpy.data.objects.new(mesh.name,mesh);styles[f"Cape{style}"].objects.link(obj)
    obj.vertex_groups.new(name="Shoulder pins").add(list(range(10)),1.0,"REPLACE")
bpy.ops.object.select_all(action="DESELECT")
from pose_board import open_pose_layout
open_pose_layout(rig)
# Use current packed pigments on the canonical authoring mannequin as well.
for mat in bpy.data.materials:
    if not mat.use_nodes: continue
    for node in mat.node_tree.nodes:
        if node.type!="TEX_IMAGE" or not node.image: continue
        image_name=Path(node.image.filepath).name
        if image_name in ("Wayfarer_Albedo.png","Wayfarer_Face.png","Wayfarer_Face_Overlay.png"):
            node.image=bpy.data.images.load(str(HERE/image_name),check_existing=False)
            node.image.pack()
            node.interpolation="Closest"
bpy.ops.file.pack_all()
bpy.context.preferences.filepaths.save_version=0
destination=Path(sys.argv[sys.argv.index("--")+1]) if "--" in sys.argv else HERE/"Wayfarer-Parts.blend"
bpy.ops.wm.save_as_mainfile(filepath=str(destination),compress=True)
print(f"Saved {len(body_parts.objects)} body parts and {len(styles)} wardrobe styles.")

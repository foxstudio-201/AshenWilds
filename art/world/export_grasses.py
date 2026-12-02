from pathlib import Path
from tempfile import TemporaryDirectory
import argparse
import json
import sys
import struct
import bpy
from mathutils import Matrix, Vector

world_art = Path(__file__).resolve().parent
root = world_art.parents[1]
blends = world_art / "blend/grass"
models = root / "assets/models/blocks"
textures = root / "assets/textures/world/tiles"
species = json.loads((world_art / "grass_species.json").read_text("utf-8"))


def create_missing(entry, destination):
    bpy.ops.wm.open_mainfile(filepath=str(blends / "meadow_grass.blend"))
    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    top = max((obj.matrix_world @ v.co).z for obj in meshes for v in obj.data.vertices)
    transform = Matrix.Diagonal((1, 1, entry["height"] / top, 1))
    image = bpy.data.images.load(str(textures / (entry["id"] + ".png")))
    image.pack()
    materials = {slot.material for obj in meshes for slot in obj.material_slots}
    for material in materials:
        material.name = entry["label"]
        material.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 1.
        for node in material.node_tree.nodes:
            if node.type == "TEX_IMAGE":
                node.image = image
    for obj in meshes:
        if obj.data.users > 1:
            obj.data = obj.data.copy()
        matrix = obj.matrix_world.copy()
        obj.data.transform(matrix.inverted() @ transform @ matrix)
        obj.data.update()
    for unused in list(bpy.data.images):
        if not unused.users:
            bpy.data.images.remove(unused)
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            area.spaces.active.region_3d.view_location.z = entry["height"] * .45
            area.spaces.active.region_3d.view_distance = max(2.45, entry["height"] * 2.7)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(destination),compress=True)


def update_game_texture(model, destination):
    data = model.read_bytes()
    json_size = struct.unpack_from("<I", data, 12)[0]
    document = json.loads(data[20:20+json_size])
    images = document["images"]
    if len(images) != 1 or images[0].get("mimeType") != "image/png":
        raise ValueError(f"{model.name} needs one shared 128 × 128 PNG")
    view = document["bufferViews"][images[0]["bufferView"]]
    start = 28 + json_size + view.get("byteOffset", 0)
    png = data[start:start+view["byteLength"]]
    if struct.unpack_from(">2I", png, 16) != (128, 128):
        raise ValueError(f"{model.name} needs a 128 × 128 texture")
    if not destination.exists() or destination.read_bytes() != png:
        destination.write_bytes(png)


def preview(entry, destination):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 12
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 384
    scene.render.resolution_y = 300
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.world = bpy.data.worlds.new("Skylight")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (.80,.87,.94,1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = .64
    bpy.ops.object.light_add(type="AREA",location=(-2.6,-3.4,4.8))
    sun = bpy.context.object
    sun.data.energy = 400
    sun.data.shape = "DISK"
    sun.data.size = 3.
    sun.rotation_euler = (-sun.location).to_track_quat("-Z","Y").to_euler()
    height = entry["height"]
    bpy.ops.object.camera_add(location=(2.0,-3.2,1.85+height*.48))
    camera = bpy.context.object
    camera.rotation_euler = (Vector((0,0,height*.49))-camera.location).to_track_quat("-Z","Y").to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = max(1.57,height*1.40+.60)
    scene.camera = camera
    scene.render.filepath = str(destination / (entry["id"] + ".png"))
    bpy.ops.render.render(write_still=True)


options = argparse.ArgumentParser()
options.add_argument("--create-missing",action="store_true")
options.add_argument("--only",choices=[entry["id"] for entry in species])
options.add_argument("--preview-dir",type=Path)
args = options.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
if args.preview_dir:
    args.preview_dir.mkdir(parents=True,exist_ok=True)
for entry in species:
    name = entry["id"]
    if args.only and args.only != name:
        continue
    path = blends / (name+".blend")
    if args.create_missing and not path.exists():
        create_missing(entry,path)
    else:
        bpy.ops.wm.open_mainfile(filepath=str(path))
    bpy.ops.object.select_all(action="DESELECT")
    meshes = [obj for obj in bpy.context.scene.objects if obj.type=="MESH"]
    for obj in meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    model = models / (name+".glb")
    with TemporaryDirectory(dir=models) as work:
        pending = Path(work) / model.name
        bpy.ops.export_scene.gltf(filepath=str(pending),export_format="GLB",use_selection=True,
                                  export_yup=True,export_image_format="AUTO",export_cameras=False,export_lights=False)
        update_game_texture(pending, textures / (name+".png"))
        pending.replace(model)
    if args.preview_dir:
        preview(entry,args.preview_dir)

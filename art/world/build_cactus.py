from math import dist
from pathlib import Path
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from timber_profile import timber_profile


root = Path(__file__).resolve().parents[2]
folder = root / "art/world/blend/cactus"
folder.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
image = bpy.data.images.load(str(root / "assets/textures/world/foliage/Plants/Cactus1_Texture.png"))
image.name = "Cactus1_Texture"
image.pack()
material = bpy.data.materials.new("Cactus rind")
material.use_nodes = True
material.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 1.
texture = material.node_tree.nodes.new("ShaderNodeTexImage")
texture.image = image
texture.interpolation = "Closest"
material.node_tree.links.new(texture.outputs["Color"], material.node_tree.nodes["Principled BSDF"].inputs["Base Color"])


def section(name, stations):
    profile = timber_profile(1)
    count = len(profile)
    vertices, faces, coords = [], [], []
    lengths = [0.]
    for index, point in enumerate(profile):
        lengths.append(lengths[-1] + dist(point, profile[(index + 1) % count]))
    travel = [0.]
    for previous, current in zip(stations, stations[1:]):
        travel.append(travel[-1] + dist(previous[:2], current[:2]))

    for x, z, width, axis_x, axis_z in stations:
        for u, v in profile:
            vertices.append((x + width*u*axis_x, width*v, z + width*u*axis_z))
    for row in range(len(stations) - 1):
        low, high = (.52 + .46 * t / travel[-1] for t in travel[row:row+2])
        for k in range(count):
            a, b = row*count+k, row*count+(k+1)%count
            faces.append((a, b, b+count, a+count))
            start = (k//4)*4
            span = lengths[start+4]-lengths[start]
            left, right = ((1+36*(t-lengths[start])/span)/64 for t in lengths[k:k+2])
            coords.append(((left, low), (right, low), (right, high), (left, high)))
    for row in (0, len(stations)-1):
        order = list(range(count))
        if row == 0:
            order.reverse()
        faces.append([row*count+k for k in order])
        coords.append([((50+18*profile[k][0])/64, 1-(11+18*profile[k][1])/64) for k in order])

    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    uv = mesh.uv_layers.new(name="Rind")
    for face, corners in zip(mesh.polygons, coords):
        for idx, point in zip(face.loop_indices, corners):
            uv.data[idx].uv = point
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    mesh.materials.append(material)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)


width = .68
models = {
    "cactus_stem": [(0, 0, width, 1, 0), (0, 1, width, 1, 0)],
    "cactus_crown": [(0, 0, width, 1, 0), (0, .48, width, 1, 0), (0, .54, .60, 1, 0)],
    "cactus_arm": [(-.74, .46, .48, 0, -1), (0, .46, .54, 1, -1),
                   (0, .83, width, 1, 0), (0, 1, width, 1, 0)],
}

bpy.context.preferences.filepaths.save_version = 0
for key, stations in models.items():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()
    section(key.replace("_", " ").title(), stations)
    for area in bpy.context.screen.areas:
        if area.type == 'VIEW_3D':
            area.spaces.active.region_3d.view_distance = 2.6
            area.spaces.active.region_3d.view_location = (0, 0, .45)
            area.spaces.active.shading.color_type = 'TEXTURE'
    bpy.ops.wm.save_as_mainfile(filepath=str(folder/(key+".blend")), compress=True)
    bpy.ops.export_scene.gltf(filepath=str(root/"assets/models/blocks"/(key+".glb")),
                              export_format="GLB", export_image_format="AUTO")

from pathlib import Path
import bpy

root = Path(__file__).resolve().parents[2]
source = root / "art/world/blend/stairs"
runtime = root / "assets/models/blocks"
source.mkdir(parents=True, exist_ok=True)
models = ("stair_straight", "stair_inner", "stair_outer")


def build(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    cells = {(x,y,0) for x in range(2) for y in range(2)}
    for x in range(2):
        for y in range(2):
            high = x == 1
            if name == "stair_inner":
                high = high or y == 1
            elif name == "stair_outer":
                high = high and y == 1
            if high:
                cells.add((x,y,1))
    points, faces, uv_faces = [], [], []
    index = {}
    for axis, positive, u, v in ((0,1,1,2),(0,-1,2,1),(1,1,2,0),(1,-1,0,2),(2,1,0,1),(2,-1,1,0)):
        for cell in sorted(cells):
            adjacent = list(cell)
            adjacent[axis] += positive
            if tuple(adjacent) in cells:
                continue
            face, tex = [], []
            for du,dv in ((0,0),(1,0),(1,1),(0,1)):
                corner = list(cell)
                corner[axis] += int(positive > 0)
                corner[u] += du
                corner[v] += dv
                key = tuple(corner)
                if key not in index:
                    index[key] = len(points)
                    points.append(((key[0]-1)*.5,(key[1]-1)*.5,key[2]*.5))
                face.append(index[key])
                tex.append((.5*key[1 if axis==0 else 0], .5*key[1 if axis==2 else 2]))
            faces.append(face)
            uv_faces.append(tex)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(points, [], faces)
    mesh.update()
    uv = mesh.uv_layers.new(name="Block UV")
    for polygon, coords in zip(mesh.polygons, uv_faces):
        for loop, coord in zip(polygon.loop_indices,coords):
            uv.data[loop].uv = coord
    ob = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(ob)
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    mat = bpy.data.materials.new("Golden planks")
    mat.use_nodes = True
    mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 1.
    image = bpy.data.images.load(str(root/"assets/textures/world/tiles/golden_planks.png"))
    image.name = "golden_planks"
    image.pack()
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = image
    tex.interpolation = "Closest"
    mat.node_tree.links.new(tex.outputs["Color"],mat.node_tree.nodes.get("Principled BSDF").inputs["Base Color"])
    mesh.materials.append(mat)
    for area in bpy.context.screen.areas:
        if area.type=="VIEW_3D":
            space=area.spaces.active
            space.region_3d.view_location=(0,0,.5)
            space.region_3d.view_distance=2.5
            space.shading.color_type="TEXTURE"
    bpy.ops.wm.save_as_mainfile(filepath=str(source/(name+".blend")),compress=True)


for model in models:
    path = source/(model+".blend")
    if path.exists():
        bpy.ops.wm.open_mainfile(filepath=str(path))
    else:
        build(model)
    bpy.ops.export_scene.gltf(filepath=str(runtime/(model+".glb")),export_format="GLB")

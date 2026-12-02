from pathlib import Path
import math
import random

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
MODELS = ROOT / "assets/models/blocks"
TILES = ROOT / "assets/textures/world/tiles"
BLENDS = ROOT / "art/world/blend/trees"
SPECIES = ("oak", "pine", "fir", "elder", "cherry")
DIRECTIONS = ((1, 0), (0, -1), (-1, 0), (0, 1))
TRUNK, LEAF = -1, -2
SUPPORTED = {TRUNK, LEAF, 4, 5, 13, 14, 21, 22, 23, 31, 54, 55, 56, 57, 58}


def design(species):
    rng = random.Random(2451 + SPECIES.index(species))
    cells = {}

    def place(x, y, z, shape, direction=0):
        p = (x, y, z)
        if p not in cells or shape != LEAF and cells[p][0] != TRUNK:
            cells[p] = (shape, direction)

    def advance(p, d, rise=0):
        dx, dz = DIRECTIONS[d % 4]
        return (p[0] + dx, p[1] + rise, p[2] + dz)

    def crown(p, rx, rz, tall):
        for dz in range(-rz, rz + 1):
            for dx in range(-rx, rx + 1):
                edge = 1.0 + rng.uniform(-.14, .14)
                r = (dx / rx) ** 2 + (dz / rz) ** 2
                for dy in range(-1, tall + 1):
                    if r + ((dy - .15) / (tall + .55)) ** 2 <= edge:
                        place(p[0] + dx, p[1] + dy, p[2] + dz, LEAF)

    fir = species in ("pine", "fir")
    elder = species == "elder"
    cherry = species == "cherry"
    height = {"oak": 9, "pine": 11, "fir": 19, "elder": 16, "cherry": 10}[species]
    spine = []
    x = z = 0
    for y in range(height):
        offsets = {3: (1, 0), 5: (1, 0), 7: (0, -1), 8: (-1, 0)} if cherry else {height // 2: (1, 0)}
        if not fir and y in offsets:
            place(x, y, z, TRUNK)
            dx, dz = offsets[y]
            x += dx
            z += dz
        spine.append((x, y, z))
        place(x, y, z, TRUNK)
        if elder and y < 8:
            place(x - 1, y, z, TRUNK)
            if y < 5:
                place(x, y, z + 1, TRUNK)
                place(x - 1, y, z + 1, TRUNK)
        if cherry and y < 3:
            place(x + int(y > 0), y, z + int(y < 2), TRUNK)

    if fir:
        for y in range(2, height):
            maximum = (5.4 if species == "fir" else 3.6) * (1 - (y - 2) / (height - 1))
            radius = .8 + maximum * (.64, 1, .86)[(y - 2) % 3]
            width = math.ceil(radius)
            for z in range(-width, width + 1):
                for x in range(-width, width + 1):
                    edge = radius * (.91 + .09 * math.cos(5 * math.atan2(z, x) + y // 3)) + rng.uniform(-.16, .16)
                    if x*x + z*z <= edge*edge:
                        place(x, y, z, LEAF)
        for y in range(3, height - 2, 3):
            length = min(4, 1 + (height - y) // 4)
            for d in range(4):
                p = advance(spine[y], d)
                for shape in (4, 13, 21, 58)[4-length:]:
                    place(*p, shape, d)
                    p = advance(p, d, -1 if shape == 21 else 0)
                place(*p, LEAF)
        place(0, height, 0, LEAF)
    else:
        for i, d in enumerate((2, 0, 1, 3, 0, 2) if elder or cherry else (0, 2, 1, 3)):
            fork_y = (height // 3 + (0, 2, 3, 1, 5, 6)[i]) if elder else (3 + (0, 2, 3, 1, 4, 5)[i])
            p = advance(spine[min(height-1, fork_y)], d)
            place(*p, 5, d)
            p = advance(p, d, 1)
            side = (-1, 1)[i % 2]
            place(*p, 54 if side == -1 else 55, d)
            if elder or cherry:
                crown((p[0], p[1]+2, p[2]), 2, 2, 2 if elder else 1)
            for twig in (d, (d + side) % 4):
                tip = advance(p, twig)
                if elder and twig == d:
                    place(*tip, 56 if side == 1 else 57, twig)
                    secondary = (twig-side) % 4
                    spur = advance(tip, secondary)
                    place(*spur, 58, secondary)
                    crown((spur[0], spur[1]+1, spur[2]), 2, 2, 1)
                    tip = advance(tip, twig)
                else:
                    place(*tip, 23, twig)
                    tip = advance(tip, twig, 1)
                place(*tip, 58, twig)
                if elder or cherry:
                    crown((tip[0], tip[1]+1, tip[2]), 2, 2, 1)
                p_leaf = advance(tip, twig, 1)
                crown(p_leaf, 3 if twig % 2 == 0 else 2, 2 if twig % 2 == 0 else 3, 1 if cherry else 2)
        crown((spine[-1][0], height, spine[-1][2]), 2, 2, 1)
        for d in range(4):
            p = advance((int(elder and d==2)*-1, 0, int(elder and d==3)), d)
            place(*p, 31, d)
    return cells


def material(tile, cutout=False):
    mat = bpy.data.materials.new(tile)
    mat.use_nodes = True
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.load(str(TILES / (tile + ".png")), check_existing=True)
    node.image.pack()
    node.interpolation = "Closest"
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    mat.node_tree.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 1.
    if cutout:
        mat.node_tree.links.new(node.outputs["Alpha"], bsdf.inputs["Alpha"])
    return mat


def prefab(name, surface, cap):
    bpy.ops.import_scene.gltf(filepath=str(MODELS / (name + ".glb")))
    imported = list(bpy.context.selected_objects)
    objects = [ob for ob in imported if ob.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for ob in objects:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    if len(objects) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    mesh = ob.data.copy()
    mesh.transform(ob.matrix_world)
    mesh.materials.clear()
    mesh.materials.append(surface)
    if cap:
        mesh.materials.append(cap)
    for face in mesh.polygons:
        face.material_index = int(cap is not None and abs(face.normal.z) > .94)
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    return mesh


def build(species, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    cells = design(species)
    tree = bpy.data.collections.new("Tree blocks")
    bpy.context.scene.collection.children.link(tree)
    native = species in ("fir","elder","cherry")
    prefix = species+"_" if native else ""
    bark = material(prefix+"bark")
    cap = material(prefix+"endgrain")
    leaves = material(prefix+"canopy" if native else "needles" if species=="pine" else "leaves", True)
    meshes = {}
    for shape in sorted({value[0] for value in cells.values()}):
        source = "log" if shape==TRUNK else "leaf_block" if shape==LEAF else f"tree_link_{shape:02}"
        meshes[shape] = prefab(source, leaves if shape==LEAF else bark, cap if shape==TRUNK else None)
    for (x,y,z),(shape,d) in sorted(cells.items()):
        name = "Trunk" if shape==TRUNK else "Canopy" if shape==LEAF else "Root" if shape==31 else "Bough"
        ob = bpy.data.objects.new(f"{name} [{x},{y},{z}]", meshes[shape]);tree.objects.link(ob)
        ob.location = (x,-z,y)
        ob.rotation_euler.z = d*math.pi/2
        ob["tree_shape"] = shape
    for area in bpy.context.screen.areas:
        if area.type=="VIEW_3D":
            space=area.spaces.active
            space.shading.color_type="TEXTURE"
            space.shading.type="MATERIAL"
            space.region_3d.view_rotation=Vector((-.44,.88,-.19)).to_track_quat("-Z","Y")
            space.region_3d.view_location=(0,0,9 if species=="fir" else 6)
            space.region_3d.view_distance=32 if species=="fir" else 25
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(path),compress=True)


def export_layout(species):
    cells={}
    for ob in bpy.context.scene.objects:
        if "tree_shape" not in ob:
            continue
        pos,rotation,scale=ob.matrix_world.decompose()
        raw=(pos.x,pos.z,-pos.y)
        p=tuple(round(c) for c in raw)
        shape=int(ob["tree_shape"])
        euler=rotation.to_euler()
        turn=round(euler.z/(math.pi*.5))
        if (p in cells or max(abs(c-v) for c,v in zip(p,raw))>.01 or max(abs(v-1) for v in scale)>.01
                or abs(euler.x)+abs(euler.y)>.01 or abs(euler.z-turn*math.pi*.5)>.01 or shape not in SUPPORTED
                or abs(p[0])>10 or abs(p[2])>10 or not 0<=p[1]<=60):
            raise ValueError(f"{species}: invalid voxel transform, duplicate or unsupported shape at {ob.name}")
        cells[p]=(shape,turn%4)
    if cells.get((0,0,0),(None,))[0]!=TRUNK:
        raise ValueError(f"{species}: missing base trunk at origin")
    lines=[f"inline constexpr ForestVoxel {species}Pattern[]={{"]
    for (x,y,z),(shape,d) in sorted(cells.items(),key=lambda it:(it[0][1],it[0][2],it[0][0])):
        lines.append(f"    {{{x},{y},{z},{shape},{d}}},")
    return lines+["};"]


if __name__=="__main__":
    BLENDS.mkdir(parents=True,exist_ok=True)
    lines=[]
    for species in SPECIES:
        source=BLENDS/(species+".blend")
        if source.exists():
            bpy.ops.wm.open_mainfile(filepath=str(source))
        else:
            build(species,source)
        lines.extend(export_layout(species))
    (MODELS/"forest_layouts.inc").write_text("\n".join(lines)+"\n",encoding="utf8")

"""Bake the loose-stone atlas and its inventory mesh using Blender."""
import struct
import math
from array import array
from pathlib import Path

import bpy


def bake(objects, target):
    root = Path(__file__).resolve().parents[2]
    workshop = root / "assets/models/items/workshop"
    tiles = root / "assets/textures/world/tiles"
    sources = []
    for path in (tiles / "cliff.png", tiles / "slate.png", workshop / "cobblestone.png"):
        image = bpy.data.images.load(str(path), check_existing=True)
        width, height = image.size
        colors = array("f", [0]) * (width * height * 4)
        image.pixels.foreach_get(colors)
        sources.append((width, height, colors))

    def sample(i, x, y):
        w, h, colors = sources[i]
        k = ((y % h) * w + x % w) * 4
        return colors[k:k + 3]

    pixels = array("f")
    for y in range(128):
        for x in range(128):
            family = (x // 64) + 2 * ((127 - y) // 64)
            u, v = x % 64, y % 64
            rock = sample(family % 2, u + 17 * family, v + 11 * family)
            # The middle of a cobble face supplies chipped grain without mortar courses.
            grain = sample(2, 8 + (u + v // 8) % 22, 7 + (v + u // 12) % 13)
            light = (.26 * rock[0] + .59 * rock[1] + .15 * rock[2]) * .77 + grain[1] * .23
            # Fractures and exposed facets follow the grain at the actual texel scale.
            seam = v - round(13 + 7*family + .26*u + 2*math.sin(u*.23 + family))
            if 4 < u < 53 and (u + 5*family) % 23 < 18:
                if seam == 0:
                    light *= .67
                elif seam == 1:
                    light *= 1.14
            fleck = (u*179 + v*197 + (u*v ^ (v//2)*113)) % 79
            if fleck < 3:
                light *= 1.21
            elif fleck == 4:
                light *= .79
            shade = ((.94, 1.01, 1.07), (1.18, 1.24, 1.36),
                     (1.13, 1.04, .90), (1.40, 1.40, 1.34))[family]
            pixels.extend([min(1.0, light * c) for c in shade] + [1.0])
    atlas = bpy.data.images.new("Stone fragments 128", width=128, height=128, alpha=False)
    atlas.pixels.foreach_set(pixels)
    atlas.filepath_raw = str(workshop / "stone_fragments.png")
    atlas.file_format = "PNG"
    atlas.save()
    atlas.pack()

    mat = bpy.data.materials.new("Chipped stone")
    mat.use_nodes = True
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image, tex.interpolation = atlas, "Closest"
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Roughness"].default_value = .97
    mat.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
    records = []
    for part, obj in enumerate(sorted(objects, key=lambda o: o.name)):
        mesh = obj.data
        mesh.materials.clear()
        mesh.materials.append(mat)
        uv = mesh.uv_layers.active or mesh.uv_layers.new(name="Pixel UV")
        for face in mesh.polygons:
            axis = max(range(3), key=lambda k: abs(face.normal[k]))
            u_axis, v_axis = ((1, 2), (0, 2), (0, 1))[axis]
            coords = [mesh.vertices[mesh.loops[i].vertex_index].co for i in face.loop_indices]
            left = min(v[u_axis] for v in coords)
            low = min(v[v_axis] for v in coords)
            u0 = (part % 2) * 64 + 2 + face.index % 4
            v0 = ((part // 2) % 2) * 64 + 5 + face.index % 6
            for i, v in zip(face.loop_indices, coords):
                uv.data[i].uv = ((u0 + (v[u_axis]-left)*112)/128,
                                 1-(v0 + (v[v_axis]-low)*112)/128)
        mesh.calc_loop_triangles()
        for tri in mesh.loop_triangles:
            for i in tri.loops:
                x, y, z = mesh.vertices[mesh.loops[i].vertex_index].co
                nx, ny, nz = tri.normal
                u, v = uv.data[i].uv
                records.append(struct.pack("<8f", x, z, -y, nx, nz, -ny, u, 1-v))
    (workshop / "stone_fragments.mesh").write_bytes(struct.pack("<I", len(records)) + b"".join(records))
    bpy.ops.wm.save_as_mainfile(filepath=str(target))


if __name__ == "__main__":
    bake([obj for obj in bpy.context.scene.objects if obj.type == "MESH"], bpy.data.filepath)

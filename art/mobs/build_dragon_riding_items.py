"""Bake the editable training staff and treat into the game's pixel item meshes."""
import math
import struct
import sys
from pathlib import Path

import bpy
from mathutils import Euler

sources, runtime = map(Path, sys.argv[sys.argv.index("--")+1:])
palette = [(71, 40, 32), (136, 82, 49), (181, 129, 73), (225, 179, 85),
           (48, 113, 113), (109, 211, 191), (169, 65, 44), (101, 142, 71)]


def piece(name, sides, rings, color, offset=(0, 0), tilt=0):
    verts = [(offset[0]+radius*math.cos(i*math.tau/sides), offset[1]+radius*math.sin(i*math.tau/sides), z)
             for z, radius in rings for i in range(sides)]
    faces = [tuple(reversed(range(sides)))]
    for j in range(len(rings)-1):
        for i in range(sides):
            a, b = j*sides+i, j*sides+(i+1)%sides
            faces.append((a, b, b+sides, a+sides))
    faces.append(tuple(range(len(verts)-sides, len(verts))))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    if tilt:
        pivot = rings[0][0]
        for v in mesh.vertices:
            v.co.x += (v.co.z-pivot)*tilt
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    mesh.materials.append(material)
    uv = mesh.uv_layers.new()
    for face in mesh.polygons:
        for j, loop in enumerate(face.loop_indices):
            u,v = [(0,0),(1,0),(1,1),(0,1)][j%4]
            uv.data[loop].uv = ((color*4+.5+3*u)/32,(1+13*v)/16)


for stem in ("dragon_staff", "dragon_treat"):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    im = bpy.data.images.new("Dragon riding palette", 32, 16, alpha=False)
    pixels = []
    for y in range(16):
        for x in range(32):
            tone = .90+.04*((x%4+2*y//3+(x+y)//5)%5)
            pixels.extend(min(1,c*tone/255) for c in palette[x//4])
            pixels.append(1)
    im.pixels[:] = pixels
    im.filepath_raw = str(runtime/"dragon_riding.png")
    im.file_format = "PNG"
    im.save()
    im.pack()
    material = bpy.data.materials.new("Painted pixels")
    material.use_nodes = True
    shader = material.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Roughness"].default_value = 1
    image = material.node_tree.nodes.new("ShaderNodeTexImage")
    image.image = im
    image.interpolation = "Closest"
    material.node_tree.links.new(image.outputs["Color"], shader.inputs["Base Color"])
    if stem == "dragon_staff":
        piece("Rowan shaft", 6, [(0,.037),(.10,.055),(.62,.044),(.82,.065)], 1)
        piece("Leather grip", 6, [(.18,.054),(.42,.052)], 0)
        for z in (.18,.26,.34,.41,.65,.80):
            piece("Binding", 6, [(z,.056),(z+.021,.056)], 2 if z<.5 else 3)
        for sign in (-1,1):
            piece("Carved horn", 5, [(.77,.052),(.89,.043),(.986,.012)], 3, (sign*.034,0), sign*.34)
        piece("Teal focus", 6, [(.79,.014),(.88,.056),(.97,.009)], 5)
    else:
        piece("Dried cactus fruit", 8, [(.04,.14),(.12,.24),(.28,.25),(.36,.15)], 6)
        piece("Leaf wrap", 8, [(.12,.25),(.19,.259)], 7)
        piece("Twine", 8, [(.143,.261),(.166,.261)], 3)
        piece("Stem", 5, [(.34,.042),(.42,.023)], 2, tilt=.32)
    data = []
    for obj in bpy.context.scene.objects:
        m = obj.data
        m.calc_loop_triangles()
        for t in m.loop_triangles:
            nx,ny,nz = t.normal
            for loop in t.loops:
                x,y,z = m.vertices[m.loops[loop].vertex_index].co
                u,v = m.uv_layers.active.data[loop].uv
                data.append((x,z,-y,nx,nz,-ny,u,1-v))
    with (runtime/(stem+".mesh")).open("wb") as out:
        out.write(struct.pack("<I",len(data)))
        for vert in data:
            out.write(struct.pack("<8f",*vert))
    for area in bpy.context.screen.areas:
        if area.type=="VIEW_3D":
            view=area.spaces.active
            view.shading.color_type="TEXTURE"
            view.region_3d.view_location=(0,0,.47 if stem=="dragon_staff" else .23)
            view.region_3d.view_distance=1.75
            view.region_3d.view_rotation=Euler((1.32,0,.42)).to_quaternion()
    bpy.ops.wm.save_as_mainfile(filepath=str(sources/(stem+".blend")))

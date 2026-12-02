from pathlib import Path
import math
import random
import struct
import zlib

import bpy
from mathutils import Vector


root = Path(__file__).resolve().parents[2]
blocks = root / 'assets/models/blocks'
texture = root / 'assets/textures/world/tiles/torch.png'


def paint():
    rng = random.Random(6104)
    bases = [(92, 55, 34), (67, 74, 80), (151, 101, 56), (163, 126, 89)]
    image = bytearray()
    for y in range(128):
        image.append(0)
        for x in range(128):
            region, u = divmod(x, 32)
            if region == 0:
                shade = 8 * math.sin(u * .9 + math.sin(y * .08)) - 11 * (u % 9 < 2)
            elif region == 1:
                shade = 5 * ((u // 4 + y // 8) % 3) + 17 * ((u + 2 * y) % 41 == 0)
            elif region == 2:
                shade = 9 * math.sin(u * .38) - 18 * (y % 29 < 2)
            else:
                seam = (y + u // 2) % 14
                shade = -38 if seam < 2 else 21 if seam == 2 else 0
            shade += rng.choice((-5, -2, 0, 0, 2, 5))
            image.extend(max(0, min(255, round(v + shade))) for v in bases[region])
    def chunk(label, body):
        return struct.pack('>I', len(body)) + label + body + struct.pack('>I', zlib.crc32(label + body))
    texture.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 128, 128, 8, 2, 0, 0, 0))
                        + chunk(b'IDAT', zlib.compress(image, 9)) + chunk(b'IEND', b''))


def build(wall):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    material = bpy.data.materials.new('Painted ash, black iron, bronze and linen')
    material.use_nodes = True
    tile = material.node_tree.nodes.new('ShaderNodeTexImage')
    tile.image = bpy.data.images.load(str(texture))
    tile.image.pack()
    tile.interpolation = 'Closest'
    material.node_tree.links.new(tile.outputs['Color'], material.node_tree.nodes.get('Principled BSDF').inputs['Base Color'])
    angle = math.radians(22)

    def part(name, vertices, faces, region, mounted=False):
        vertices = [Vector(v) for v in vertices]
        if wall and not mounted:
            for v in vertices:
                v.y, v.z = .35 + v.y * math.cos(angle) - v.z * math.sin(angle), .13 + v.y * math.sin(angle) + v.z * math.cos(angle)
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(vertices, [], faces)
        mesh.update()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        mesh.materials.append(material)
        uv = mesh.uv_layers.new()
        for poly in mesh.polygons:
            n = poly.normal
            axes = sorted(range(3), key=lambda axis: abs(n[axis]))[:2]
            axes.sort()
            for i in poly.loop_indices:
                v = vertices[mesh.loops[i].vertex_index]
                uv.data[i].uv = ((region + .05 + .9 * ((v[axes[0]] + .5) % 1)) / 4,
                                 .04 + .92 * (v[axes[1]] + .02))

    def rings(name, profile, region, sides=8):
        vertices = [(r * math.cos((i + .5) * math.tau / sides), r * math.sin((i + .5) * math.tau / sides), h)
                    for h, r in profile for i in range(sides)]
        faces = [tuple(reversed(range(sides)))]
        for row in range(len(profile) - 1):
            a = row * sides
            for i in range(sides):
                j = (i + 1) % sides
                faces.append((a+i, a+j, a+sides+j, a+sides+i))
        faces.append(tuple(range(len(vertices)-sides, len(vertices))))
        part(name, vertices, faces, region)

    def beam(name, start, end, width, depth, region, mounted=False):
        a, b = Vector(start), Vector(end)
        axis = (b-a).normalized()
        right = axis.cross(Vector((0, 1, 0)))
        if right.length < .01:
            right = axis.cross(Vector((0, 0, 1)))
        right.normalize()
        up = axis.cross(right).normalized()
        verts = [c + right * w * width/2 + up * d * depth/2 for c in (a,b)
                 for w,d in ((-1,-1),(1,-1),(1,1),(-1,1))]
        part(name, verts, [(3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)], region, mounted)

    rings('Ash stave', [(0,.048),(.035,.064),(.48,.058),(.61,.074)], 0)
    rings('Iron heel', [(0,.054),(.014,.066),(.060,.065),(.066,.058)], 1)
    rings('Lower hand binding', [(.14,.061),(.15,.067),(.33,.067),(.34,.060)], 3)
    rings('Brazier cup', [(.48,.058),(.50,.084),(.59,.098),(.625,.112),(.65,.113)], 1)
    for z,r in ((.50,.087),(.625,.119)):
        rings('Hammered bronze rim', [(z,r-.006),(z+.008,r),(z+.027,r),(z+.032,r-.005)], 2)
    rings('Pitch-soaked linen', [(.61,.078),(.68,.089),(.74,.080),(.79,.056)], 3)
    for i in range(4):
        t=i*math.pi/2
        beam('Basket tine', (.098*math.cos(t),.098*math.sin(t),.63),(.084*math.cos(t),.084*math.sin(t),.75),.023,.022,1)
    if wall:
        plate=[(-.072,.22),(.072,.22),(.116,.27),(.116,.59),(0,.68),(-.116,.59),(-.116,.27)]
        verts=[(x,y,z) for y in (.5,.457) for x,z in plate]
        sides=len(plate)
        faces=[tuple(reversed(range(sides))),tuple(range(sides,2*sides))]
        faces += [(i,(i+1)%sides,(i+1)%sides+sides,i+sides) for i in range(sides)]
        part('Forged wall plate',verts,faces,1,True)
        for z in (.29,.56):
            for x in (-.067,.067):
                beam('Bronze rivet',(x,.458,z),(x,.443,z),.024,.024,2,True)
        beam('Socket arm',(0,.465,.43),(0,.22,.43),.068,.060,1,True)
        beam('Diagonal brace',(0,.46,.30),(0,.24,.425),.040,.046,1,True)
        rings('Wall socket collar',[(.29,.067),(.296,.085),(.345,.085),(.35,.066)],1)
    stem='torch_wall' if wall else 'torch_standing'
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(root/'art/world'/f'{stem}.blend'))
    bpy.ops.export_scene.gltf(filepath=str(blocks/f'{stem}.glb'), export_format='GLB', export_yup=True)


paint()
build(False)
build(True)

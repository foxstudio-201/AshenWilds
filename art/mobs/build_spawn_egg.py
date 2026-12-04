import math
import random
import struct
import sys
from pathlib import Path

import bpy
from mathutils import Euler

root = Path(__file__).resolve().parents[2]
runtime = root / "assets/models/items"
destination = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
runtime.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)

width, height = 64, 32
randomizer = random.Random(179)
patches = []
for row, (v, count) in enumerate(((5, 6), (12, 8), (20, 7), (26, 5))):
    for col in range(count):
        u = (col + .3 + (row % 2)*.45) * width / count
        patches.append((int(u + randomizer.uniform(-2, 2)) % width, v + randomizer.randint(-2, 2),
                        randomizer.choice((1.6, 2.4, 3.3)), randomizer.choice((1.4, 2.4))))
palette = ((161, 179, 71), (106, 58, 43))
def linear(byte):
    c = byte / 255
    return c/12.92 if c <= .04045 else ((c+.055)/1.055)**2.4

def make_image(name, data, raw=False):
    image = bpy.data.images.new(name, width, height, alpha=True)
    if raw:
        image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(data)
    image.pack()
    return image

mask, paint = [], []
for y in range(height):
    for x in range(width):
        mark = any(min(abs(x-cx),width-abs(x-cx))/rx + abs(y-cy)/ry <= 1.17 for cx,cy,rx,ry in patches)
        shade = min(255, round(212 + 19*math.sin(.47*x + .36*y) * math.sin(.24*y-.18*x) + randomizer.choice((-7,0,0,5,9))))
        mask.extend((shade/255, float(mark), 0, 1))
        paint.extend([linear(round(c*shade/255)) for c in palette[int(mark)]]+[1])
mask_image = make_image("Species mask", mask, True)
mask_image.filepath_raw = str(runtime/"spawn_egg_mask.png")
mask_image.file_format = "PNG"
mask_image.save()
pigment = make_image("Goblin shell · olive and umber", paint)
material = bpy.data.materials.new("Speckled shell")
material.use_nodes = True
shader = material.node_tree.nodes.get("Principled BSDF")
shader.inputs["Roughness"].default_value = .96
tex = material.node_tree.nodes.new("ShaderNodeTexImage")
tex.image, tex.interpolation = pigment, "Closest"
material.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
rings = ((.015,.14), (.095,.265), (.25,.355), (.42,.37), (.63,.314), (.80,.227), (.935,.12), (.975,.055))
sides = 8
verts, faces, uv_faces = [], [], []
for z, radius in rings:
    for i in range(sides):
        a = (i+.5)*math.tau/sides
        verts.append((radius*math.cos(a),radius*math.sin(a),z))
for j in range(len(rings)-1):
    for i in range(sides):
        k = (i+1)%sides
        faces.append((j*sides+i,j*sides+k,(j+1)*sides+k,(j+1)*sides+i))
        uv_faces.append(((i/sides,rings[j][0]),((i+1)/sides,rings[j][0]),
                         ((i+1)/sides,rings[j+1][0]),(i/sides,rings[j+1][0])))
for ring, order in ((0, list(reversed(range(sides)))),(len(rings)-1,list(range(sides)))):
    faces.append(tuple(ring*sides+i for i in order))
    uv_faces.append(tuple((.5+.04*math.cos(i*math.tau/sides),(.05 if ring==0 else .95)+.04*math.sin(i*math.tau/sides)) for i in order))
mesh = bpy.data.meshes.new("Eight-sided shell")
mesh.from_pydata(verts,[],faces)
mesh.update()
egg = bpy.data.objects.new("Spawn Egg",mesh)
bpy.context.collection.objects.link(egg)
mesh.materials.append(material)
layer = mesh.uv_layers.new(name="Shell")
for poly, face_uv in zip(mesh.polygons,uv_faces):
    poly.use_smooth = False
    for loop, uv in zip(poly.loop_indices,face_uv):
        layer.data[loop].uv = uv
bpy.context.view_layer.objects.active = egg
egg.select_set(True)
for area in bpy.context.screen.areas:
    if area.type=="VIEW_3D":
        view = area.spaces.active
        view.shading.color_type="TEXTURE"
        view.region_3d.view_location=(0,0,.49)
        view.region_3d.view_distance=2.3
        view.region_3d.view_rotation=Euler((math.radians(73),0,math.radians(24))).to_quaternion()
        view.overlay.show_floor=False
mesh.calc_loop_triangles()
with (runtime/"spawn_egg.mesh").open("wb") as stream:
    stream.write(struct.pack("<I",len(mesh.loop_triangles)*3))
    for tri in mesh.loop_triangles:
        nx,ny,nz=tri.normal
        for loop in tri.loops:
            x,y,z=mesh.vertices[mesh.loops[loop].vertex_index].co
            u,v=layer.data[loop].uv
            stream.write(struct.pack("<8f",x,z,-y,nx,nz,-ny,u,1-v))
bpy.ops.wm.save_as_mainfile(filepath=str(destination))

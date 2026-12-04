"""Blender background build: -- <dragon_spear.bbmodel> <game asset directory>."""
import base64
import json
import math
import shutil
import struct
import sys
import zlib
from pathlib import Path

import bpy
from mathutils import Euler, Matrix, Vector


source, runtime = map(Path, sys.argv[sys.argv.index("--") + 1:])
model = json.loads(source.read_text(encoding="utf-8-sig"))
runtime.mkdir(parents=True, exist_ok=True)
groups = {g["uuid"]: g for g in model["groups"]}
elements = {e["uuid"]: e for e in model["elements"]}
turns = {"group9": 1, "group10": -1, "group13": 2}
period = 4
fps = 24
unit = 1 / 14
axes = Matrix.Rotation(math.pi / 2, 4, "X")
parts = {}
parent_groups = {}
origins = {}


def hierarchy(children, parent=Matrix.Identity(4), parent_name=None):
    for branch in children:
        group = groups[branch["uuid"]]
        origin = Vector(group["origin"])
        rotation = Euler(tuple(map(math.radians, group["rotation"]))).to_matrix().to_4x4()
        transform = parent @ Matrix.Translation(origin) @ rotation @ Matrix.Translation(-origin)
        parent_groups[group["name"]] = parent_name
        origins[group["name"]] = transform @ origin
        for child in branch["children"]:
            if isinstance(child, str):
                parts[group["name"]] = (elements[child], transform)
            else:
                hierarchy([child], transform, group["name"])


hierarchy(model["outliner"])
core, core_matrix = parts["group8"]
center = core_matrix @ ((Vector(core["from"]) + Vector(core["to"])) * .5)
assert set(turns).issubset(parts)
image_meta = model["textures"][0]
width, height = image_meta["width"], image_meta["height"]
scale_u, scale_v = width / image_meta["uv_width"], height / image_meta["uv_height"]
pixels = bytearray(width * height * 4)


def ink(hex_color):
    return bytes.fromhex(hex_color + "ff")


# Paint each island in face-local pixels. The head uses all three supplied
# double-sided planes; clear texels are the spaces between the orbiting runes.
steel = "161b32 29324c 394763 53667a 84949e".split()
brass = "39293a 704651 aa7659 e7b476 f8dba3".split()
leather = "271b2c 3e2734 59353e 784954 a5655a".split()
crystal = "372258 584281 8758bc b47ce9 dab4fb fbebff".split()


def paint(group, face, x, y, w, h):
    if group in turns:
        a, b = x + .5 - w / 2, y + .5 - h / 2
        if face == "down":
            b = -b
        theta = math.atan2(b, a) + {"group9": .2, "group10": .95, "group13": 1.65}[group]
        r = math.hypot(a, b) / (w * .5)
        arc = (theta / math.tau * 4) % 1
        tangent = min(arc, 1 - arc)
        if .72 < r < .86 and .09 < arc < .90:
            color = "f4c983" if group == "group10" else ("b596e4" if group == "group9" else "798de2")
            return ink(color if .75 < r < .83 else ("9e7059" if group == "group10" else "66578a"))
        if abs(r - .79) * 1.4 + tangent * 1.8 < .24:
            return ink("fff1c6" if group == "group10" else "f0daff")
        if .46 < r < .54 and .22 < arc < .58:
            return ink("a87160" if group == "group10" else "9074bb")
        return bytes(4)
    if group == "group8":
        # Faceted amethyst, with a stepped glint and a deep violet rim.
        dx, dy = (x + .5) / w, (y + .5) / h
        k = 2 + int(dx + dy < 1.13) + int(abs(dx - .32) + abs(dy - .28) < .27)
        if x == 0 or y == 0:
            k = 4
        if x == w - 1 or y == h - 1:
            k = 1
        if abs(dx - .32) + abs(dy - .28) < .15:
            k = 5
        return ink(crystal[k])
    if face in ("up", "down"):
        edge = min(x, y, w - 1 - x, h - 1 - y)
        return ink((brass if group in ("group2", "group5","group11","group12") else steel)[min(4, 1 + edge)])
    side = {"north": 0, "east": 1, "south": 2, "west": 3}[face]
    wrap = x + side * w
    facet = min(x, w - 1 - x)
    if group in ("group", "group3"):
        band = (y + wrap // 3) % 8
        k = 1 if band < 2 else (3 if band == 2 else 2)
        if (x + y // 4) % 7 == 0 and band > 3:
            k += 1
        if y < 2 or y >= h - 2:
            return ink(brass[3 if y in (0,h-2) else 1])
        return ink(leather[k])
    if group in ("group2", "group5"):
        edge=min(facet,y,h-1-y)
        if group=="group5" and edge>=2:
            radius=abs(2*x+1-w)+abs(2*y+1-h)
            return ink("dab1ed" if radius<4 else ("64466e" if radius<7 else brass[2]))
        return ink(brass[4 if x==1 or y==1 else (1 if edge==0 else 2+int(x+y<w))])
    if group in ("group11", "group12"):
        return ink((brass if y >= h-4 else steel)[4 if facet == 1 else (3 if x < w/2 else 1)])
    if group in ("group6", "group7"):
        if y < 3 or y > h-4:
            return ink(brass[3 if y in (1,h-2) else 2])
        glyph = (y // 2 + (x if group == "group6" else -x)) % 13
        if 2 <= x < w-2 and glyph < 2:
            return ink("aa86cc")
        return ink(steel[3 if x == 1 else 1 + int(x < .7*w) + int((x+y//7)%6==0)])
    # Bluish forged shaft, spaced brass ferrules and an engraved scale motif.
    if y in (2,3,5,h-7,h-5,h-4):
        return ink(brass[3 if y in (2,h-5) else 1])
    if 7 < y < h-8 and (y + 2*abs(x - w//2)) % 14 in (0,1):
        return ink(brass[2] if x in range(2,w-2) else steel[2])
    return ink(steel[3 if x == 1 else 1 + int(facet > 1) + int((wrap+y//9)%9==0)])


for group, (elem, _) in parts.items():
    for face, info in elem["faces"].items():
        u, v, u2, v2 = info["uv"]
        left, top, right, bottom = round(u*scale_u), round(v*scale_v), round(u2*scale_u), round(v2*scale_v)
        for y in range(top, bottom):
            for x in range(left, right):
                offset = 4 * (y * width + x)
                pixels[offset:offset+4] = paint(group, face, x-left, y-top, right-left, bottom-top)


def chunk(tag, payload):
    return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload))


raw = b"".join(b"\0"+pixels[y*width*4:(y+1)*width*4] for y in range(height))
png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B",width,height,8,6,0,0,0))
       + chunk(b"IDAT",zlib.compress(raw,9)) + chunk(b"IEND",b""))
atlas = runtime / "dragon_spear.png"
atlas.write_bytes(png)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 48
scene.cycles.transparent_max_bounces = 24
scene.cycles.use_denoising = True
image = bpy.data.images.load(str(atlas))
image.pack()


def material(name, glowing=False):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    shader = nodes.get("Principled BSDF")
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = image
    tex.interpolation = "Closest"
    links.new(tex.outputs["Color"], shader.inputs["Base Color"])
    links.new(tex.outputs["Alpha"], shader.inputs["Alpha"])
    shader.inputs["Metallic"].default_value = .25
    shader.inputs["Roughness"].default_value = .78
    if glowing:
        links.new(tex.outputs["Color"], shader.inputs["Emission Color"])
        ray = nodes.new("ShaderNodeLightPath")
        gain = nodes.new("ShaderNodeMath")
        gain.operation = "MULTIPLY"
        links.new(ray.outputs["Is Camera Ray"],gain.inputs[0])
        links.new(gain.outputs[0],shader.inputs["Emission Strength"])
        for frame, value in ((1,2.7),(25,3.3),(49,2.7),(73,3.3),(97,2.7)):
            gain.inputs[1].default_value = value
            gain.inputs[1].keyframe_insert("default_value",frame=frame)
    return mat


metal = material("Tempered steel, leather and gilt")
gem = material("Amethyst • camera emission", True)
faces = {
    "north": (3,2,1,0), "south": (6,7,4,5), "west": (7,3,0,4),
    "east": (2,6,5,1), "up": (7,6,2,3), "down": (0,1,5,4)
}
native = {}
for group,(elem, accumulated) in parts.items():
    lo,hi=list(elem["from"]),list(elem["to"])
    # The grip collar shares both Z faces with the crossing handle segments.
    if group=="group2":
        lo[2]-=.015;hi[2]+=.015
    corners=[(lo[0],lo[1],lo[2]),(hi[0],lo[1],lo[2]),(hi[0],hi[1],lo[2]),(lo[0],hi[1],lo[2]),
             (lo[0],lo[1],hi[2]),(hi[0],lo[1],hi[2]),(hi[0],hi[1],hi[2]),(lo[0],hi[1],hi[2])]
    origin=Vector(elem["origin"])
    rot=Euler(tuple(map(math.radians,elem.get("rotation",(0,0,0))))).to_matrix().to_4x4()
    transform=axes @ accumulated @ Matrix.Translation(origin) @ rot @ Matrix.Translation(-origin)
    positions=[(transform @ Vector(p))*unit for p in corners]
    polygons=[]; coords=[]
    for name, indices in faces.items():
        uv=elem["faces"][name]["uv"]
        if uv[0]==uv[2] or uv[1]==uv[3]:continue
        # Verify winding against the face's transformed outward direction (also for two-sided planes).
        outward={"north":(0,0,-1),"south":(0,0,1),"west":(-1,0,0),"east":(1,0,0),"up":(0,1,0),"down":(0,-1,0)}[name]
        uv_loop=[(uv[0],uv[1]),(uv[2],uv[1]),(uv[2],uv[3]),(uv[0],uv[3])]
        a,b,c=[positions[i] for i in indices[:3]]
        if (b-a).cross(c-a).dot(transform.to_3x3()@Vector(outward))<0:
            indices=indices[::-1];uv_loop.reverse()
        polygons.append(indices);coords.append(uv_loop)
    mesh=bpy.data.meshes.new(group)
    pivot=(axes @ (center if group in turns or group=="group8" else origins[group]))*unit
    mesh.from_pydata([p-pivot for p in positions],[],polygons);mesh.update()
    obj=bpy.data.objects.new(group,mesh);scene.collection.objects.link(obj);obj.location=pivot
    mesh.materials.append(gem if group=="group8" else metal)
    uvmap=mesh.uv_layers.new(name="Blockbench UV")
    for poly,uv_loop in zip(mesh.polygons,coords):
        for loop,(u,v) in zip(poly.loop_indices,uv_loop):
            uvmap.data[loop].uv=(u/image_meta["uv_width"],1-v/image_meta["uv_height"])
    if group in turns:
        for frame in (1,1+fps*period):
            obj.rotation_euler.z=(frame-1)/(fps*period)*math.tau*turns[group]
            obj.keyframe_insert("rotation_euler",index=2,frame=frame)
        act=obj.animation_data.action
        for layer in act.layers:
            for strip in layer.strips:
                for bag in strip.channelbags:
                    for fc in bag.fcurves:
                        for key in fc.keyframe_points:key.interpolation="LINEAR"
                        fc.modifiers.new("CYCLES")
        obj.rotation_euler.z=0
    mesh.calc_loop_triangles()
    records=native.setdefault(group if group in turns or group=="group8" else "shaft",[])
    for tri in mesh.loop_triangles:
        nx,ny,nz=tri.normal
        for idx in tri.loops:
            x,y,z=mesh.vertices[mesh.loops[idx].vertex_index].co+pivot
            u,v=uvmap.data[idx].uv
            records.append((x+.5,z,-y+.5,nx,nz,-ny,u,1-v))

scene.frame_set(1)
rest_origins={name:bpy.data.objects[name].location.copy() for name in parts}
for name,parent in parent_groups.items():
    if parent is not None:
        obj=bpy.data.objects[name];obj.parent=bpy.data.objects[parent]
        obj.location=rest_origins[name]-rest_origins[parent]

for name,records in native.items():
    with (runtime/(name+".mesh")).open("wb") as stream:
        stream.write(struct.pack("<I",len(records)))
        for row in records:stream.write(struct.pack("<8f",*row))
with (runtime/"orbits.txt").open("w",encoding="ascii") as stream:
    print(period,file=stream)
    for name,rate in turns.items():print(name,rate,file=stream)

scene.frame_start=1;scene.frame_end=period*fps;scene.render.fps=fps;scene.frame_set(1)
scene.world=bpy.data.worlds.new("Midnight")
scene.world.use_nodes=True
scene.world.node_tree.nodes["Background"].inputs["Color"].default_value=(.034,.047,.079,1)
scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value=.65


def look(obj,target):
    obj.rotation_euler=(Vector(target)-obj.location).to_track_quat("-Z","Y").to_euler()


for name,position,power,color,size in (
        ("Key",(-3,-4,5),425,(.94,.88,1),4),("Rim",(2,2,3),380,(.61,.76,1),3),
        ("Gold fill",(3,-2,.8),160,(1,.72,.53),3)):
    light=bpy.data.lights.new(name,"AREA");light.energy=power;light.color=color;light.shape="DISK";light.size=size
    obj=bpy.data.objects.new(name,light);scene.collection.objects.link(obj);obj.location=position;look(obj,(0,0,1.15))
camera=bpy.data.cameras.new("Portrait");camera.type="ORTHO";camera.ortho_scale=2.78
cam=bpy.data.objects.new("Portrait",camera);scene.collection.objects.link(cam);scene.camera=cam
target=Vector((center.x*unit*.4,0,1.17));cam.location=target+Vector((2.1,-6.6,1.35));look(cam,target)
cam.rotation_euler.rotate_axis("Z",math.radians(-18))
tree=bpy.data.node_groups.new("Crystal bloom","CompositorNodeTree");scene.compositing_node_group=tree
tree.interface.new_socket(name="Image",in_out="OUTPUT",socket_type="NodeSocketColor")
layers=tree.nodes.new("CompositorNodeRLayers");glare=tree.nodes.new("CompositorNodeGlare")
glare.inputs["Type"].default_value="Fog Glow";glare.inputs["Threshold"].default_value=1.1
glare.inputs["Strength"].default_value=.65;glare.inputs["Size"].default_value=.35
out=tree.nodes.new("NodeGroupOutput");tree.links.new(layers.outputs["Image"],glare.inputs["Image"]);tree.links.new(glare.outputs["Image"],out.inputs[0])
scene.render.resolution_x=620;scene.render.resolution_y=800;scene.render.resolution_percentage=100
scene.render.image_settings.file_format="PNG"
for area in bpy.context.screen.areas:
    if area.type=="VIEW_3D":
        view=area.spaces.active;view.shading.color_type="TEXTURE";view.region_3d.view_rotation=cam.rotation_euler.to_quaternion()
        view.region_3d.view_location=target;view.region_3d.view_distance=3.4;view.overlay.show_extras=False
scene.render.filepath="//dragon_spear_preview.png"
bpy.ops.wm.save_as_mainfile(filepath=str(source.with_suffix(".blend")))
bpy.ops.render.render(write_still=True)
scene.render.film_transparent=True;scene.render.resolution_x=scene.render.resolution_y=128
scene.render.filepath=str(runtime/"icon.png");bpy.ops.render.render(write_still=True)
shutil.copyfile(atlas,source.with_suffix(".png"))
image_meta["source"]="data:image/png;base64,"+base64.b64encode(png).decode("ascii")
source.write_text(json.dumps(model,ensure_ascii=False,separators=(",",":")),encoding="utf-8")

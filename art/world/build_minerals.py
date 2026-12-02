import math
import random
import struct
import zlib
from pathlib import Path

import bpy
from mathutils import Vector
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from block_materials import roughness, unwrap_host


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "art/world/blend/mining"
TILES = ROOT / "assets/textures/world/tiles"
MODELS = ROOT / "assets/models/blocks"
SPECIES = [
    ("copper", (203, 109, 63), "nugget"),
    ("iron", (163, 116, 88), "plate"),
    ("tin", (190, 187, 158), "prism"),
    ("silver", (195, 215, 225), "needle"),
    ("cobalt", (77, 113, 195), "cube"),
    ("sunstone", (255, 170, 60), "prism"),
    ("moonquartz", (97, 214, 217), "needle"),
    ("starveil", (177, 126, 245), "prism"),
    ("ember", (246, 104, 49), "nugget"),
    ("malachite", (63, 165, 110), "botryoidal"),
    ("pyrite", (210, 179, 89), "twinned_cube"),
    ("garnet", (175, 55, 72), "garnet"),
    ("verdantite", (104, 243, 116), "fan"),
    ("azurglass", (80, 185, 247), "blade"),
    ("duskrose", (246, 119, 173), "rosette"),
    ("coal", (49, 48, 54), "coal"),
]


def paint(slug, color, seed):
    file = TILES / f"mineral_{slug}.png"
    if file.exists():
        return
    rng = random.Random(seed)
    coarse = [[rng.uniform(-.12, .12) for _ in range(16)] for _ in range(16)]
    pixels = bytearray()
    for y in range(128):
        pixels.append(0)
        for x in range(128):
            vein = (x // 3 + y // 5 + (y // 16) * 2) % 23
            shine = (.20 if vein < 2 else -.08 if vein == 2 else 0)
            v = .89 + coarse[y // 8][x // 8] + shine
            pixels.extend(max(0, min(255, round(c * v + 24 * max(0, v - 1)))) for c in color)
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    file.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B",128,128,8,2,0,0,0)) +
                     chunk(b"IDAT", zlib.compress(pixels,9)) + chunk(b"IEND", b""))


def material(name, metal=0., glow=0., glass=False):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF")
    texture = mat.node_tree.nodes.new("ShaderNodeTexImage")
    texture.image = bpy.data.images.load(str(TILES / (name + ".png")), check_existing=True)
    texture.image.name = name
    texture.image.pack()
    texture.interpolation = "Closest"
    mat.node_tree.links.new(texture.outputs["Color"], shader.inputs["Base Color"])
    shader.inputs["Metallic"].default_value = metal
    shader.inputs["Roughness"].default_value = roughness(name)
    if glow:
        mat.node_tree.links.new(texture.outputs["Color"], shader.inputs["Emission Color"])
        shader.inputs["Emission Strength"].default_value = glow
    if glass:
        shader.inputs["Transmission Weight"].default_value = .56
        shader.inputs["IOR"].default_value = 1.48
    return mat


def shape(name, rings, mat, sides=6, angle=0, irregular=0, seed=0, close=True):
    rng = random.Random(seed)
    profile = [1 + rng.uniform(-irregular, irregular) for _ in range(sides)]
    verts = [(math.cos(a)*rx*profile[i], math.sin(a)*ry*profile[i], z)
             for z,rx,ry in rings for i in range(sides)
             for a in [angle + 2*math.pi*i/sides]]
    faces = [(r*sides+i,r*sides+(i+1)%sides,(r+1)*sides+(i+1)%sides,(r+1)*sides+i)
             for r in range(len(rings)-1) for i in range(sides)]
    if close:
        faces += [tuple(reversed(range(sides))),tuple(range(len(verts)-sides,len(verts)))]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    uv = mesh.uv_layers.new(name="Pixel UV")
    for poly in mesh.polygons:
        for i,loop in enumerate(poly.loop_indices):
            point = verts[mesh.loops[loop].vertex_index]
            if abs(poly.normal.z) > .8:
                radius = max(max(r[1:]) for r in rings)
                xy = (.5+.48*point[0]/radius,.5+.48*point[1]/radius)
            else:
                xy = [(0,0),(1,0),(1,1),(0,1)][i%4]
            uv.data[loop].uv = xy
    obj = bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(mat)
    return obj


def box(name, location, dimensions, mat):
    bpy.ops.mesh.primitive_cube_add(size=1,location=location)
    obj=bpy.context.object
    obj.name=name
    obj.dimensions=dimensions
    obj.data.materials.append(mat)
    return obj


def piece(style, size, mat, seed):
    s=size
    if style=="coal":
        return shape("Fractured coal",[(0,.93*s,.59*s),(.35*s,s,.74*s),(.65*s,.78*s,.68*s),(.92*s,.58*s,.33*s)],mat,6,.17,.31,seed)
    if style=="botryoidal":
        return shape("Rounded banded lobe",[(0,s*.85,s*.8),(s*.42,s,s*.93),(s*.78,s*.79,s*.73),(s*.99,s*.4,s*.38)],mat,9,.37,.09,seed)
    if style=="twinned_cube":
        return shape("Striated cubic face",[(0,s,s),(s*.94,s,s),(s,s*.91,s*.91)],mat,4,math.pi/4,.018,seed)
    if style=="garnet":
        return shape("Double terminated garnet",[(0,s*.42,s*.39),(.48*s,s,s*.93),(s*.86,.92*s,.88*s),(1.45*s,.37*s,.35*s)],mat,7,.24,.085,seed)
    if style in ("fan","blade","rosette"):
        height=s*{"fan":2.2,"blade":3.0,"rosette":1.6}[style]
        return shape("Crystal lamella",[(0,s*.42,s*.22),(height*.26,s,s*.31),(height*.77,s*.88,s*.25),(height,s*.18,s*.12)],mat,5,.06,.08,seed)
    if style in ("prism","needle"):
        h=s*(3.15 if style=="needle" else 2.25)
        return shape("Terminated crystal",[(0,s*.68,s*.65),(h*.19,s,s*.87),(h*.73,s*.86,s*.81),(h,s*.17,s*.1)],mat,5+seed%2,.24,.12,seed)
    sides=4 if style=="cube" else 5+seed%3
    height=s*(.60 if style=="plate" else 1.14)
    return shape("Mineral nodule",[(0,s*.68,s*.63),(height*.32,s,s*.84),(height*.78,s*.91,s*.80),(height,s*.63,s*.56)],mat,sides,.31,.17,seed)


def group(name, objects):
    collection=bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(collection)
    for obj in objects:
        for old in list(obj.users_collection):
            old.objects.unlink(obj)
        collection.objects.link(obj)
    return collection


def export_scene(stem, contents):
    for key,objects in contents.items():
        group(key,objects)
    arrange(list(contents))
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(SOURCE/(stem+".blend")),compress=True)


def arrange(keys):
    for key in keys:
        bpy.context.view_layer.layer_collection.children[key].hide_viewport=key!=keys[0]
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type=="VIEW_3D":
                area.spaces.active.region_3d.view_distance=2.7
                area.spaces.active.region_3d.view_location=(0,0,.42)
                area.spaces.active.shading.color_type="TEXTURE"
    bpy.context.scene["mining_layout"]=1


def export_groups(keys):
    if not bpy.context.scene.get("mining_layout"):
        arrange(keys)
        bpy.context.preferences.filepaths.save_version=0
        bpy.ops.wm.save_as_mainfile(filepath=bpy.data.filepath,compress=True)
    for key in keys:
        bpy.context.view_layer.layer_collection.children[key].hide_viewport=False
        objects=list(bpy.data.collections[key].objects)
        bpy.ops.object.select_all(action="DESELECT")
        for obj in objects:
            obj.select_set(True)
        bpy.context.view_layer.objects.active=objects[0]
        bpy.ops.export_scene.gltf(filepath=str(MODELS/(key+".glb")), export_format="GLB",
                                  use_selection=True, export_materials="EXPORT",export_yup=True)


def mineral(i,slug,color,style):
    stem="mineral_"+slug
    keys=[stem+s for s in ("_deposit","_raw","_chip")]
    if (SOURCE/(stem+".blend")).exists():
        bpy.ops.wm.open_mainfile(filepath=str(SOURCE/(stem+".blend")))
        export_groups(keys)
        return keys
    bpy.ops.wm.read_factory_settings(use_empty=True)
    paint(slug,color,i+809)
    stone=material("cliff" if i<4 else "slate")
    radiant=i in (5,6,7,8,12,13,14)
    ore=material(stem,.5 if not radiant else .12,1.25 if radiant else 0,i in (6,7,13))
    deposit=[box("Host rock",(0,0,.5),(1,1,1),stone)]
    unwrap_host(deposit[0].data)
    rng=random.Random(120+i)
    for side in [(1,0,0),(-1,0,0),(0,1,0),(0,-1,0),(0,0,1),(0,0,-1)]:
        n=Vector(side)
        rot=n.to_track_quat("Z","Y")
        count=(6,5,4,6,4,5,5,4,5,8,4,5,7,5,9,7)[i]
        turn=rng.uniform(0,math.tau)
        for j in range(count):
            a=j*2.38+turn+rng.uniform(-.23,.23)
            d=(j/count)**.62*.32
            if style=="rosette":
                a=turn+math.tau*j/count
                d=.08 if j<6 else .025
            elif style=="fan":
                a=turn+.36*(j-count/2)
                d=.10
            elif style=="botryoidal":
                d*=.75
            size=(.15 if j==0 else rng.uniform(.063,.128))
            obj=piece(style,size,ore,i*200+j)
            lean=rng.uniform(.52,1.1) if style in ("prism","needle","fan","blade") else rng.uniform(.16,.58)
            if style=="rosette":lean=1.65 if j<6 else .58
            direction=Vector((math.cos(a)*lean,math.sin(a)*lean,1))
            obj.rotation_euler=(rot @ direction.to_track_quat("Z","Y")).to_euler()
            obj.location=Vector((0,0,.5))+rot@Vector((d*math.cos(a),d*math.sin(a),.466))
            deposit.append(obj)
    raw=[]
    for j,(x,y,s) in enumerate([(-.1,-.07,.235),(.14,.06,.16),(-.17,.15,.13)]):
        obj=piece(style,s,ore,i+7*j)
        obj.location=(x,y,.13)
        obj.rotation_euler=(.2*j,-.23*j,.6*j)
        raw.append(obj)
    chip=shape("Fractured matrix",[(.09,.22,.16),(.18,.34,.23),(.34,.21,.18),(.38,.13,.1)],stone,5,.3,.19,i)
    fleck=piece(style,.105,ore,23+i)
    fleck.location=(.04,-.04,.34)
    export_scene(stem,dict(zip(keys,[deposit,raw,[chip,fleck]])))
    export_groups(keys)
    return keys


def tools():
    keys=["wood_bucket","bucket_water","wood_pickaxe","stone_pickaxe"]
    if (SOURCE/"field_tools.blend").exists():
        bpy.ops.wm.open_mainfile(filepath=str(SOURCE/"field_tools.blend"))
        export_groups(keys)
        return keys
    bpy.ops.wm.read_factory_settings(use_empty=True)
    plank,bark,rock,water=[material(n) for n in ("golden_planks","bark","cliff","river_water")]
    rings=[(.09,.226,.226),(.12,.246,.246),(.55,.310,.310),(.58,.305,.305),(.58,.265,.265),(.15,.206,.206)]
    bucket=[shape("Hollow staved pail",rings,plank,12,0,close=False),shape("Bottom",[(.1,.23,.23),(.15,.208,.208)],plank,12)]
    for h,r in [(.20,.262),(.49,.303)]:
        bucket.append(shape("Bound willow hoop",[(h,r,r),(h+.032,r+.006,r+.006)],bark,12,close=False))
    for j in range(10):
        a=j*math.pi/10; b=(j+1)*math.pi/10
        start=Vector((.293*math.cos(a),0,.53+.38*math.sin(a)))
        end=Vector((.293*math.cos(b),0,.53+.38*math.sin(b)))
        segment=shape("Bentwood handle",[(0,.023,.023),((end-start).length,.023,.023)],bark)
        segment.location=start
        segment.rotation_euler=(end-start).to_track_quat("Z","Y").to_euler()
        bucket.append(segment)
    surface=shape("Water level",[(0,.262,.262),(.008,.262,.262)],water,12)
    picks=[]
    for mat in (plank,rock):
        shaft=shape("Haft",[(.06,.044,.044),(.1,.057,.057),(.77,.048,.048)],bark,8)
        profile=[(-.35,.052,.016),(-.26,.074,.046),(-.15,.082,.071),
                 (-.055,.091,.089),(.055,.091,.089),(.18,.073,.061),
                 (.29,.045,.034),(.37,.009,.010)]
        head=shape("Forged profile" if mat==rock else "Carved head",profile,mat,6)
        for vertex in head.data.vertices:
            u,v,t=vertex.co
            vertex.co=(t,u,.735+v-1.24*t*t)
        head.data.update()
        binding=shape("Socket binding",[(.61,.060,.060),(.675,.063,.063)],plank,8)
        picks.append([shaft,head,binding])
    export_scene("field_tools",dict(zip(keys,[bucket,[surface],*picks])))
    export_groups(keys)
    return keys


def gathering_tools():
    kinds=["iron_pickaxe","wood_axe","stone_axe","iron_axe","wood_shovel","stone_shovel","iron_shovel"]
    if (SOURCE/"gathering_tools.blend").exists():
        bpy.ops.wm.open_mainfile(filepath=str(SOURCE/"gathering_tools.blend"))
        export_groups(kinds)
        return kinds
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bark,wood,stone,iron=[material(n) for n in ("bark","golden_planks","cliff","mineral_silver")]
    contents={}
    for key in kinds:
        tier,tool=key.split("_")
        mat={"wood":wood,"stone":stone,"iron":iron}[tier]
        shaft=shape("Haft",[(.04,.038,.044),(.085,.055,.058),(.67,.04,.05),(.78,.047,.052)],bark,8)
        socket=shape("Socket",[(.60,.059,.064),(.67,.062,.067)],wood,8)
        profile={
            "axe":[(-.11,.83),(.08,.84),(.30,.91),(.35,.80),(.32,.60),(.20,.53),(.11,.65),(-.10,.69)],
            "shovel":[(-.05,.62),(-.14,.66),(-.18,.87),(-.13,.94),(0,1.02),(.14,.94),(.18,.87),(.14,.66),(.05,.62)],
            "pickaxe":[(-.35,.60),(-.26,.75),(-.07,.83),(.10,.82),(.29,.72),(.37,.59),(.20,.69),(.02,.73),(-.15,.71)]}[tool]
        thickness=.047 if tool=="shovel" else .077
        verts=[(x,side*thickness,z) for side in (-1,1) for x,z in profile]
        count=len(profile)
        faces=[tuple(range(count)),tuple(reversed(range(count,2*count)))]
        faces += [(i,count+i,count+(i+1)%count,(i+1)%count) for i in range(count)]
        mesh=bpy.data.meshes.new(tool+" head");mesh.from_pydata(verts,[],faces);mesh.update()
        import bmesh
        bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.recalc_face_normals(bm,faces=bm.faces[:]);bm.to_mesh(mesh);bm.free()
        uv=mesh.uv_layers.new(name="Pixel UV")
        for poly in mesh.polygons:
            for idx in poly.loop_indices:
                x,y,z=mesh.vertices[mesh.loops[idx].vertex_index].co
                uv.data[idx].uv=(.5+x if abs(poly.normal.y)>.5 else .5+3*y,(z-.48)*1.7)
        blade=bpy.data.objects.new(tier+" "+tool+" head",mesh)
        bpy.context.collection.objects.link(blade);mesh.materials.append(mat)
        contents[key]=[shaft,socket,blade]
    export_scene("gathering_tools",contents)
    export_groups(kinds)
    return kinds


if __name__=="__main__":
    SOURCE.mkdir(parents=True,exist_ok=True)
    bpy.context.preferences.filepaths.save_version=0
    manifest=[]
    for i,(slug,color,style) in enumerate(SPECIES):
        manifest.extend(mineral(i,slug,color,style))
    manifest.extend(tools())
    manifest.extend(gathering_tools())
    (MODELS/"mining.txt").write_text("\n".join(manifest)+"\n",encoding="utf-8")

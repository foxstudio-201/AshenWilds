"""Blender --background --python build_kiln.py -- <Blockbench source directory>."""
import json
import math
import shutil
import struct
import sys
import zlib
from pathlib import Path

import bpy
from mathutils import Euler, Matrix, Vector

source = Path(sys.argv[sys.argv.index("--") + 1])
game = Path(__file__).resolve().parents[2] / "assets/models/items/workshop"
model = json.loads((source / "Earthenware_kiln.bbmodel").read_text(encoding="utf8"))
elements = model["elements"]
indices = {e["uuid"]: i for i, e in enumerate(elements)}
groups = {g["uuid"]: g for g in model["groups"]}
bpy.ops.wm.read_factory_settings(use_empty=True)


def field(x, y, size):
    """Low frequency variation in the clay, continuous across texel boundaries."""
    a,b=math.floor(x/size),math.floor(y/size)
    u,v=(x/size-a),(y/size-b)
    u,v=u*u*(3-2*u),v*v*(3-2*v)
    def sample(i,j):
        n=(i*125921 ^ j*44719 ^ 7933)*3266489917
        return ((n^(n>>13))%997)/498.-1
    return ((1-u)*sample(a,b)+u*sample(a+1,b))*(1-v)+((1-u)*sample(a,b+1)+u*sample(a+1,b+1))*v


def strokes():
    # Plaster shrinkage follows a handful of branching fissures, with loose
    # straw embedded in the mud. No repeating tile or horizontal mortar seam.
    import random
    rng=random.Random(233)
    marks={}
    for _ in range(24):
        x,y=rng.randrange(128),rng.randrange(128)
        drift=rng.choice((-1,1))
        for k in range(rng.randint(5,14)):
            marks[x,y]=-21+(k%4)
            if rng.random()<.46:marks[x+1,y]=7
            if k==4 and rng.random()<.65:
                for j in range(1,4):marks[x-drift*j,y+j//2]=-12+j
            y+=1
            if rng.random()<.5:x+=drift
    for _ in range(106):
        x,y=rng.randrange(128),rng.randrange(128)
        for j in range(rng.randrange(2,5)):
            marks[x+j,y+j//3]=10 if j else 16
    return marks


earth_marks=strokes()
def pigment(x, y):
    grit=((x*971 ^ y*313 ^ (x//3)*191)%9)-4
    large=field(x,y,13)
    clod=field(x,y,4)
    # Flattened overlapping hand smears plus a few exposed flecks of straw.
    smear=field(x*.58+3*large,y*1.9,5)
    relief=3*round((10*large+6*clod+4*smear)/3)+grit*.7
    base=(122,94,69)
    tone=relief+earth_marks.get((x,y),0)
    if y<64:
        if x<64:
            soot=0
            for center,lip,span in ((32,10,16),(32,36,19)):
                # The two mouths interrupt the wall. Soot trails taper above each lip.
                rise=lip-y
                d=max(0,abs(x-center)-span)
                if -3<=rise<15:
                    soot=max(soot,math.exp(-max(0,rise)/(5+3*large)-d*.35))
            tone-=34*soot
    elif y<80:
        # Dedicated iron trim sheet used only for the shovel blade.
        base=(73,71,65);tone=6*large+3*smear+grit
    elif y<96 and x<64:
        base=(56,43,36);tone=relief*.64
    elif y<112 and x<64:
        base=(111,76,48);tone=4*math.sin(y*1.3+large*2)+clod*5
    elif y<112:
        # Ash at the flue edge, fading into the earth of the rim.
        distance=max(abs(x-96),abs(y-96)*2)
        tone-=30*math.exp(-max(0,distance-12)/6)
    elif y>=112:
        base=(118,89,65);tone+=5*large
    return tuple(max(0,min(255,round(c+tone*k))) for c,k in zip(base,(1,.85,.68)))


def png(path, fn):
    def chunk(kind,data):
        return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data))
    rows=b"".join(bytes([0])+b"".join(bytes(fn(x,y)) for x in range(128)) for y in range(128))
    path.write_bytes(bytes.fromhex("89504e470d0a1a0a")+chunk(b"IHDR",struct.pack(">IIBBBBB",128,128,8,2,0,0,0))
                     +chunk(b"IDAT",zlib.compress(rows,9))+chunk(b"IEND",b""))


def material(slug, fn):
    path=game/(slug+".png")
    png(path,fn)
    image=bpy.data.images.load(str(path));image.pack()
    mat=bpy.data.materials.new(slug);mat.use_nodes=True
    node=mat.node_tree.nodes.new("ShaderNodeTexImage");node.image=image;node.interpolation="Closest"
    shader=mat.node_tree.nodes.get("Principled BSDF");shader.inputs["Roughness"].default_value=.94
    mat.node_tree.links.new(node.outputs["Color"],shader.inputs["Base Color"])
    return mat


def transform(e):
    origin=Vector(e.get("origin",(0,0,0)))
    angles=Euler(tuple(math.radians(v) for v in e.get("rotation",(0,0,0))))
    return Matrix.Translation(origin) @ angles.to_matrix().to_4x4() @ Matrix.Translation(-origin)


faces={"north":(3,2,1,0),"south":(6,7,4,5),"west":(7,3,0,4),
       "east":(2,6,5,1),"up":(7,6,2,3),"down":(0,1,5,4)}


def write_mesh(slug, objects):
    records=[]
    for obj in objects:
        mesh=obj.data;mesh.calc_loop_triangles()
        for tri in mesh.loop_triangles:
            for idx in tri.loops:
                x,y,z=mesh.vertices[mesh.loops[idx].vertex_index].co
                nx,ny,nz=tri.normal; u,v=mesh.uv_layers.active.data[idx].uv
                records.append(struct.pack("<8f",x,z,-y,nx,nz,-ny,u,1-v))
    (game/(slug+".mesh")).write_bytes(struct.pack("<I",len(records))+b"".join(records))


def box(i,name,lo,hi,matrix,mat,collection,steel=None):
    x,y,z=lo;X,Y,Z=hi
    corners=[(x,y,z),(X,y,z),(X,Y,z),(x,Y,z),(x,y,Z),(X,y,Z),(X,Y,Z),(x,Y,Z)]
    verts=[];polys=[];uv=[]
    def quad(points,rect,reverse=False):
        a,b,A,B=rect
        coords=[(a,b),(A,b),(A,B),(a,B)]
        if reverse:points,coords=list(reversed(points)),list(reversed(coords))
        polys.append(tuple(range(len(verts),len(verts)+4)))
        for p,(u,v) in zip(points,coords):
            px,py,pz=matrix@Vector(p);verts.append((px/16,-pz/16,py/16));uv.append((u/128,1-v/128))
    for side,ids in faces.items():
        if steel is not None:
            # Sample the panel atlas at the same texel density on narrow edges and long rails.
            span=(X-x,Y-y) if side in ("north","south") else (Z-z,Y-y) if side in ("east","west") else (X-x,Z-z)
            if callable(steel):
                rect=steel(side,lo,hi)
            else:
                a,b=steel
                rect=(a,b,a+min(79,span[0]*4.4),b+min(78,span[1]*4.4))
            if i in (-2,-3) and side=="north":continue
            if i==-4 and side!="north":continue
            quad([corners[j] for j in ids],rect,i==-2)
            continue
        rect=(1,1,63,63) if side=="north" else (65,1,127,63)
        if i in (1,2):rect=(1,113,55,126) if side not in ("up","down") else (64,12,127,63)
        if i in (3,6):rect=(67,15,125,53)
        if i==4:rect=(1,65,49,78)
        if i in (7,8):rect=(1,81,43,95)
        if i==5 or i>=9:rect=(1,97,45,111)
        if i in (7,8) and side=="north":continue
        if i==0 and side=="north":
            xs=[x,-5,-4,4,5,X];ys=[y,2,7,9.4,13.7,Y]
            for a,A in zip(xs,xs[1:]):
                for b,B in zip(ys,ys[1:]):
                    if (-5<=a and A<=5 and b==2) or (-4<=a and A<=4 and b==9.4):continue
                    quad([(a,B,z),(A,B,z),(A,b,z),(a,b,z)],
                         (1+(a-x)*62/(X-x),1+(Y-B)*62/(Y-y),1+(A-x)*62/(X-x),1+(Y-b)*62/(Y-y)))
            continue
        if i==2 and side=="up":
            # Open flue with four inward-facing walls and an ash-dark floor.
            for a,A in ((x,-3.5),(-3.5,3.5),(3.5,X)):
                for b,B in ((z,-3.5),(-3.5,3.5),(3.5,Z)):
                    if a==-3.5 and b==-3.5:continue
                    quad([(a,Y,B),(A,Y,B),(A,Y,b),(a,Y,b)],(96+a*4,96-B*2,96+A*4,96-b*2))
            rim=[(-3.5,-3.5),(3.5,-3.5),(3.5,3.5),(-3.5,3.5)]
            for j,(a,b) in enumerate(rim):
                A,B=rim[(j+1)%4]
                quad([(a,Y,b),(a,y,b),(A,y,B),(A,Y,B)],(4,81,42,95))
            quad([(-3.5,y,3.5),(3.5,y,3.5),(3.5,y,-3.5),(-3.5,y,-3.5)],(1,81,40,94))
            continue
        quad([corners[j] for j in ids],rect,i in (7,8))
    mesh=bpy.data.meshes.new(name);mesh.from_pydata(verts,[],polys);mesh.update()
    layer=mesh.uv_layers.new(name="Kiln atlas")
    for idx,coords in enumerate(uv):layer.data[idx].uv=coords
    mesh.materials.append(mat)
    obj=bpy.data.objects.new(name,mesh);collection.objects.link(obj)
    return obj


def size_to_two(parts):
    heights=[v.co.z for obj in parts for v in obj.data.vertices]
    low,high=min(heights),max(heights)
    for obj in parts:
        for v in obj.data.vertices:v.co.z=(v.co.z-low)*2/(high-low)
        obj.data.update()
    print("MODEL Y TRANSFORM",low*16,32/((high-low)*16),flush=True)
    return low,2/(high-low)


kiln=material("earthenware_kiln",pigment)
objects=[]
logs=[]
def build(nodes,parent,collection):
    for node in nodes:
        if isinstance(node,dict):
            g=groups[node["uuid"]]; child=bpy.data.collections.new(g["name"]);collection.children.link(child)
            build(node["children"],parent@transform(g),child)
        else:
            i=indices[node]; e=elements[i]
            objects.append(box(i,e["name"],e["from"],e["to"],parent@transform(e),kiln,collection))
            if i>=9:logs.append(objects[-1])
scene=bpy.context.scene
build(model["outliner"],Matrix.Identity(4),scene.collection)
size_to_two(objects)
write_mesh("earthenware_kiln",[o for o in objects if o not in logs])
write_mesh("kiln_logs",logs)
for obj in logs:
    obj.hide_render=True
    obj.hide_set(True)
shutil.copyfile(game/"earthenware_kiln.png",source/"Earthenware_kiln_128.png")
stock=bpy.data.collections.new("Furnace stock")
for slug,base in (("copper_ingot",(192,109,72)),("iron_ingot",(148,159,167))):
    def metal(x,y):
        light=(x//11+y//4)%4*4+((x*7^y*19)%5)-8
        return tuple(v+light for v in base)
    obj=box(3,slug,(-5,0,-2.6),(5,3.4,2.6),Matrix.Identity(4),material(slug,metal),scene.collection)
    for vert in obj.data.vertices:
        if slug=="iron_ingot" and vert.co.z>.1:
            vert.co.x=vert.co.x*.78+.016
            vert.co.y*=.70
    obj.data.update()
    write_mesh(slug,[obj])
    if slug=="iron_ingot":
        scene.collection.objects.unlink(obj);stock.objects.link(obj)
    else:bpy.data.objects.remove(obj,do_unlink=True)


def aim(obj,point):
    obj.rotation_euler=(Vector(point)-obj.location).to_track_quat("-Z","Y").to_euler()
scene.render.engine="CYCLES";scene.cycles.samples=28;scene.cycles.use_denoising=True
scene.world=bpy.data.worlds.new("Foundry");scene.world.color=(.19,.21,.24)
for pos,energy,color,size in [((-2,4,4),290,(1,.82,.65),3),((3,2,3),180,(.71,.82,1),2.5),((1,-3,4),330,(1,.70,.44),2)]:
    lamp=bpy.data.lights.new("Softbox","AREA");lamp.energy=energy;lamp.size=size;lamp.color=color
    obj=bpy.data.objects.new("Softbox",lamp);scene.collection.objects.link(obj);obj.location=pos;aim(obj,(0,0,.72))
cam=bpy.data.objects.new("Kiln preview",bpy.data.cameras.new("Preview"));scene.collection.objects.link(cam)
cam.location=(2,5,2.35);aim(cam,(.04,0,.97));cam.data.type="ORTHO";cam.data.ortho_scale=2.60;scene.camera=cam
scene.render.resolution_x=800;scene.render.resolution_y=800;scene.render.resolution_percentage=100
scene.render.filepath="//Earthenware_kiln_preview.png"
for area in bpy.context.screen.areas:
    if area.type=="VIEW_3D":
        area.spaces.active.shading.color_type="TEXTURE";area.spaces.active.region_3d.view_perspective="CAMERA"
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(source/"Earthenware_kiln.blend"))
bpy.ops.render.render(write_still=True)


# The steel cabinet, lining, shelf, door and hinge locations come from the artist's model.
for obj in objects:bpy.data.objects.remove(obj,do_unlink=True)
for child in list(scene.collection.children):bpy.data.collections.remove(child)
model=json.loads((source/"Steel_Furnace.bbmodel").read_text(encoding="utf8"))
elements=model["elements"]
by_id={e["uuid"]:e for e in elements}
groups={g["uuid"]:g for g in model["groups"]}
def gunmetal(x,y):
    base=(72,85,96)
    if y>=88:base=(47,53,59)
    if x>=93:base=(107,116,120)
    patina=field(x,y,19)
    brush=field(x*.36,y*2,3)*3.7
    t=6*patina+2.6*field(x,y,4)+brush+((x*37^y*23)%5-2)
    u,v=x%56,y%48
    if u==0 or v==0:t-=20
    elif u==1 or v==1:t+=10
    for dx,dy in ((4,4),(51,4),(4,43),(51,43)):
        d=(u-dx)**2+(v-dy)**2
        if d<=5:t+=(-22 if d>=4 else 20 if v<=dy else 2)
    return tuple(max(0,min(255,round(c+t))) for c in base)
sys.path.insert(0,str(Path(__file__).resolve().parent))
from forge_surfaces import rusty_iron,stone_surface,metric_uv
steelmat=material("steel_furnace",rusty_iron)
bs=steelmat.node_tree.nodes.get("Principled BSDF")
bs.inputs["Metallic"].default_value=.54
bs.inputs["Roughness"].default_value=.56
glass=bpy.data.materials.new("Kính chịu nhiệt • màu khói");glass.use_nodes=True
bs=glass.node_tree.nodes.get("Principled BSDF")
bs.inputs["Base Color"].default_value=(.17,.30,.39,1)
bs.inputs["Transmission Weight"].default_value=.78
bs.inputs["Alpha"].default_value=.50
bs.inputs["Roughness"].default_value=.16
solid=[];moving=[];panes=[]
def cabinet(nodes,parent,collection,in_door=False):
    for node in nodes:
        if isinstance(node,dict):
            g=groups[node["uuid"]];child=bpy.data.collections.new(g["name"]);collection.children.link(child)
            cabinet(node["children"],parent@transform(g),child,in_door or g["name"]=="Cửa")
            continue
        e=by_id[node];idx=elements.index(e);matrix=parent@transform(e)
        lo,hi=e["from"],e["to"];x,y,z=lo;X,Y,Z=hi
        def part(a,b,kind=0,material=steelmat,label=None):
            obj=box(kind,label or collection.name,a,b,matrix,material,collection,(2,2))
            (panes if idx==15 else moving if in_door else solid).append(obj)
        if idx==0:
            part(lo,hi,-3)
            for left,right,bottom,top in ((x,-7,y,Y),(7,X,y,Y),(-7,7,y,1),(-7,7,15,Y)):
                part((left,bottom,z),(right,top,z),-4,label="Door jamb")
        elif idx==2:part(lo,hi,-2)
        elif idx==4:
            for left,right,bottom,top in ((x,-5,y,Y),(5,X,y,Y),(-5,5,y,2.5),(-5,5,6.5,Y)):
                part((left,bottom,z),(right,top,Z),label="Cửa • khung thép")
        elif idx in (10,11):
            t=.48
            for left,right,near,far in ((x,x+t,z,Z),(X-t,X,z,Z),(x+t,X-t,z,z+t),(x+t,X-t,Z-t,Z)):
                part((left,y,near),(right,Y,far),label="Ống khói")
        elif idx==15:part(lo,hi,material=glass,label="Kính cửa")
        else:part(lo,hi)
cabinet(model["outliner"],Matrix.Identity(4),scene.collection)
low,scale=size_to_two(solid+moving+panes)
metric_uv(solid+moving+panes)
write_mesh("steel_furnace",solid)
write_mesh("steel_furnace_door",moving)
write_mesh("steel_furnace_glass",panes)
shutil.copyfile(game/"steel_furnace.png",source/"Steel_Furnace_128.png")
hinge=next(g["origin"] for g in groups.values() if g["name"]=="Cửa")
pivot=bpy.data.objects.new("Cửa • trục bản lề",None);scene.collection.objects.link(pivot)
pivot.location=(hinge[0]/16,-hinge[2]/16,(hinge[1]/16-low)*scale)
bpy.context.view_layer.update()
for obj in moving+panes:
    obj.parent=pivot;obj.matrix_parent_inverse=pivot.matrix_world.inverted()
for frame,angle in ((1,0),(17,-104),(37,-104),(53,0)):
    pivot.rotation_euler.z=math.radians(angle);pivot.keyframe_insert(data_path="rotation_euler",frame=frame)
scene.frame_end=53;scene.frame_set(1)
cam.location=(-2.7,5,2.6);aim(cam,(0,0,.96))
scene.render.filepath="//Steel_Furnace_preview.png"
bpy.ops.wm.save_as_mainfile(filepath=str(source/"Steel_Furnace.blend"))
bpy.ops.render.render(write_still=True)
scene.frame_set(17);scene.render.filepath="//Steel_Furnace_open_preview.png";bpy.ops.render.render(write_still=True)
scene.frame_set(1);cam.location=(3.65,4.8,2.55);aim(cam,(0,0,.96))
scene.render.filepath="//Steel_Furnace_side_preview.png";bpy.ops.render.render(write_still=True)

def cobbles(x,y):
    # Staggered stones with irregular widths, a chipped rim and recessed mortar.
    row=y//25
    u=(x+(row%2)*17+int(field(x,y,6)*2))%36
    v=(y+int(field(x,y,9)*2))%25
    edge=min(u,35-u,v,24-v)
    light=field(x,y,6)*8+field(x,y,19)*9+(x*3^y*7)%5
    if edge<2:light-=35
    elif edge<4:light+=8 if u<18 and v<13 else -6
    return tuple(round(c+light) for c in (100,104,103))
for slug in ("steel_plate","iron_plate","smithing_hammer","cobblestone"):
    def item_color(x,y):
        if slug=="steel_plate" and x>=64 and y>=70:
            # A reusable tracing laid on blue linen; the hammer and anvil are chalk marks.
            u,v=x-64,y-72
            paper=(48,84,103)
            if u in (2,40) or v in (2,30):paper=(157,178,173)
            if 7<u<34 and v in (12,13) or 16<u<24 and 14<=v<20 or 12<u<29 and v in (21,22):paper=(221,216,186)
            return tuple(round(c+field(x,y,5)*5) for c in paper)
        if slug=="cobblestone":return cobbles(x,y)
        if slug=="smithing_hammer" and y>=88:
            v=field(x*2,y*.35,3)*10
            return tuple(round(c+v) for c in (99,67,45))
        value=gunmetal(x,y)
        return tuple(min(255,c+32) for c in value) if slug=="iron_plate" else value
    mat=material(slug,item_color);parts=[]
    def piece(lo,hi,uv):
        parts.append(box(0,slug,lo,hi,Matrix.Identity(4),mat,scene.collection,uv))
    if slug in ("iron_plate","steel_plate"):piece((-5.7,0,-4.5),(5.7,1.1,4.5),(5,6))
    elif slug=="smithing_hammer":
        piece((-.8,0,-.82),(.8,11,.82),(3,89))
        piece((-3,9,-1.8),(3.9,12.3,1.8),(4,3))
    else:piece((-8,0,-8),(8,16,8),(0,0))
    write_mesh(slug,parts)
    if slug=="steel_plate":
        plan=box(0,"Forge blueprint",(-5,0,-3.8),(5,.35,3.8),Matrix.Identity(4),mat,scene.collection,(64,72))
        write_mesh("forge_blueprint",[plan]);bpy.data.objects.remove(plan,do_unlink=True)
    for obj in parts:
        scene.collection.objects.unlink(obj);stock.objects.link(obj)
        obj.location.x={"steel_plate":.9,"iron_plate":1.8,"smithing_hammer":2.65,"cobblestone":3.7}[slug]
stock_scene=bpy.data.scenes.new("Vật liệu lò nung")
stock_scene.collection.children.link(stock)
bpy.data.libraries.write(str(source/"Furnace_materials.blend"),{stock_scene},fake_user=True,compress=True)

# Stone forging anvil, centered on the two occupied cells at its original scale.
for obj in solid+moving+panes+[pivot]:bpy.data.objects.remove(obj,do_unlink=True)
model=json.loads((source/"Stone_forging_anvil.bbmodel").read_text(encoding="utf8"))
indices={e["uuid"]:i for i,e in enumerate(model["elements"])}
groups={g["uuid"]:g for g in model["groups"]}
stone=material("stone_forging_anvil",stone_surface());anvil=[]
def build_anvil(nodes,parent):
    for node in nodes:
        if isinstance(node,dict):
            build_anvil(node["children"],parent@transform(groups[node["uuid"]]))
        else:
            i=indices[node];e=model["elements"][i]
            anvil.append(box(0,"Stone • "+str(i),e["from"],e["to"],parent@transform(e),stone,scene.collection,(2,2)))
build_anvil(model["outliner"],Matrix.Translation((-10,0,0)))
metric_uv(anvil);write_mesh("stone_forging_anvil",anvil)
shutil.copyfile(game/"stone_forging_anvil.png",source/"Stone_forging_anvil_128.png")
cam.location=(2.8,4.6,2.6);aim(cam,(0,0,.56));cam.data.ortho_scale=2.65
scene.render.filepath="//Stone_forging_anvil_preview.png"
bpy.ops.wm.save_as_mainfile(filepath=str(source/"Stone_forging_anvil.blend"));bpy.ops.render.render(write_still=True)

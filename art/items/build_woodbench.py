"""Run in Blender with -- <folder containing WoodBench.bbmodel>."""
import base64
import bpy
import json
import math
import shutil
import struct
import sys
import zlib
from pathlib import Path
from mathutils import Euler, Matrix, Vector

source = Path(sys.argv[sys.argv.index("--") + 1])
game = Path(__file__).resolve().parents[2] / "assets/models/items/workshop"
game.mkdir(parents=True, exist_ok=True)
model = json.loads((source / "WoodBench.bbmodel").read_text(encoding="utf8"))
elements = {e["uuid"]: e for e in model["elements"]}
groups = {g["uuid"]: g for g in model["groups"]}
faces = {"north": (3,2,1,0), "south": (6,7,4,5), "west": (7,3,0,4),
         "east": (2,6,5,1), "up": (7,6,2,3), "down": (0,1,5,4)}
palette = {
    "oak": ["492b25","654032","855337","a26b43","c39359","d6ac74"],
    "bronze": ["43322d","715039","a37942","cea257","e8ce84","ffdf98"],
    "cloth": ["13333d","18515a","23656b","378187","5ca092","87b9a0"],
    "steel": ["34414a","515e69","718593","92a6ac","afc2bd","d7ddd0"],
    "glass": ["143c41","206066","278a81","4cb8a2","82d9b8","c8f3d4"],
    "fiber": ["45432e","66603a","897642","ab9559","cdb675","e5d398"],
    "grass": ["293e30","415b36","5b703b","79904b","9dad5d","bdc77c"],
    "rock": ["323746","464b56","5c6370","787f88","979c9c","b2b5aa"],
}

def ink(kind, level):
    return bytes.fromhex(palette[kind][max(0, min(5, int(level)))])

def png(path, pixels):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag+data))
    rows = b"".join(b"\0" + b"".join(row) for row in pixels)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB",128,128,8,2,0,0,0))
                     + chunk(b"IDAT",zlib.compress(rows,9)) + chunk(b"IEND",b""))

def pigment(kind, x, y, width, height, face):
    h = (x*7103 ^ y*9973 ^ (x//4)*787) % 17
    if kind == "grid":
        if min(x,y,width-1-x,height-1-y)<2: return ink("bronze",3 + ((x+y)%5==0))
        a,b=x-2,y-2
        if a%6==0 or b%6==0: return ink("bronze",2)
        return ink("cloth",1+(a//6+b//6)%2+(a%6==1 and b%6==1))
    if kind == "cloth":
        if y in (1,height-2) or x in (1,width-2): return ink("bronze",3)
        if y in (3,height-4) and (x//2)%2==0: return ink("bronze",4)
        return ink(kind, 1+(x//3+y//3)%2+int(h==0))
    if kind in ("oak","peeled"):
        # Grain follows the long axis of the board. End grain uses square rings.
        a,b=(x,y) if width>=height else (y,x)
        band=b//4
        level=2+(band%3==1)+(h==0)-(b%5==0)-(b%5==1 and (a//5+band)%3==0)
        if kind=="peeled":level+=1
        if width>=8 and height>=8 and x in (1,width-2) and y in (1,height-2):return ink("bronze",3)
        return ink("oak",level)
    if kind=="fiber": return ink(kind,1+(x+y)%5)
    if kind=="grass": return ink(kind,2+((x+y//4)%3)-(h==0))
    if kind=="rock":return ink(kind,2+(face=="up")+(h==0)-int((x//4+y//3)%5==0))
    if kind=="steel":return ink(kind,2+(face=="up")+(y==0)+(x%3==0 and y==height-1))
    return ink(kind,2+int(x==0 or y==0)+int((x+y)%5==0)-int(y==height-1))

def paint(rect, kind, face):
    u,v,U,V=rect
    x0,y0=math.floor(min(u,U)),math.floor(min(v,V))
    x1,y1=math.ceil(max(u,U)),math.ceil(max(v,V))
    for y in range(y0,y1):
        for x in range(x0,x1):
            if 0<=x<128 and 0<=y<128: pixels[y][x]=pigment(kind,x-x0,y-y0,x1-x0,y1-y0,face)

def rotated(e):
    pivot=Vector(e.get("origin",(0,0,0)))
    turn=Euler(tuple(math.radians(v) for v in e.get("rotation",(0,0,0)))).to_matrix().to_4x4()
    return Matrix.Translation(pivot) @ turn @ Matrix.Translation(-pivot)

def start():
    global pixels, objects
    bpy.ops.wm.read_factory_settings(use_empty=True)
    pixels=[[ink("oak",1)]*128 for _ in range(128)]
    objects=[]

def box(name, lo, hi, transform, surface, scale,paint_faces=True):
    x,y,z=lo; X,Y,Z=hi
    corners=[(x,y,z),(X,y,z),(X,Y,z),(x,Y,z),(x,y,Z),(X,y,Z),(X,Y,Z),(x,Y,Z)]
    points=[]
    for p in corners:
        a,b,c=transform @ Vector(p)
        points.append((a*scale,-c*scale,b*scale))
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(points,[],list(faces.values()))
    mesh.update(); uv=mesh.uv_layers.new(name="Pixel UV")
    for poly,(face,(rect,kind)) in zip(mesh.polygons,surface.items()):
        u,v,U,V=rect
        coords=[(u,v),(U,v),(U,V),(u,V)]
        if kind=="vertical_oak":coords=coords[1:]+coords[:1]
        for idx,(s,t) in zip(poly.loop_indices,coords):
            uv.data[idx].uv=(s/128,1-t/128)
        if paint_faces:paint(rect,kind,face)
    obj=bpy.data.objects.new(name,mesh);bpy.context.scene.collection.objects.link(obj);objects.append(obj)
    return obj

def finish(slug, target):
    path=game/(slug+".png");png(path,pixels)
    im=bpy.data.images.load(str(path));im.pack()
    mat=bpy.data.materials.new(slug);mat.use_nodes=True
    tex=mat.node_tree.nodes.new("ShaderNodeTexImage");tex.image=im;tex.interpolation="Closest"
    bsdf=mat.node_tree.nodes.get("Principled BSDF");bsdf.inputs["Roughness"].default_value=.87
    mat.node_tree.links.new(tex.outputs["Color"],bsdf.inputs["Base Color"])
    records=[]
    for obj in objects:
        mesh=obj.data;mesh.materials.append(mat);mesh.calc_loop_triangles()
        for tri in mesh.loop_triangles:
            for idx in tri.loops:
                x,y,z=mesh.vertices[mesh.loops[idx].vertex_index].co
                nx,ny,nz=tri.normal;u,v=mesh.uv_layers.active.data[idx].uv
                records.append(struct.pack("<8f",x,z,-y,nx,nz,-ny,u,1-v))
    (game/(slug+".mesh")).write_bytes(struct.pack("<I",len(records))+b"".join(records))
    for area in bpy.context.screen.areas:
        if area.type=="VIEW_3D":
            area.spaces.active.shading.color_type="TEXTURE"
            area.spaces.active.region_3d.view_distance=3
            area.spaces.active.region_3d.view_location=(0,0,.65 if slug=="woodbench" else .4)
    bpy.context.preferences.filepaths.save_version=0
    if slug!="woodbench":bpy.ops.wm.save_as_mainfile(filepath=str(target))

start()
# One 128px trim sheet. Boards share full-density walnut and long-grain oak.
# Painted metal, glass, leather, brocade and engraving have their own islands.
def grain(x,y):
    band=y//11
    bend=1.15*math.sin(x*.062+band*2.3)+.7*math.sin(x*.145+y*.092)
    knotfield=0
    for cx,cy in ((25,16),(91,49),(63,59),(112,27)):
        r=math.hypot((x-cx)*.38,y-cy)
        knotfield+=math.exp(-r*r/48)*2.9*math.sin((x-cx)*.14)
        if r<1.18:return (75,43,31)
    fiber=y+bend+knotfield
    light=3*math.sin(fiber*.81)+4*math.sin(fiber*1.58+.65*math.sin(x*.13))
    score=abs((fiber+band*2)%6.4-2.8)
    if score<.42:light-=12
    if .5<score<.95:light+=7
    if y%11==0:light-=26
    if y%11==1:light+=9
    light+=(band*13%17)-7+((x*79^y*113)%7)-3
    return tuple(max(0,min(255,round(c+light*s))) for c,s in zip((145,88,53),(1,.83,.58)))

def weave(x,y):
    # Woven border with a lozenge repeat, small stitches and a central star.
    w,h=72,40; edge=min(x,w-1-x,y,h-1-y)
    gold=(194,147,75);glint=(229,190,114)
    if edge in (1,3):return gold if (x+y)%4 else glint
    dx,dy=abs(x-35),abs(y-19)
    if (dx+dy in (10,13) or (dx==0 and dy<=7) or (dy==0 and dx<=7)
            or (dx==dy and dx<=3) or (dx+dy in (2,3) and dx<=2)):return glint if dy<3 else gold
    if (y in (6,33) and x%8 in (1,2,6)) or (y in (7,32) and x%8 in (0,3,5,7)):return gold
    if edge>7 and ((x+3)%14==0 and y%10 in (4,5,6) or (x+3)%14 in (1,13) and y%10==5):return (67,127,119)
    n=((x%2)*2+(y%2)*3+((x*17^y*23)%5))
    return (20+n,72+n,77+n)

for y in range(128):
    for x in range(128):
        if y<77:color=grain(x,y)
        elif x<72 and y<117:color=weave(x,y-77)
        elif 77<=x<123 and 77<=y<123:
            a,b=x-77,y-77
            if min(a,b,45-a,45-b)<2:color=(186,143,77) if (a+b)%4 else (230,197,130)
            elif (a-2)%7==0 or (b-2)%7==0:color=(181,161,107)
            else:
                n=((a+b)%3)+4*(((a-2)//7+(b-2)//7)%2)
                color=(31+n,75+n,78+n)
        elif y>=117 and x<76:
            if x<24:
                a,b=x,y-117
                level=(3 if b<2 else 2)+(a//4+b)%2
                color=tuple(ink("steel",level))
                if b>=8 and a%4<=b-8:color=(46,51,57)
                if b==7 and a%4==1:color=(215,222,210)
            elif x<38:
                a,b=x-24,y-117
                color=tuple(ink("glass",1+int(a<4)+int(b>5)+int(a in (2,3) and 2<=b<=7)))
            elif x<52:
                a,b=x-38,y-117
                ring=max(abs(a-6),abs(b-5))
                color=tuple(ink("bronze",4 if ring in (3,5) or a+b in (10,11) else 2))
            else:
                a,b=x-52,y-117
                color=tuple(ink("bronze",2+int(b in (1,8))+int((a+b)%7==0)))
        else:color=(83,52,39)
        pixels[y][x]=bytes(color)

def bench_uv(e,parent,face,kind):
    dims=[abs(b-a) for a,b in zip(e["from"],e["to"])]
    a,b=(dims[0],dims[2]) if face in ("up","down") else (dims[2],dims[1]) if face in ("west","east") else (dims[0],dims[1])
    if e["name"]=="Ô_6x6" and face=="up":return [77,77,123,123],kind
    if kind=="cloth":return [0,77,72,117] if face in ("north","south","up","down") else [0,77,56,117],kind
    if kind=="steel":return [0,117,24,128],kind
    if kind=="glass":return [24,117,38,128],kind
    if parent=="dong_xu":return [38,117,52,128],kind
    if kind=="bronze" or e["name"]=="Ô_6x6":return [52,117,76,128],kind
    vertical=b>a and face not in ("up","down")
    if vertical:a,b=b,a
    w=max(2,min(128,round(a*5.8)));h=max(2,min(76,round(b*5.8)))
    seed=sum(map(ord,parent+face))+round(sum(e["from"])*7)
    x=seed%(129-w);y=(seed*7)%(77-h)
    return [x,y,x+w,y+h],"vertical_oak" if vertical else kind

def bench_nodes(nodes,transform,collection=None):
    for entry in nodes:
        if isinstance(entry,dict):
            g=groups[entry["uuid"]]; child=bpy.data.collections.new(g["name"])
            (collection or bpy.context.scene.collection).children.link(child)
            bench_nodes(entry["children"],transform @ rotated(g),child)
            continue
        e=elements[entry]
        if not e.get("visibility",True) or not e.get("export",True) or not collection:continue
        parent=collection.name; name=e["name"]; kind="oak"
        if parent=="chai":kind="bronze" if e["from"][1]>18.5 else "glass"
        if parent=="dong_xu":kind="bronze"
        if parent=="cưa":kind="steel" if e["from"][0]<-5 else "oak"
        if name=="vai":kind="cloth"
        if parent in ("group9","group10"):kind="bronze"
        surface={}
        for f in faces:
            rect,orientation=bench_uv(e,parent,f,kind)
            e["faces"][f]["uv"]=rect
            if orientation=="vertical_oak":e["faces"][f]["rotation"]=90
            surface[f]=(rect,orientation)
        obj=box(name if name!="cube" else parent+" • cube",e["from"],e["to"],transform @ rotated(e),surface,1/12,False)
        bpy.context.scene.collection.objects.unlink(obj);collection.objects.link(obj)
bench_nodes(model["outliner"],Matrix.Identity(4))
finish("woodbench",source/"WoodBench.blend")
atlas=game/"woodbench.png"
shutil.copyfile(atlas,source/"WoodBench_craft.png")
t=model["textures"][0];t.update(width=128,height=128,source="data:image/png;base64,"+base64.b64encode(atlas.read_bytes()).decode())
(source/"WoodBench_Painted.bbmodel").write_text(json.dumps(model,ensure_ascii=False),encoding="utf8")
scene=bpy.context.scene;scene.render.engine="CYCLES";scene.cycles.samples=24;scene.cycles.use_denoising=True
scene.world=bpy.data.worlds.new("Atelier");scene.world.color=(.23,.24,.25)
def aim(obj,point):obj.rotation_euler=(Vector(point)-obj.location).to_track_quat("-Z","Y").to_euler()
for pos,power,color,size in [((-3,4,5),375,(1,.82,.60),4),((4,1,4),285,(.65,.83,1),3),((0,-3,4),235,(1,.72,.44),2)]:
    light=bpy.data.lights.new("Softbox","AREA");light.energy=power;light.color=color;light.size=size
    obj=bpy.data.objects.new("Softbox",light);scene.collection.objects.link(obj);obj.location=pos;aim(obj,(0,0,.7))
cam=bpy.data.objects.new("Workbench preview",bpy.data.cameras.new("Portrait"));scene.collection.objects.link(cam)
cam.location=(2.8,5,3.35);aim(cam,(0,0,.82));cam.data.type="ORTHO";cam.data.ortho_scale=2.95;scene.camera=cam
scene.render.resolution_x=840;scene.render.resolution_y=740;scene.render.resolution_percentage=100
scene.render.filepath="//WoodBench_preview.png"
bpy.ops.wm.save_as_mainfile(filepath=str(source/"WoodBench.blend"))
bpy.ops.render.render(write_still=True)

# Component shapes use square-ended box joints and a dedicated pixel atlas per item.
specs={
 "cut_stick":[("peeled",(-1,0,-1),(1,14,1),-10)],
 "grass_fiber":[("grass",(-3,0,-1),(-2,10,0),-18),("grass",(-1,0,0),(0,13,1),-5),("grass",(1,0,-1),(2,11,0),12),("grass",(2,0,0),(3,8,1),24)],
 "grass_cord":[("fiber",(-4,1,-1),(-2,8,1),0),("fiber",(2,1,-1),(4,8,1),0),("fiber",(-3,7,-1),(3,9,1),0),("fiber",(-3,0,-1),(3,2,1),0),("fiber",(1,2,-1),(2,6,1),-30)],
 "bound_stick":[("peeled",(-1,0,-1),(1,14,1),-10),("fiber",(-2,5,-2),(2,7,2),-10),("fiber",(-2,8,-2),(2,9,2),-10)],
 "stripped_log":[("peeled",(-5,0,-5),(5,10,5),0)],
 "stone_nail":[("rock",(-1,1,-1),(1,9,1),-12),("steel",(-2,9,-2),(2,11,2),-12),("rock",(-.5,0,-.5),(.5,2,.5),-12)],
 "knapping_hammer":[("oak",(-1,0,-1),(1,13,1),0),("rock",(-5,10,-2),(5,15,2),0),("fiber",(-2,9,-2.3),(0,15.2,2.3),0)],
 "stone_fragments":[("rock",(-6,0,-3),(-1,3,2),0),("rock",(0,0,-2),(5,2,2),0),("rock",(-2,0,3),(2,2,6),0),("rock",(-4,3,-2),(-1,4,1),0)],
}
for slug,parts in specs.items():
    start()
    for i,(kind,lo,hi,angle) in enumerate(parts):
        rects={}
        for j,f in enumerate(faces):
            u=(j%3)*40+(i%3)*12;v=(j//3)*60+(i//3)*22
            rects[f]=([u,v,u+12,v+20],kind)
        box(slug,lo,hi,Matrix.Rotation(math.radians(angle),4,"Z"),rects,1/16)
    if slug=="stone_fragments":
        import runpy
        bake=runpy.run_path(str(Path(__file__).with_name("fragment_texture.py")))["bake"]
        bake(objects,source/(slug+".blend"))
    else:
        finish(slug,source/(slug+".blend"))

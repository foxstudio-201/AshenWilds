import base64
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0,str(Path(__file__).resolve().parent))
import import_dragons as imp

source, blends, game = imp.source, imp.blends, imp.game
library = game/"props"
library.mkdir(exist_ok=True)
objects = []


def finish(name,group):
    path = library/group
    path.mkdir(exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=str(path/(name+".glb")),export_format="GLB")
    objects.append((group,name,path/(name+".glb")))


def sprite(path):
    im=bpy.data.images.load(str(path))
    w,h=im.size
    data=im.pixels[:]
    pixels={(x,y) for y in range(h) for x in range(w) if data[(y*w+x)*4+3]>.2}
    vertices=[]
    edges=((0,-1),(1,0),(0,1),(-1,0))
    for x,y in pixels:
        z0,z1=-.025,.025
        points=[((x+dx)/w-.5,(y+dy)/h) for dx,dy in ((0,0),(1,0),(1,1),(0,1))]
        def vert(i,z):
            a,b=points[i]
            return (Vector((a,z,b)),(a+.5,1-b))
        for z,order in ((z0,(0,1,2,0,2,3)),(z1,(0,2,1,0,3,2))):
            vertices.extend(vert(i,z) for i in order)
        for i,(dx,dy) in enumerate(edges):
            if (x+dx,y+dy) in pixels:
                continue
            j=(i+1)%4
            for corner,z in ((i,z0),(i,z1),(j,z1),(i,z0),(j,z1),(j,z0)):
                p,_=vert(corner,z)
                vertices.append((p,((x+.5)/w,1-(y+.5)/h)))
    bpy.data.images.remove(im)
    return vertices


def box_vertices(cubes,size):
    return [(imp.axes@p,uv) for c in cubes for face in imp.surface(c,{"name":"body"},size) for p,n,uv,flex in face]


def base_assets():
    for group in ("block","item"):
        for f in sorted((source/"models"/group).glob("*.json")):
            spec=imp.read(f)
            if spec.get("parent","").startswith("isleofberk:block/"):
                spec=imp.read(source/"models/block"/(spec["parent"].split("/")[-1]+".json"))
            refs=spec["textures"]
            tex=source/"textures"/(next(iter(refs.values())).split(":")[-1]+".png")
            bpy.ops.wm.read_factory_settings(use_empty=True)
            if "all" in refs:
                uv={k:{"uv":[0,0],"uv_size":[16,16]} for k in ("north","south","east","west","up","down")}
                verts=box_vertices([{"origin":[-8,0,-8],"size":[16,16,16],"uv":uv}],(16,16))
            else:
                verts=sprite(tex)
            imp.add_mesh(f.stem,verts,imp.material(tex))
            finish(f.stem,group)


def shapes():
    paths=sorted((source/"models/item/shapes").glob("*"))+sorted((source/"geo").rglob("*.bbmodel"))+sorted((source/"textures/projectile").glob("*.bbmodel"))+sorted((source/"textures/projectile").glob("*.geo.json"))
    for path in paths:
        d=imp.read(path)
        name=path.name.split(".geo")[0].split(".bbmodel")[0].split(".json")[0].replace(" ","_")
        bpy.ops.wm.read_factory_settings(use_empty=True)
        if "minecraft:geometry" in d:
            tex=next((source/"textures/egg/stinger").glob("*.png")) if "egg" in name else source/"textures/projectile/fireball.png"
            imp.convert(name,d["minecraft:geometry"][0],tex,{},blends/"shapes"/(name+".blend"))
            finish(name,"shapes")
            continue
        assets=[]
        for i,t in enumerate(d.get("textures",[])):
            if "source" not in t or not t["source"].startswith("data:image/png;base64,"):
                continue
            out=game/"textures/embedded"/name
            out.mkdir(parents=True,exist_ok=True)
            image=out/(str(i)+"_"+Path(t["name"]).stem+".png")
            image.write_bytes(base64.b64decode(t["source"].split(",")[1]))
            assets.append(image)
        if not d.get("elements"):
            for image in assets:
                imp.material(image).use_fake_user=True
            imp.save(blends/"shapes"/(name+".blend"))
            continue
        fallback=source/("textures/egg/speedstinger/egg_speed_stinger_0.png" if "stinger" in name else "textures/egg/deadly_nadder/egg_nadder.png")
        tex=assets[0] if assets else fallback
        for i,el in enumerate(d["elements"]):
            dims=d.get("resolution",{"width":16,"height":16})
            size=(dims["width"],dims["height"])
            bb=path.suffix==".bbmodel"
            origin=Vector(el["from"]);end=Vector(el["to"])
            offset=Vector((0,0,0) if bb else (8,0,8))
            rotation=el.get("rotation",[0,0,0])
            pivot=el.get("origin",[0,0,0])
            if isinstance(rotation,dict):
                pivot=rotation["origin"]
                euler=[0,0,0];euler["xyz".index(rotation["axis"])]=rotation["angle"];rotation=euler
            uv={}
            for face,value in el["faces"].items():
                a,b,c,e=value["uv"]
                uv[face]={"uv":[a,b],"uv_size":[c-a,e-b]}
            cube={"origin":origin-offset,"size":end-origin,"rotation":rotation,"pivot":Vector(pivot)-offset,"uv":uv}
            idx=next((v["texture"] for v in el["faces"].values() if isinstance(v.get("texture"),int)),0)
            mat=imp.material(assets[idx] if idx<len(assets) else tex)
            imp.add_mesh(el.get("name","Cube")+str(i),box_vertices([cube],size),mat)
        if bb and name=="ae_large_egg":
            name+="_blockbench"
        imp.save(blends/"shapes"/(name+".blend"))
        finish(name,"shapes")


def combine(group):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    index=0
    for kind,name,p in objects:
        if kind!=group:
            continue
        bpy.ops.import_scene.gltf(filepath=str(p))
        imported=list(bpy.context.selected_objects)
        for obj in imported:
            if not obj.parent:
                obj.location.x+=(index%8)*1.4
                obj.location.y+=(index//8)*1.4
        index+=1
    imp.save(blends/"props"/(group+".blend"))


base_assets()
shapes()
combine("block")
combine("item")


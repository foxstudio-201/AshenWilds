"""Run in Blender with -- <FBX folder> [model stems to rebuild]."""
import math
import base64
import json
import shutil
import uuid
from pathlib import Path
import re
import struct
import sys
import unicodedata
import zlib

import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

SOURCE = Path(sys.argv[sys.argv.index("--") + 1])
GAME = Path(__file__).resolve().parents[2] / "assets/models/mobs/fish"
EDIT = SOURCE.parent / "animated"
GAME.mkdir(parents=True, exist_ok=True)
EDIT.mkdir(exist_ok=True)
FRAMES = 24
CLIPS = ("Swim", "Escape", "Stranded")
# Dorsum, flank, belly, marking, fin edge. Each breed also has its own marking layout.
CARP = [
    ("Kohaku", "b3836d e5d7b8 f8edce c53b21 e7ae80"),
    ("Showa", "312f3a c7b9b2 f5e6c8 d94b2e 958783"),
    ("Yamabuki", "936824 e4ae37 f9e7a4 b98024 e8bf60"),
    ("Asagi", "21374e 5c88a4 d8e4dc 5574a9 91ead9"),
    ("Ochiba", "423954 928398 e2d0b1 a75646 efaf74"),
    ("Moss", "224443 539579 cdddd1 335e56 a9e191"),
    ("Copper", "59304d b57069 f1d29c 853c59 ecb06e"),
]
TROPICAL = [
    ("Lagoon", "14485a 36b8bf d8ead2 174c6a f4a03e"),
    ("Flame", "8b2e39 e77642 f8d998 642d46 f9c54f"),
    ("Cobalt", "213361 4979cf c6dbef 192e63 e6b845"),
    ("Orchid", "593c73 a66daf efc5d6 51335e f49c90"),
    ("Jade", "28594c 6ab98b f0e4aa 275948 e9c151"),
    ("Cardinal", "223a56 387c93 c9e8df c64446 5ed9e3"),
    ("Sunburst", "84532b e5b448 f8edb0 553e43 ec7840"),
]

GOBY = [
    ("Rosefin", "566958 a2b294 e0dec0 9e4567 354c4d"),
    ("Sandbar", "8c785c bda479 e5d4a6 534237 dac58b"),
]
CLOWNFISH = [
    ("Tangerine", "ae431e f6872d f6b45c 362c31 fff1ce"),
    ("Ember", "7b2827 d74626 f69b57 39242a f9e3c8"),
    ("Honey", "a26b1a edb52b ffe799 433229 fff4d3"),
    ("Onyx", "222832 434853 8d7762 161923 ece4ce"),
    ("Maroon", "591f36 983049 cb6353 381d31 f5d085"),
    ("Peach", "b46856 f29a79 f9c6a4 693d44 fff2d7"),
    ("Calico", "603d33 cb713b f4ad67 282a32 f7e9cc"),
    ("Frost", "637c91 b1d4d2 e2eddd 42475b f6f4e3"),
    ("Lagoon blue", "1e4969 3789ac 8accca 243347 fbe8bd"),
    ("Cobalt tide", "30376b 526bbb 9db5dd 252d46 e9ebeb"),
    ("Jade reef", "25625b 48a485 a2d7ad 293b40 ffefca"),
    ("Orchid reef", "624472 9972ae d1a6c9 392e4a f8e4d4"),
    ("Rose coral", "903f60 d26788 f3b0ab 51293e fdebd3"),
    ("Copper dusk", "72402a b57149 e7b271 433134 f8ddab"),
    ("Sunset", "963f54 e96856 f8ba60 472e46 fbe7b4"),
]
PALETTES={"carp":CARP,"Tropical_fish":TROPICAL,"goby":GOBY,"Clownfish":CLOWNFISH}
# World units per Blockbench unit and vertical midline of each original model.
DIMENSIONS={"carp":(.00225*6.25,6),"Tropical_fish":(.0029*6.25,4),
            "goby":(.0017*6.25,3.65),"Clownfish":(.0035*6.25,5.5)}


def plain(name):
    return "".join(c for c in unicodedata.normalize("NFD", name.lower().replace("đ", "d").replace("_", " ")) if not unicodedata.combining(c))


def read_fbx(path):
    # Read the ASCII arrays directly. Blender's FBX importer only accepts binary FBX.
    src = path.read_text(encoding="utf-8-sig")
    links = {int(a): int(b) for a, b in re.findall(r'C: "OO",(\d+),(\d+)', src)}
    nodes, geometry = {}, {}
    for kind, uid, name, typ, body in re.findall(
            r'^\t(Model|Geometry): (\d+), "(?:Model|Geometry)::([^"]*)", "([^"]+)" \{(.*?)^\t\}', src, re.M | re.S):
        uid = int(uid)
        if kind == "Model":
            def prop(key):
                m = re.search(r'P: "' + key + r'",[^\n]*?"A",([^\r\n]+)', body)
                return tuple(map(float, m[1].split(","))) if m else (0, 0, 0)
            rotation = Euler([math.radians(x) for x in prop("Lcl Rotation")], "XYZ")
            local = Matrix.Translation(Vector(prop("Lcl Translation"))) @ rotation.to_matrix().to_4x4()
            nodes[uid] = (name, typ, links.get(uid, 0), local)
        else:
            def array(key, dtype):
                return np.fromstring(re.search(r'\b' + key + r': \*\d+ \{\s*a: ([^}]+)', body)[1], sep=",", dtype=dtype)
            geometry[links[uid]] = (array("Vertices", float).reshape(-1, 3),
                                    array("PolygonVertexIndex", int), array("UV", float).reshape(-1, 2))
    def transform(uid):
        return transform(nodes[uid][2]) @ nodes[uid][3] if uid else Matrix.Identity(4)
    return nodes, geometry, {uid: transform(uid) for uid in nodes}


def png(path, rgba):
    def chunk(name, body):
        return struct.pack(">I", len(body)) + name + body + struct.pack(">I", zlib.crc32(name + body))
    h, w = rgba.shape[:2]
    rows = b"".join(b"\0" + row.tobytes() for row in rgba[::-1])
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w,h,8,6,0,0,0))
                     + chunk(b"IDAT", zlib.compress(rows, 8)) + chunk(b"IEND", b""))


def paint_face(canvas, alpha, uv, verts, region, colors, variant, stem):
    carp=stem=="carp"
    goby=stem=="goby"
    clown=stem=="Clownfish"
    h, w = alpha.shape
    lo = np.rint(uv.min(axis=0)*[w,h]).astype(int)
    hi = np.rint(uv.max(axis=0)*[w,h]).astype(int)
    if np.any(hi <= lo):
        return
    u,v = np.meshgrid((np.arange(lo[0],hi[0])+.5)/w,(np.arange(lo[1],hi[1])+.5)/h)
    # Invert the actual UV basis to paint connected markings across adjacent cubes.
    basis = np.column_stack([uv[1]-uv[0], uv[-1]-uv[0]])
    if abs(np.linalg.det(basis)) < 1.e-12:
        return
    s,t = np.einsum("ij,jhw->ihw", np.linalg.inv(basis), [u-uv[0,0],v-uv[0,1]])
    pos = verts[0] + s[...,None]*(verts[1]-verts[0]) + t[...,None]*(verts[-1]-verts[0])
    # Paint in small discrete pigment clusters at the source atlas resolution.
    x,y,z = (np.floor(pos[...,i]*280)/280 for i in range(3))
    height = np.clip(y/.12+.5,0,1) if carp else np.clip(y/.102+.5,0,1)
    dorsal, flank, belly, marking, tip = colors
    def mix(a,b,f):
        return a + (b-a)*np.expand_dims(f,-1)
    ripple = np.sin(z*41+variant*.8+np.cos(y*74)*.85) + .49*np.sin(z*67+y*38+.7)
    scales = np.cos(z*177+np.floor(y*68)*math.pi)*np.cos(y*190)
    mask = np.ones(s.shape,dtype=bool)
    if region == "eye":
        # Eye cubes have narrow rims and two outward-facing square portraits.
        sx = (u*w-lo[0])/(hi[0]-lo[0]); sy = (v*h-lo[1])/(hi[1]-lo[1])
        r = ((sx-.49)/.47)**2+((sy-.52)/.49)**2
        rgb = np.where((r<1)[...,None], np.array([223,176,87]), dorsal)
        rgb = np.where((r<.45)[...,None], [20,26,34], rgb)
        rgb = np.where(((sx>.55)&(sx<.68)&(sy>.62)&(sy<.76))[...,None], [252,245,216], rgb)
        if goby or clown:
            iris=np.array([162,148,91]) if goby else np.array([230,167,69])
            rgb=np.where((r<1)[...,None],iris,flank*.83)
            rgb=np.where((r<.61)[...,None],[28,36,38],rgb)
            rgb=np.where(((sx>.30)&(sx<.49)&(sy>.54)&(sy<.75))[...,None],[248,243,216],rgb)
    elif region=="fin ray":
        # A solid, pale keratin leading edge. Its two pixels across stay opaque.
        light=np.clip(.36+.46*normalized_axis(verts,pos,1)+.12*np.cos(z*35),0,1)
        rgb=mix(.58*dorsal+.42*marking,.38*tip+.62*belly,light)
    elif region in ("tail","dorsal","pectoral","fin"):
        def normalized(axis):
            span=np.ptp(verts[:,axis])
            return np.clip((pos[...,axis]-verts[:,axis].min())/max(.00001,span),0,1)
        length=normalized(2)
        if region=="tail":
            cross=normalized(1)*2-1
            spread=np.interp(length,[0,.18,.42,.72,1],[.22,.32,.60,.86,1])
            extent=np.abs(cross)
            if goby or clown:
                spread=np.interp(length,[0,.17,.43,.7,.87,1],[.22,.48,.84,.97,.89,.56])
                end=1-.19*extent**2-.027*(.5+.5*np.cos(extent*np.pi*8))
            elif carp:
                # Broad twin lobes with a shallow notch and two swept tips.
                end=np.interp(extent,[0,.22,.47,.68,.83,1],[.66,.74,.91,.99,.94,.78])
                spread+=.09*np.sin(length*np.pi)
            else:
                # An almost circular fan, scalloped between the outermost rays.
                spread=np.interp(length,[0,.20,.43,.64,.78,1],[.22,.43,.78,.95,.88,.30])
                end=1-.22*extent**1.8-.052*(.5+.5*np.cos(extent*np.pi*8))
            mask=(extent<spread)&(length<end)
            ray_coord=np.arctan2(cross-.08*np.sin(length*np.pi),.18+length)
            edge=np.maximum(np.clip(extent/spread,0,1),np.clip(length/end,0,1))
        elif region=="dorsal":
            unit=(.00225 if carp else .0029)*6.25
            along=pos[...,2]/unit
            level=pos[...,1]/unit+(6 if carp else 4)
            if goby or clown:
                # Crown tapers separately for each of the author's fin planes.
                along=normalized(2)
                level=normalized(1)
                if verts[:,1].mean()<0:level=1-level
                base=0
                crown=np.interp(along,[0,.13,.35,.60,.86,1],
                                [.14,.61,.85,.90,.75,.22] if goby else [.19,.78,.94,.92,.68,.24])
                crown-=.055*(.5+.5*np.cos((along-.19*level)*math.tau*8))
                if goby:crown*=.85
                if clown:base=.58
            elif carp:
                crown=np.interp(along,[-8,-5,2,5,7.6,8.5,11,14,17,21,27,32,37],
                                [10.7,11.8,15.8,18.8,16.5,15.5,16.2,15.2,14.4,13.9,13.1,12.6,10.7])
                base=np.interp(along,[-8,12,24,37],[11.7,11.7,11.4,10.9])
            else:
                crown=np.interp(along,[-6,-3,-1,.5,2.7,4,6.5,9,12,16,20],
                                [7.5,8,9.5,10.95,9.6,10.3,9.35,8.9,8.2,7.4,6.35])
                base=np.interp(along,[-6,7,13.5,20],[8,7.9,7.25,6.5])
                if np.mean(verts[:,1])<0:level=8-level
            mask=level<crown
            edge=np.clip((level-base)/np.maximum(.1,crown-base),0,1)
            ray_coord=(along-.66*(level-base))/(19 if carp else 13)
            if goby or clown:ray_coord=3.0*(along-.14*level)
        elif region=="pectoral":
            # Use the rectangle's own axes, including the authored cant of each fin.
            a=verts[1]-verts[0];b=verts[-1]-verts[0]
            sign=1 if verts[:,0].mean()>0 else -1
            if abs(a[0])>abs(b[0]):
                radial=s if a[0]*sign>0 else 1-s;chord=t if b[2]>0 else 1-t
            else:
                radial=t if b[0]*sign>0 else 1-t;chord=s if a[2]>0 else 1-s
            # The narrow leading edge coincides with the separate rigid fin ray.
            end=np.interp(chord,[0,.12,.34,.58,.80,1],[.97,.98,.92,.78,.57,.28])
            width=.34+.72*np.sin(np.pi*radial**.78)
            mask=(radial<=end)&(chord<=width)
            edge=np.maximum(radial/end,chord/width)
            ray_coord=np.arctan2(chord-.11,radial+.09)
        else:
            edge=np.clip(np.abs(y)*8+np.abs(x)*5,0,1);ray_coord=z*3+y*5
        spacing=(2.25 if carp else 2.0) if region=="tail" else 2.65
        if goby and region=="tail":spacing=5.4
        ray=(.5+.5*np.cos(ray_coord*math.tau*spacing))**4
        if region=="pectoral":
            # Three continuous ridges grow out of the root and fan toward the scallops.
            distance=np.minimum.reduce([np.abs(chord-(.055+slope*radial+.10*radial**2))
                                        for slope in (.16,.56,1.14)])
            ray=np.clip(1-distance/(.035+.025*radial),0,1)
        rgb=mix(dorsal,marking,.28+.30*edge)
        rgb=mix(rgb,tip,.12+.25*edge+.47*ray)
        # A dark submarginal band separates membrane colour from the pearl tips.
        rgb=mix(rgb,dorsal,((edge>.74)&(edge<.86))*(.54-.29*ray))
        rgb=mix(rgb,np.minimum(255,.62*tip+92),np.clip((edge-.85)*6,0,.84))
        if goby:
            base=tip if variant==0 else .78*tip+.22*belly
            rgb=mix(base*.66,base*1.05+.10*belly,.20+.67*ray+.13*edge)
            if variant==0:
                flecks=(np.cos(length*27+ray_coord*9)>.70)&(ray>.34)&(edge<.80)
                rgb=mix(rgb,flank,flecks*.57)
            rgb=mix(rgb,belly,(edge>.89)*(.33+.32*ray))
        elif clown:
            rgb=mix(dorsal,flank,np.clip(.35+.37*ray+.15*length,0,1))
            rgb=mix(rgb,marking,(edge>.72)*.94)
            rgb=mix(rgb,tip,(edge>.91)*.96)
    elif goby:
        unit,mid=DIMENSIONS[stem]
        lateral=pos[...,2]/unit
        level=pos[...,1]/unit+mid
        h=np.clip((level-.1)/7.4,0,1)
        rgb=mix(belly,flank,np.clip(h*1.55,0,1))
        rgb=mix(rgb,dorsal,np.clip((h-.46)*1.48,0,.76))
        # Offset pigment clusters in successive scale rows, continuous across body joints.
        row=np.floor((level+.16*np.sin(lateral*.63))*1.03)
        column=np.floor((lateral+.55*(row%2))*.95)
        grain=np.mod(np.sin(column*37.37+row*75.93+variant*13)*4375.87,1)
        bars=np.cos(lateral*(.67 if variant==0 else .46)+.58*level+.75*np.sin(lateral*.39))
        rgb=mix(rgb,dorsal*.77,((bars>.54)&(h>.29))*(.48 if variant==0 else .25))
        spots=(grain>(.82 if variant==0 else .76))&(h>.24)&(h<.96)
        if variant==0:
            rgb=mix(rgb,marking,spots*(.64+.30*(lateral<0)))
            rgb=mix(rgb,belly,((grain<.11)&(h>.27))*.69)
        else:
            rgb=mix(rgb,marking,spots*(.58+.29*grain))
            blotch=(np.cos(lateral*.78+level*.3)>.50)&(np.abs(h-.46-.13*np.sin(lateral*.7))<.10)
            rgb=mix(rgb,marking,blotch*.62)
        rgb+=(grain-.5)[...,None]*9
        if region=="mouth":rgb=mix(rgb,dorsal*.65,(np.abs(level-2.7)<.45)*.85)
    elif clown:
        unit,mid=DIMENSIONS[stem]
        along=pos[...,2]/unit
        h=np.clip((pos[...,1]/unit+mid)/11.6,0,1)
        rgb=mix(belly,flank,np.clip(h*2.6,0,1))
        rgb=mix(rgb,dorsal,np.clip((h-.57)*1.85,0,.82))
        if variant in (3,6,14):
            patches=np.cos(along*.8+3*h)+.65*np.sin(along*.34-6*h)
            rgb=mix(rgb,marking,((patches>.78)&(h>.4))*.74)
        # Three pale saddles wrap around the head seam, midbody and caudal peduncle.
        offset=.18*np.sin(variant*2.1)
        distance=np.minimum.reduce([
            np.abs(along-(-5.1+1.00*h+offset))-(.74+.28*h),
            np.abs(along-(2.0+.64*np.sin(h*5+offset)))-(1.12+.88*np.sin(np.pi*h)**2),
            np.abs(along-(8.95+.47*h))-.70])
        rgb=mix(rgb,marking,(distance<.68)*.97)
        rgb=mix(rgb,tip*(.86+.14*h[...,None]),(distance<0)*.99)
        rgb+=scales[...,None]*2.2
    else:
        rgb = mix(belly,flank,np.clip(height*1.9,0,1))
        rgb = mix(rgb,dorsal,np.clip((height-.53)*1.9,0,.9))
        if carp:
            pattern = ((ripple>.31)&(height>.28+.10*np.sin(z*68))) if variant in (0,1,4) else ((scales>.44)&(height>.27))
            rgb = mix(rgb,marking,pattern*(.95 if variant in (0,1,4) else .42))
            if variant==1:
                rgb = mix(rgb,dorsal,(np.sin(z*58+y*62)<-.46)*(height>.45)*.9)
        else:
            stripe = (np.cos(z*(53+variant*3)+y*36+np.sin(y*45))>.48)&(height>.20)
            if variant==5:
                stripe = (np.abs(y-.006*np.sin(z*28))<.016)&(z>-.095)
            rgb = mix(rgb,marking,stripe*.91)
            rgb = mix(rgb,tip,(np.abs(y-.015-.008*np.sin(z*30))<.004)*.82)
        # A broken pearl lateral line, flanked by staggered shield-shaped scales.
        wave = .013*np.sin(z*(39 if carp else 47)+variant*.65)
        diamonds = np.abs((z*20+variant*.18)%1-.5)*2 + np.abs(y-wave)*65
        inlay = (diamonds<.72)&(diamonds>.35)
        accent = np.minimum(255, .52*tip+.48*np.array([252,240,209]))
        rgb = mix(rgb,accent,inlay*.86)
        rgb += (scales*6.5+np.sin(z*117+y*146)*2.5)[...,None]
    rect = np.s_[lo[1]:hi[1],lo[0]:hi[0]]
    canvas[rect][:,:,:3] = np.clip(rgb,0,255).astype(np.uint8)
    opaque=255 if region in ("pectoral","fin ray") or (region=="eye" and (goby or clown)) else alpha[rect]
    canvas[rect][:,:,3] = np.where(mask,opaque,0)


def normalized_axis(verts,pos,axis):
    return np.clip((pos[...,axis]-verts[:,axis].min())/max(.00001,np.ptp(verts[:,axis])),0,1)


def reserve_island(occupied,width,height):
    # The author's fin rays can be just 1/4 texel wide. Reserve a real strip
    # and a gutter so they never borrow transparent pixels from the membrane.
    for y in range(1,128-height):
        for x in range(1,128-width):
            rect=np.s_[y-1:y+height+1,x-1:x+width+1]
            if not occupied[rect].any():
                occupied[rect]=True
                return np.array([x,y]),np.array([width,height])
    raise ValueError("Fin islands do not fit the atlas")


def build(stem):
    carp=stem=="carp"
    nodes, geometry, matrices = read_fbx(SOURCE/(stem+".fbx"))
    occupied=np.zeros((128,128),bool)
    for vertices,indices,coords in geometry.values():
        for coords4 in coords.reshape(-1,4,2):
            lo=np.floor(coords4.min(axis=0)*128).astype(int);hi=np.ceil(coords4.max(axis=0)*128).astype(int)
            occupied[lo[1]:hi[1],lo[0]:hi[0]]=True
    remapped=[]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    groups = [i for i,n in nodes.items() if n[1]=="Null"]
    def depth(i):
        return 1+depth(nodes[i][2]) if nodes[i][2] else 0
    groups.sort(key=depth)
    unit,mid=DIMENSIONS[stem]
    scale=unit/6.25
    center=Vector((0,mid*6.25,0))
    def game(p):
        return (p-center)*scale
    def blend(p):
        return Vector((p.x,-p.z,p.y))
    pivots = [game(matrices[i].translation) for i in groups]
    names = [plain(nodes[i][0]) for i in groups]
    # Tropical head and torso empties share the file origin; hinge at their actual seam.
    if stem in ("carp","Tropical_fish"):
        pivots[names.index("than")] = Vector((0,0,(-8 if carp else -6)*6.25*scale))
    spine = ["dau","than","duoi","group3","group4","vay duoi cuoi"]
    if stem=="goby":spine=["dau","than","than2","than3","than4","duoi cuoi"]
    if stem=="Clownfish":spine=["dau","than","duoi","than3","vay duoi"]
    roles = [spine.index(n) if n in spine else -1 for n in names]
    parents = [groups.index(nodes[i][2]) if nodes[i][2] else -1 for i in groups]

    rig_data = bpy.data.armatures.new(stem)
    rig = bpy.data.objects.new(stem, rig_data)
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    for j,i in enumerate(groups):
        bone = rig_data.edit_bones.new(nodes[i][0])
        bone.head = blend(pivots[j])
        # Parallel rest axes allow identical local yaw/roll in Blender and in game.
        bone.tail = bone.head + Vector((0,.045,0))
        if parents[j]>=0:
            bone.parent=rig_data.edit_bones[nodes[groups[parents[j]]][0]]
    bpy.ops.object.mode_set(mode="OBJECT")
    rig.show_in_front=True
    rig_data.display_type="STICK"
    layers = [[] for _ in groups]
    bone_names=[nodes[i][0] for i in groups]
    hinges=[Vector((0,0,0)) for _ in groups]
    bands={}
    ray_vertices={}
    for uid,(vertices,_,_) in geometry.items():
        name,_,parent,_=nodes[uid]
        spans=np.sort(np.ptp(vertices,axis=0))
        if "xuong" in plain(name) or (carp and spans[1]<3):
            ray_vertices.setdefault(parent,[]).extend(game(matrices[uid] @ Vector(p)) for p in vertices)
    parts, surfaces = [], []
    for element,(uid,(vertices,indices,coords)) in enumerate(geometry.items()):
        name,_,parent,_=nodes[uid]
        j=groups.index(parent)
        verts=[game(matrices[uid] @ Vector(p)) for p in vertices]
        strips=[]
        faces=[]; face=[]; start=0; loops=[]; surfaced=set()
        for k,idx in enumerate(indices):
            face.append(int(idx) if idx>=0 else -int(idx)-1)
            if idx>=0:continue
            uv=coords[start:k+1]
            points=np.array([list(verts[n]) for n in face])
            normal=(verts[face[1]]-verts[face[0]]).cross(verts[face[2]]-verts[face[0]])
            if normal.length>1.e-9:
                normal.normalize()
                label=plain(name)+" "+names[j]
                spans=np.sort(np.ptp(vertices,axis=0))
                plane=spans[0]<1.e-6
                region="body"
                if names[j]=="mat" or (stem in ("carp","Tropical_fish") and "mat" in label):
                    region="eye"
                    if stem in ("goby","Clownfish"):
                        uvlo=uv.min(axis=0);span=np.ptp(uv,axis=0)
                        if np.all(span>1.e-8):
                            origin,size=reserve_island(occupied,8,8)
                            remapped.append((element,uvlo.copy(),span.copy(),origin,size))
                            uv[:]=(origin+(uv-uvlo)/span*size)/128
                elif plain(name)=="mieng":region="mouth"
                elif "trai" in names[j] or "phai" in names[j]:
                    ray="xuong" in plain(name) or (carp and spans[1]<3)
                    region="fin ray" if ray else "pectoral"
                    uvlo=uv.min(axis=0);span=np.ptp(uv,axis=0)
                    if np.all(span>1.e-8):
                        narrow,wide=(2,14) if ray else (15,22)
                        width,height=(wide,narrow) if span[0]>=span[1] else (narrow,wide)
                        origin,size=reserve_island(occupied,width,height)
                        remapped.append((element,uvlo.copy(),span.copy(),origin,size))
                        uv[:]=(origin+(uv-uvlo)/span*size)/128
                elif plane and (names[j] in ("duoi cuoi","vay duoi") or (stem in ("carp","Tropical_fish") and roles[j]>=4)):region="tail"
                elif plane:region="dorsal"
                elif "vay" in label:region="fin"
                surfaces.append((uv,points,region))
                # A zero-thickness FBX cube contains two coincident sheets.
                # A single two-sided sheet displays the ray pattern on either face.
                face_key=tuple(sorted(map(tuple,points.round(8))))
                if face_key not in surfaced:
                    surfaced.add(face_key)
                    if region=="pectoral":
                        corners=[verts[n] for n in face]
                        def ray_distance(p):
                            return min((p-v).length_squared for v in ray_vertices[parent])
                        front=min(range(4),key=lambda q:ray_distance(corners[q])+ray_distance(corners[(q+1)%4]))
                        a,b,c,d=[(front+k)%4 for k in range(4)]
                        chain=j
                        for band in range(4):
                            lo,hi=band/4,(band+1)/4
                            quad=[corners[a].lerp(corners[d],lo),corners[b].lerp(corners[c],lo),
                                  corners[b].lerp(corners[c],hi),corners[a].lerp(corners[d],hi)]
                            tc=[(1-lo)*uv[a]+lo*uv[d],(1-lo)*uv[b]+lo*uv[c],
                                (1-hi)*uv[b]+hi*uv[c],(1-hi)*uv[a]+hi*uv[d]]
                            root,tip=sorted(quad[:2],key=lambda p:abs(p.x))
                            index=len(parents);parents.append(chain);chain=index
                            bone_names.append(f"{name}.web.{band+1}");roles.append(-1);pivots.append(root)
                            axis=(tip-root).normalized()
                            hinges.append(axis)
                            stroke=Vector((0,0,1)).cross((root+tip)*.5-pivots[j])
                            stroke*=1 if "trai" in names[j] else -1
                            bend_direction=axis.cross((quad[2]+quad[3]-quad[0]-quad[1])*.5)
                            bands[index]=(band,-1 if bend_direction.dot(stroke)>0 else 1)
                            layers.append([(*quad[q],*normal,tc[q][0],1-tc[q][1]) for q in (0,1,2,0,2,3)])
                            strips.append((index,quad,tc))
                        face=[];start=k+1
                        continue
                    for b in range(1,len(face)-1):
                        for q in (0,b,b+1):
                            layers[j].append((*verts[face[q]],*normal,uv[q,0],1-uv[q,1]))
                    faces.append(face);loops.extend(uv.copy())
            face=[];start=k+1
        if strips:
            verts=[p for _,quad,_ in strips for p in quad]
            loops=[uv for _,_,tc in strips for uv in tc]
            faces=[tuple(range(k,k+4)) for k in range(0,len(verts),4)]
        me=bpy.data.meshes.new(name);me.from_pydata([blend(v) for v in verts],[],faces);me.update()
        tex=me.uv_layers.new(name="Source UV")
        for loop,uv in zip(tex.data,loops):loop.uv=uv
        obj=bpy.data.objects.new(name,me);bpy.context.collection.objects.link(obj);obj.parent=rig
        if strips:
            for k,(index,_,_) in enumerate(strips):
                weight=obj.vertex_groups.new(name=bone_names[index]);weight.add(list(range(4*k,4*k+4)),1,"REPLACE")
        else:
            weight=obj.vertex_groups.new(name=nodes[parent][0]);weight.add(list(range(len(verts))),1,"REPLACE")
        mod=obj.modifiers.new("Fish skeleton","ARMATURE");mod.object=rig
        parts.append(obj)
    template=bpy.data.images.load(str(SOURCE/(stem+".png")))
    sw,sh=template.size
    pixels=np.empty(sw*sh*4,np.float32);template.pixels.foreach_get(pixels)
    w=h=128
    assert sw%w==0 and sh%h==0
    coverage=pixels.reshape(h,sh//h,w,sw//w,4)[:,:,:,:,3].mean(axis=(1,3))
    alpha=np.where(coverage>=.5,255,0).astype(np.uint8)
    prefix="tropical" if stem=="Tropical_fish" else stem.lower()
    texture_dir=EDIT/"textures";texture_dir.mkdir(exist_ok=True)
    bb=json.loads((SOURCE.parent/"bbmodel"/(stem+".bbmodel")).read_text(encoding="utf8"))
    old_size=bb["resolution"]["width"]
    bb["resolution"]={"width":128,"height":128}
    for element,part in enumerate(bb["elements"]):
        for face in part["faces"].values():
            rect=np.array(face["uv"],float).reshape(2,2)/old_size
            rect[:,1]=1-rect[:,1]
            for idx,uvlo,span,origin,size in remapped:
                if idx==element and np.allclose(rect.min(0),uvlo) and np.allclose(np.ptp(rect,axis=0),span):
                    rect=(origin+(rect-uvlo)/span*size)/128
                    break
            rect[:,1]=1-rect[:,1];face["uv"]=(rect.ravel()*128).round(6).tolist()
    original_texture=bb["textures"][0];bb["textures"]=[]
    for index,(name,palette) in enumerate(PALETTES[stem]):
        colors=np.array([list(bytes.fromhex(s)) for s in palette.split()],float)
        canvas=np.zeros((h,w,4),np.uint8)
        for uv,points,region in surfaces:
            paint_face(canvas,alpha,uv,points,region,colors,index,stem)
        path=GAME/f"{prefix}_{index}.png"
        png(path,canvas)
        painted=texture_dir/(stem+"-"+name+".png")
        shutil.copyfile(path,painted)
        entry=dict(original_texture,name=painted.name,id=str(index),width=128,height=128,uv_width=128,uv_height=128,
                   relative_path="textures/"+painted.name,source="data:image/png;base64,"+base64.b64encode(path.read_bytes()).decode(),
                   uuid=str(uuid.uuid5(uuid.NAMESPACE_URL,stem+"/"+name)),saved=True)
        bb["textures"].append(entry)
        image=bpy.data.images.load(str(path));image.pack();image.use_fake_user=True
        mat=bpy.data.materials.new(name);mat.use_nodes=True;mat.use_fake_user=True
        shader=mat.node_tree.nodes.get("Principled BSDF")
        image_node=mat.node_tree.nodes.new("ShaderNodeTexImage");image_node.image=image;image_node.interpolation="Closest"
        mat.node_tree.links.new(image_node.outputs["Color"],shader.inputs["Base Color"])
        mat.node_tree.links.new(image_node.outputs["Alpha"],shader.inputs["Alpha"])
        if index==0:
            for obj in parts:obj.data.materials.append(mat)
    (EDIT/(stem+".bbmodel")).write_text(json.dumps(bb,ensure_ascii=False),encoding="utf8")
    bpy.data.images.remove(template)
    bpy.ops.object.mode_set(mode="EDIT")
    for index in bands:
        bone=rig_data.edit_bones.new(bone_names[index])
        bone.head=blend(pivots[index]);bone.tail=bone.head+Vector((0,.025,0))
        bone.parent=rig_data.edit_bones[bone_names[parents[index]]]
    bpy.ops.object.mode_set(mode="OBJECT")
    motions=np.zeros((len(parents),3,FRAMES,3),np.float32)
    rig.animation_data_create()
    for clip,action_name in enumerate(CLIPS):
        action=bpy.data.actions.new(action_name);action.use_fake_user=True;rig.animation_data.action=action
        for j,bone_name in enumerate(bone_names):
            role=roles[j];name=plain(bone_name)
            fin=("trai" in name or "phai" in name)
            if role<0 and not fin and j not in bands:continue
            bone=rig.pose.bones[bone_name]
            bone.rotation_mode="XYZ"
            for frame in range(FRAMES+1):
                phase=math.tau*frame/FRAMES
                if j in bands:
                    band,side=bands[j]
                    # Each hinge lies on the shared edge. A delayed change of camber
                    # propagates aft while both ends of the leading edge stay on the ray.
                    bend=side*(.23,.30,.09)[clip]*math.cos(phase-.38*(band+1))
                    bone.rotation_mode="AXIS_ANGLE"
                    bone.rotation_axis_angle=(bend,*blend(hinges[j]))
                    bone.keyframe_insert(data_path="rotation_axis_angle",frame=frame+1,group=bone.name)
                    if frame<FRAMES:motions[j,clip,frame,2]=bend
                    continue
                amplitude=(.06,.11,.25)[clip]
                yaw=amplitude*(.28+role*.49)*math.sin(phase-role*.78) if role>=0 else 0
                roll=(1 if "trai" in name else -1)*(.10+(.40,.52,.21)[clip]*math.sin(phase)) if fin else 0
                if clip==2 and role==0:roll=1.06+.36*math.sin(phase)
                # Bone Y points along Blender +Y (game -Z), Blender Z is game Y.
                bone.rotation_euler=(0,-roll,yaw)
                bone.keyframe_insert(data_path="rotation_euler",frame=frame+1,group=bone.name)
                if frame<FRAMES:motions[j,clip,frame]=(yaw,roll,0)
        action.asset_mark()
    rig.animation_data.action=bpy.data.actions["Swim"]
    bpy.context.scene.frame_end=FRAMES;bpy.context.scene.frame_set(1)
    bpy.context.scene.render.fps=24
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type=="VIEW_3D":
                space=area.spaces.active;space.shading.color_type="TEXTURE";space.region_3d.view_distance=1.65
                space.region_3d.view_rotation=Euler((math.radians(72),0,math.radians(61))).to_quaternion()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(EDIT/(stem+".blend")))
    with (GAME/(prefix+".rig")).open("wb") as out:
        out.write(b"AFS2"+struct.pack("<I",len(parents)))
        for j,triangles in enumerate(layers):
            out.write(struct.pack("<ii6fI",parents[j],roles[j],*pivots[j],*hinges[j],bool(triangles)))
            if triangles:
                out.write(struct.pack("<I",len(triangles)))
                out.write(np.asarray(triangles,dtype="<f4").tobytes())
            out.write(motions[j].astype("<f4").tobytes())
    print("FISH",stem,len(parts),"meshes,",len(parents),"joints,",w,h,"pixels",int(np.count_nonzero(alpha)))

for stem in sys.argv[sys.argv.index("--")+2:] or PALETTES:
    build(stem)

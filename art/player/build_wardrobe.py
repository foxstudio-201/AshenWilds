"""Author the rigid wardrobe modules in Wayfarer's Y-up bind space (dimensions in cm)."""
from collections import defaultdict
from pathlib import Path
import json
import math
import struct
import zlib

DEST=Path(__file__).resolve().parents[2]/"assets/models/wardrobe"
parts=defaultdict(list)
# Named channels occupy quadrants of the dyeable pixel atlas.
channels={"hair":0,"linen":1,"leather":2,"metal":3}
def surface(dest,channel,points,tex):
    a=points[0]
    n=None
    # Polygon rings often start with several collinear vertices (the flat
    # front edge of the scalp cap is one example). Find a real fan triangle
    # before computing the face normal instead of discarding the whole cap.
    for i in range(1,len(points)-1):
        b,c=points[i],points[i+1]
        u=[b[j]-a[j] for j in range(3)];v=[c[j]-a[j] for j in range(3)]
        cross=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
        mag=math.sqrt(sum(value*value for value in cross))
        if mag>1e-10:
            n=tuple(value/mag for value in cross)
            break
    if n is None:return
    tile=channels[channel]
    for i in range(1,len(points)-1):
        b,c=points[i],points[i+1]
        u=[b[j]-a[j] for j in range(3)];v=[c[j]-a[j] for j in range(3)]
        cross=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
        if sum(value*value for value in cross)<1e-20:continue
        for j in (0,i,i+1):
            x,y=tex[j];uv=((tile%2*64+1+62*x)/128,(tile//2*64+1+62*y)/128)
            dest.append((points[j],n,uv))

def piece(group,bone,center,size,channel="linen",ink="dye",taper=1,lean=0,spin=0,chain=""):

    w,h,d=size
    bevel=min(1.1,h*.12,w*.12,d*.12)
    rings=[]
    def point(x,y,z):
        a,b=math.radians(lean),math.radians(spin)
        x,y=x*math.cos(a)-y*math.sin(a),x*math.sin(a)+y*math.cos(a)
        x,z=x*math.cos(b)+z*math.sin(b),-x*math.sin(b)+z*math.cos(b)
        return tuple((n+k)*.01 for n,k in zip((x,y,z),center))
    for y,q,edge in ((-h/2,taper,bevel),(-h/2+bevel,taper,0),(h/2-bevel,1,0),(h/2,1,bevel)):
        x,z=w*q/2-edge,d*q/2-edge
        c=min(x,z)*.20
        rings.append([point(a,y,b) for a,b in ((-x+c,z),(x-c,z),(x,z-c),(x,-z+c),
                                                (x-c,-z),(-x+c,-z),(-x,-z+c),(-x,z-c))])
    dest=parts[group+"|"+bone+"|"+ink+("|"+chain if chain else "")]
    def face(points,tex):
        surface(dest,channel,points,tex)
    for r in range(3):
        for k in range(8):
            e=(k+1)%8
            face([rings[r][k],rings[r][e],rings[r+1][e],rings[r+1][k]],[(0,1),(1,1),(1,0),(0,0)])
    for ids in (list(reversed(rings[0])),rings[-1]):
        face(ids,[(.5+.48*math.cos(i*math.pi/4),.5+.48*math.sin(i*math.pi/4)) for i in range(8)])

def top(style):
    group="Shirt"+str(style)
    def add(b,c,s,ink="dye",ch="linen",t=1,angle=0):
        piece(group,b,c,s,ch,ink,t,angle)
    add("spine_02",(0,125.0,0),(41.8,25,25),"dye",t=.91)
    add("spine_01",(0,106,0),(35.7,24,23.7),"dye",t=.98)
    add("spine_02",(0,135,.5),(24,4,21),"shade")
    for side,s in ((-1,".R"),(1,".L")):
        add("upperarm"+s,(side*25.7,125,0),(13.3,16,16),"dye",t=.95)
        add("upperarm"+s,(side*25.7,118,0),(13.6,2.6,16.3),"light")
        add("spine_02",(side*4.4,133.6,12.8),(4.1,9,1.6),"light",angle=-side*36)
    add("spine_01",(0,98,0),(36.8,4.5,24.7),"strap","leather")
    add("spine_01",(0,98,12.6),(6,4,1.7),"gold","metal")
    if style==1:
        add("spine_02",(-2,125,14),(3.5,27,1.6),"strap","leather",angle=-42)
        add("spine_02",(-4,127.4,14),(4.5,3,1.6),"gold","metal",angle=-42)
    else:
        for i in range(3):
            add("spine_02",(0,131-i*6,13.0),(2.1,1.8,1.1),"gold","metal")
        for side,s in ((-1,".R"),(1,".L")):
            add("forearm"+s,(side*25.7,97.4,0),(10.7,21,13),"dye",t=.86)
            add("forearm"+s,(side*25.7,89,0),(10.4,3.3,12.9),"light")
            if style==3:
                add("thigh"+s,(side*12,83.8,-1),(17.9,22,22.8),"shade",t=1.07)
                add("spine_02",(side*9.2,125.8,12.8),(4.1,23,1.4),"light",angle=side*13)

def lower(style):
    group="Trousers"+str(style)
    for side,s in ((-1,".R"),(1,".L")):
        piece(group,"thigh"+s,(side*10,69.3,0),(18.8,39,21),"linen",taper=.93)
        piece(group,"shin"+s,(side*11,30.5,0),(17.0,42,18.1),"linen",taper=.86)
        if style==2:
            piece(group,"shin"+s,(side*11,44.5,1.2),(16.8,10,18),"leather","shade")
            piece(group,"thigh"+s,(side*15,75,9.7),(5.1,10,2.4),"leather","strap")

def boots(style):
    group="Boots"+str(style)
    for side,s in ((-1,".R"),(1,".L")):
        h=17 if style==1 else 29
        piece(group,"shin"+s,(side*11,11+h/2,-.2),(17,h,18.9),"leather",taper=.92)
        piece(group,"shin"+s,(side*11,10+h,0),(18.4,3.6,20.4),"leather","light")
        piece(group,"foot"+s,(side*11,7.1,1.8),(17.3,13.8,22),"leather")
        piece(group,"ball"+s,(side*11,4.6,11),(17.4,9.2,12.3),"leather")
        piece(group,"ball"+s,(side*11,1.6,11),(17.6,2.7,12.7),"leather","shade")
        piece(group,"shin"+s,(side*11,17,9.1),(11.8,2.1,2.1),"metal","gold")
        if style==2: piece(group,"shin"+s,(side*11,26.7,9.5),(10.3,19,2.5),"metal","silver",.63)

def glasses(style):
    group="Glasses"+str(style)
    for side in ((1,) if style==3 else (-1,1)):
        x=side*10;z=21.0;wide=14.;high=9.8;t=1.05 if style!=2 else 2.1
        for dy in (-1,1):
            piece(group,"head",(x,163+dy*high/2,z),(wide,t,1.9),"metal")
        for dx in (-1,1):
            piece(group,"head",(x+dx*wide/2,163,z),(t,high,1.9),"metal")
        piece(group,"head",(side*18.7,165,11.4),(2,1.6,19.5),"metal","shade")
        if style==2:
            piece(group,"head",(side*20,165,1),(3.2,4.3,28),"leather","strap")
    if style!=3:piece(group,"head",(0,164,21),(6.3,1.6,1.6),"metal")
    else:piece(group,"head",(17.3,155,20),(1,7,1.2),"metal","gold")

def cloak_trim(style):
    group="Cape"+str(style)
    for s in (-1,1):
        piece(group,"spine_02",(s*15.5,133.4,-1),(12.8,5.4,26),"linen","dye",.92,s*4)
        piece(group,"spine_02",(s*13.3,132.3,12.5),(3.5,3.5,1.9),"metal","gold",1,45)
    piece(group,"spine_02",(0,131.5,12.6),(23.6,1.1,1),"metal","gold")

def write_glb(geometry, path):
    data=bytearray()
    g={"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":list(range(len(geometry)))}],
       "nodes":[],"meshes":[],"bufferViews":[],"accessors":[],"buffers":[],
       "materials":[{"name":"Dyeable","pbrMetallicRoughness":{"baseColorTexture":{"index":0},
                     "metallicFactor":0,"roughnessFactor":.95}}],
       "textures":[{"sampler":0,"source":0}],"images":[{"uri":"weave.png"}],"samplers":[{"magFilter":9728,"minFilter":9728}]}
    def attr(a,n):
        off=len(data)
        for v in a:data.extend(struct.pack("<"+"f"*len(v),*v))
        idx=len(g["accessors"])
        g["bufferViews"].append({"buffer":0,"byteOffset":off,"byteLength":len(data)-off,"target":34962})
        entry={"bufferView":idx,"componentType":5126,"count":len(a),"type":"VEC"+str(len(a[0]))}
        if n=="POSITION":entry.update(min=list(map(min,zip(*a))),max=list(map(max,zip(*a))))
        g["accessors"].append(entry)
        return idx
    for name,verts in geometry.items():
        arrays=list(zip(*verts));idx=len(g["meshes"])
        g["nodes"].append({"name":name,"mesh":idx})
        g["meshes"].append({"name":name,"primitives":[{"attributes":{a:attr(v,a) for a,v in
                zip(("POSITION","NORMAL","TEXCOORD_0"),arrays)},"material":0}]})
    g["buffers"]=[{"byteLength":len(data)}]
    header=json.dumps(g,separators=(",",":")).encode();header+=b" "*(-len(header)%4)
    path.write_bytes(struct.pack("<4sIII4s",b"glTF",2,28+len(header)+len(data),
                           len(header),b"JSON")+header+struct.pack("<I4s",len(data),b"BIN\0")+data)


def output():
    write_glb(parts, DEST/"wardrobe.glb")
    rows=bytearray()
    for y in range(128):
        rows.append(0)
        for x in range(128):
            u,v=x%64,y%64;tile=(y//64)*2+x//64
            if tile==0:
                ink=(172,183,195,205,213,225,238,251)[u//8]
            elif tile==1:
                ink=218+(u//8+v//12)%3*7+(7 if v%8==0 and u%9<5 else 0)
                if v>55:ink=183 if v<59 else 238
            elif tile==2:ink=207+(u//12+v//7)%3*10+(12 if u%29<2 and v%7<4 else 0)
            else:ink=204 if v>50 else 240 if v<7 or (u+v)%51<3 else 224
            rows.extend((ink,)*3)
    def chunk(tag,d):return struct.pack(">I",len(d))+tag+d+struct.pack(">I",zlib.crc32(tag+d))
    (DEST/"weave.png").write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">2I5B",128,128,8,2,0,0,0))
        +chunk(b"IDAT",zlib.compress(rows))+chunk(b"IEND",b""))

if __name__=="__main__":
    DEST.mkdir(parents=True,exist_ok=True)
    from pixel_hair import wearables
    wearables(parts,surface)
    for i in range(1,4):top(i);glasses(i);cloak_trim(i)
    for i in range(1,3):lower(i);boots(i)
    output()

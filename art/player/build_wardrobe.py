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

def scalp(group,style):
    shape=[(-.88,1),(-.45,1),(0,1),(.45,1),(.88,1),(1,.84),(1,0),(1,-.83),
           (.88,-1),(0,-1),(-.88,-1),(-1,-.83),(-1,0),(-1,.84)]
    dest=parts[group+"|head|dye"]
    rings=[]
    for layer,(w,d) in enumerate(((22.45,17.65),(22.65,17.95),(21.95,17.4),(17.8,13.8))):
        row=[]
        for x,z in shape:
            hem=(175.6-2.4*x+1.5*abs(x) if z>.85 else 170+3*z if z>0 else (165 if style in (6,9) else 168)+2*z)
            y=(hem,180.8,184.6,186.8)[layer]
            row.append((x*w*.01,y*.01,z*d*.01))
        rings.append(row)
    for low,high in zip(rings,rings[1:]):
        for k in range(len(shape)):
            j=(k+1)%len(shape)
            surface(dest,"hair",[low[k],low[j],high[j],high[k]],[(0,1),(1,1),(1,0),(0,0)])
    # Close the crown with an upward-facing cap. The ring begins with a flat
    # run, so surface() searches for a non-collinear fan triangle above.
    surface(dest,"hair",rings[-1],[(.5+.46*x,.5+.46*z) for x,z in shape])


def fine_hair(group,style):
    # Closed, tapered ribbons. Three parallel ridges give thin locks both
    # thickness and a highlight when seen side-on. Coordinates are centimetres.
    def strand(key,points,width,ink="dye",side=False):
        dest=parts[group+"|head|"+ink+"|"+key]
        rings=[]
        for i,(x,y,z) in enumerate(points):
            t=i/(len(points)-1)
            w=width*(.60+.40*math.sin(math.pi*t))*(1-.95*t**2.5)
            dz=max(.09,w*.21)
            ring=[]
            for u,v in ((-w,0),(0,-dz),(w,0),(0,dz)):
                offset=(v,0,u) if side else (u,0,v)
                ring.append(tuple(.01*(a+b) for a,b in zip((x,y,z),offset)))
            rings.append(ring)
        for n,(a,b) in enumerate(zip(rings,rings[1:])):
            for k in range(4):
                j=(k+1)%4
                # Choose winding by testing against the cross-section's centre.
                q=[a[k],a[j],b[j],b[k]]
                u=[q[1][i]-q[0][i] for i in range(3)];v=[q[2][i]-q[0][i] for i in range(3)]
                normal=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
                if sum(normal[i]*(a[k][i]-points[n][i]*.01) for i in range(3))<0:q.reverse()
                surface(dest,"hair",q,[(0,0),(1,0),(1,1),(0,1)])
    if style in (11,12,13):
        count=17 if style==11 else 13
        for i in range(count):
            x=(i-(count-1)/2)*(2.55 if style==11 else 3.25)
            if style==11:
                pts=[(x*.78,186.8,10),(x*.87,184.8,15.3),(x,181.5,19.4),
                     (x+(-2 if i%2 else 2),178.4,19.6),(x+(-3 if i%2 else 3),174.8,19.1)]
                strand("crop"+str(i),pts,2.35,"light" if i%5==0 else "dye")
            elif style==12:
                pts=[(x*.78,186,12),(x*.88,182.5,17),(x,178,19.5),(x+2,173.5,19.3)]
                strand("braidFringe"+str(i),pts,2.8,"light" if i%4==1 else "dye")
            else:
                curl=-1 if i%2 else 1
                pts=[(x*.77,185.7,13),(x*.85+curl,182.8,17.3),(x+curl*2.4,178,19.6),
                     (x-curl*2.2,173,19.2),(x+curl,169.5,18.4)]
                strand("curlFront"+str(i),pts,2.9,"light" if i%4==0 else "dye")
        if style==12:
            for i in range(10):
                y=178-i*4.0
                strand("sideBraid"+str(i),[(22.2,y+2,-4),(24.1,y,-7),(24.8,y-2,-10),(23.8,y-4,-13)],
                       3.0-i*.17,"light" if i%2 else "dye",True)
        elif style==13:
            for side in (-1,1):
                for i in range(7):
                    z=-13+i*4.3;x=side*(22+(i%2)*.7)
                    strand("curlSide"+str(side)+"_"+str(i),[(x,183,z),(x+side,178,z+1),
                           (x-side,173,z+2),(x+side,168,z+3)],2.8,"shade" if i%3==0 else "dye",True)
        return
    for i in range(9):
        x=(i-4)*4.7
        sweep=(1 if x>=0 else -1) if style in (6,8,10) else -1
        length=(11+abs(x)*.40 if style in (6,8,10) else 11+5*math.cos(i*.9))
        if style==9:length*=.50
        strand("fringe"+str(i),[(x*.77,185.7,13.7),(x*.85+sweep,183.6,17.9),
            (x+sweep*1.5,180,19.1),(x+sweep*3.0,177.6,19.6),(x+sweep*3.8,184.5-length,19.4)],
            3.1 if style in (5,9) else 3.8,("dye","dye","light","dye","shade")[i%5])
    for side in (-1,1):
        for i in range(7):
            z=-13+i*4.45
            length={5:16,6:36,7:20,8:26,9:12,10:31}.get(style,24)+3*math.sin(i*1.7)
            x=side*(22.5+(i%2)*.65)
            curl=(style in (6,10))
            strand("temple"+str(side)+"_"+str(i),[(x*.91,183.8,z),(x,179,z+.4),(x+side,174,z+1),
                (x+side*1.9,180-length*.64,z+(2.6 if curl else 1)),(x+side*(2.1 if curl else .9),180-length,z+(4 if curl else 1.5))],
                3.4,("dye","light","dye","shade")[i%4],True)
    if style in (6,10):
        # A second layer fills the nape under the bright fine strands.
        for i in range(7):
            x=(i-3)*5.6
            strand("under"+str(i),[(x*.85,183,-16),(x,174,-17.8),(x+1.8,164,-19.5),
                   (x-1,154,-20.9),(x+.8,146+2*math.cos(i*1.2),-21.3)],5.5,"shade" if i%3==0 else "dye")
    for i in range(11):
        x=(i-5)*3.85
        length={5:19,6:42,7:50,8:47,9:17,10:37}.get(style,30)+3.2*math.cos(i*1.2)
        wave=3.4 if style in (6,10) else .65
        pts=[(x*.86,185,-14.6),(x,180,-18.4),(x,173,-19.4)]
        if style==7: # High ponytail with a bound base and outward fall.
            pts=[(x*.46,187,-12),(x*.25,187,-19),(x*.29,181,-24),
                 (x*.47,166,-29),(x*.62,150,-30),(x*.66,185-length,-27)]
        elif style==8: # Two low falls form the twin tails.
            sign=-1 if i<5 else 1
            pts=[(x,182,-17.3),(sign*18+(x-sign*10)*.37,173,-20),
                 (sign*20+(x-sign*10)*.45,161,-22),(sign*21+(x-sign*10)*.60,150,-24),
                 (sign*21+(x-sign*10)*.55,185-length,-23)]
        else:
            pts.extend([(x+wave,181-length*.6,-21.3),(x-wave,185-length,-21.6)])
        strand("fall"+str(i),pts,3.8 if style==7 else 3.3,("shade","dye","light","dye")[i%4])
    if style==7:piece(group,"head",(0,184,-20),(10,5,7),"metal","gold",taper=.83)
    if style==10: # A woven circlet across the crown, with loose fine waves.
        for i in range(13):
            x=(i-6)*3.1
            piece(group,"head",(x,183.8+.7*math.cos(i),18.1),(4.6,3.0,2.1),"hair",
                  "light" if i%2 else "dye",taper=.72,lean=(-1)**i*26)

def hair(style):
    group="Hair"+str(style)
    def lock(c,s,ink="dye",t=.70,a=0,b=0,chain=None):
        # The scalp cap stays anchored. Independent locks and each complete braid
        # carry a secondary-motion group shared by their stitches and metal end.
        if chain is None: chain="lock_"+("_".join(str(v) for v in c))
        piece(group,"head",c,s,"hair",ink,t,a,b,chain)
    # One continuous fitted shell from the crown to the temples and nape.
    # The old cap was a solid cuboid embedded in the scalp at the hairline.
    scalp(group,style)
    if style>=5:
        fine_hair(group,style)
        return
    for side in (-1,1):
        lock((side*23.3,174,0),(3.1,14,22),"dye",.74,-side*3)
        lock((side*23.5,169,12.4),(3.8,16,7),"shade",.51,-side*5)
    if style in (1,2):
        d=1 if style==1 else -1
        for i,(x,y,length) in enumerate(((-15,179,13),(-7,180,16),(2,181,18),(11,183,16),(17,182,10))):
            lock((d*x,y,19.4+(i%2)*.7),(12,length,6.7),"light" if i in (1,3) else "dye",.42,-d*(16+i*2),d*6)
        if style==2:
            for x,y,z in ((-13,187,-4),(1,188,1),(12,186,-8)):
                lock((x,y,z),(15,12,19),"dye",.52,-28,-15)
    else:
        for side in (-1,1):
            lock((side*11,181,19.3),(15,12,5.8),"light",.48,side*26)
        if style==3:
            for side in (-1,1):
                for i in range(5):
                    lock((side*(25.4+(i%2)*1.4),162-i*4.6,1+i*1.5),(7.5-i*.6,6.8,8),
                         "light" if i%2 else "dye",.72,side*13,chain="braid"+str(side))
                piece(group,"head",(side*25.4,143,7),(5.5,2.1,5.5),"metal","gold",chain="braid"+str(side))
        else:
            lock((0,189,-6),(15,9,15),"shade")
            piece(group,"head",(0,192,-6),(15,2.2,15),"metal","gold")
            lock((1,197,-6),(21,12,19),"dye",.8,10,chain="bun")
            lock((-6,198,-1),(8,11,12),"light",.65,-17,chain="bun")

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
                lock=(u+v//9+2*(v//18))%15
                ink=188 if lock<3 else 222 if lock<8 else 250 if lock<10 and 5<v<48 else 233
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
    for i in range(1,14):hair(i)
    for i in range(1,4):top(i);glasses(i);cloak_trim(i)
    for i in range(1,3):lower(i);boots(i)
    output()

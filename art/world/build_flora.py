"""Bake editable, textured meadow models as glTF triangles, metre scale, +Y up."""
from pathlib import Path
import json
import math
import struct

DEST=Path(__file__).resolve().parents[2]/'assets/models/blocks'


class Plant:
    def __init__(self):
        self.position=[];self.normal=[];self.uv=[]

    def triangle(self,a,b,c):
        p,q,r=[v[0] for v in (a,b,c)]
        u=[q[i]-p[i] for i in range(3)];v=[r[i]-p[i] for i in range(3)]
        n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
        length=math.sqrt(sum(x*x for x in n))
        if length<1e-9:return
        for pos,uv in (a,b,c):
            self.position.append(pos);self.normal.append(tuple(x/length for x in n));self.uv.append(uv)

    def blade(self,origin,angle,length,rise,width,uv,curve=.14):
        # A longitudinal keel splits each blade into two curved surfaces.
        rows=[];dx,dz=math.cos(angle),math.sin(angle)
        for t,width_factor in ((0,.24),(.30,.88),(.66,1.),(1,.025)):
            reach=length*t**1.45;lift=rise*t+curve*math.sin(math.pi*t)
            x,y,z=origin;row=[]
            for k in (-1,0,1):
                off=k*width*width_factor
                p=(x+dx*reach-dz*off,y+lift+(1-abs(k))*width*.45*width_factor,z+dz*reach+dx*off)
                u,v0,u1,v1=uv
                row.append((p,(u+(u1-u)*(k+1)/2,v1+(v0-v1)*t)))
            rows.append(row)
        for a,b in zip(rows,rows[1:]):
            for k in range(2):self.triangle(a[k],a[k+1],b[k+1]);self.triangle(a[k],b[k+1],b[k])

    def stem(self,a,b,r,uv):
        rows=[[(x+r*math.cos(i*math.tau/5),y,z+r*math.sin(i*math.tau/5)) for i in range(5)] for x,y,z in (a,b)]
        for i in range(5):
            j=(i+1)%5;p,q=rows
            self.triangle((p[i],uv),(q[i],uv),(q[j],uv));self.triangle((p[i],uv),(q[j],uv),(p[j],uv))

    def write(self,name):
        chunks=[];views=[];access=[];offset=0
        for values,fmt in ((self.position,'3f'),(self.normal,'3f'),(self.uv,'2f')):
            data=b''.join(struct.pack('<'+fmt,*x) for x in values);chunks.append(data)
            views.append(dict(buffer=0,byteOffset=offset,byteLength=len(data),target=34962));offset+=len(data)
            access.append(dict(bufferView=len(views)-1,componentType=5126,count=len(values),type='VEC'+fmt[0]))
        access[0].update(min=list(map(min,zip(*self.position))),max=list(map(max,zip(*self.position))))
        gl=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(name=name,mesh=0)],
            meshes=[dict(primitives=[dict(attributes=dict(POSITION=0,NORMAL=1,TEXCOORD_0=2),material=0)])],
            images=[dict(uri='../../textures/world/tiles/'+name+'.png')],textures=[dict(source=0)],
            materials=[dict(name=name,doubleSided=True,alphaMode='MASK',alphaCutoff=.40,pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0))],
            buffers=[dict(byteLength=offset)],bufferViews=views,accessors=access)
        head=json.dumps(gl,separators=(',',':')).encode();head+=b' '*(-len(head)%4)
        (DEST/(name+'.glb')).write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(head)+offset,len(head),b'JSON')+head+struct.pack('<I4s',offset,b'BIN\0')+b''.join(chunks))


flower=Plant()
for i in range(3):
    a=i*2.399+.3;h=.62+.14*i
    base=(.045*math.cos(a),0,.045*math.sin(a));tip=(.24*math.cos(a),h,.24*math.sin(a))
    flower.stem(base,tip,.017,(.49,.86))
    for j in range(3):
        t=.16+j*.16
        flower.blade(tuple(base[k]+t*(tip[k]-base[k]) for k in range(3)),a+j*2.7,.24,.12,.078,(.30,.72,.39,.80),.06)
    for j in range(5):
        uv=(.15,.41,.23,.46) if i==1 else (.39,.105,.47,.163)
        # Wider lobes open around a raised cluster of pollen at the centre.
        flower.blade(tip,j*math.tau/5+a,.18,.022,.085,uv,.036)
    for j in range(7):
        angle=j*2.39996
        r=.027 if j else 0
        x,z=tip[0]+r*math.cos(angle),tip[2]+r*math.sin(angle)
        flower.stem((x,h,z),(x,h+.056-r*.44,z),.019,(.532,.168))
flower.write('wildflower')
fern=Plant()
for i in range(9):
    a=i*2.39996;dx,dz=math.cos(a),math.sin(a);length=.42+.24*(i%4)/3;h=.64+.29*(i%3)
    def axis(t):return (dx*length*t,h*t-.48*t*t,dz*length*t)
    for j in range(8):
        t=j/8
        fern.stem(axis(t),axis((j+1)/8),.013,(.49,.77))
        for side in (-1,1):
            x,y,z=axis(t+.035);b=a+side*.88;dc,ds=math.cos(b),math.sin(b)
            reach=.075+.17*math.sin(math.pi*(t+.095));w=.049
            base=((x,y,z),(.51,.56));tip=((x+reach*dc,y+.052,z+reach*ds),(.57,.49))
            mid=((x+.42*reach*dc,y+.060,z+.42*reach*ds),(.55,.52))
            for k in (-1,1):
                edge=((x+.44*reach*dc-k*w*ds,y+.029,z+.44*reach*ds+k*w*dc),(.50+k*.044,.53))
                fern.triangle(base,edge,mid);fern.triangle(mid,edge,tip)
fern.write('fern')
reeds=Plant()
for j in range(6):
    a=j*2.39996;x=.14*math.cos(a);z=.14*math.sin(a);h=.88+.19*(j%3)
    reeds.stem((x,0,z),(x+.035,h,z),.019,(.49,.7))
    reeds.stem((x+.035,h-.17,z),(x+.042,h+.025,z),.039,(.77,.24))
    reeds.blade((x,.09,z),a,.21,.56,.040,(.17,.22,.61,.91))
reeds.write('marsh_reed')
pond=Plant()
for j in range(9):
    pond.blade((.075*math.cos(j),0,.075*math.sin(j)),j*2.39996,.18+.065*(j%4),.64+.11*(j%3),.058,(.17,.19,.73,.92),.13)
pond.write('pondweed')

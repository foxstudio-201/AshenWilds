"""Tileable foundry surfaces painted at native texel resolution, with metric UVs."""
import math
import random
from mathutils import Vector
import bpy


def noise(x,y,period,seed):
    # A periodic value field with the same period on either side of the 128px sheet.
    def value(i,j):
        n=((i%period)*73856093^(j%period)*19349663^seed)*83492791
        return ((n^(n>>17))%65521)/65520
    u,v=x*period/128,y*period/128
    i,j=math.floor(u),math.floor(v)
    u-=i;v-=j;u=u*u*(3-2*u);v=v*v*(3-2*v)
    return ((1-u)*value(i,j)+u*value(i+1,j))*(1-v)+((1-u)*value(i,j+1)+u*value(i+1,j+1))*v


def mix(a,b,t):
    return tuple(round(v+(w-v)*max(0,min(1,t))) for v,w in zip(a,b))


def rusty_iron(x,y):
    p=noise(x,y,5,91);grain=noise(x,y,39,397)
    oxide=.58*p+.28*noise(x,y,11,62)+.14*grain
    c=mix((57,64,68),(105,112,112),.5*p+.5*noise(x,y,9,444))
    if oxide>.555:
        ox=mix((60,49,43),(144,74,42),(oxide-.555)*5+grain*.25)
        c=mix(c,ox,(oxide-.555)*27)
    pit=round((grain-.5)*15)+(3 if noise(x,y,76,33)>.84 else 0)
    # Fine rolled scratches and narrow rust runs under weathered pits.
    if noise(x,(y*8)%128,27,813)>.79 and grain<.49:pit+=9
    streak=noise((x*5)%128,y,10,879)
    if streak>.81 and oxide>.48:c=mix(c,(110,68,47),min(.64,(streak-.81)*5))
    if grain>.80 and oxide>.55:pit-=15
    return tuple(max(0,min(255,v+pit)) for v in c)


def stone_surface():
    marks={};rng=random.Random(9582)
    def fissure(x,y,dx,dy,count,branch):
        for step in range(count):
            i,j=round(x)%128,round(y)%128
            marks[i,j]=-30 if branch else -47
            marks.setdefault(((i+1)%128,j),10)
            if not branch and step in (8,20):fissure(x,y,-.72*dy,.8*dx,7+rng.randrange(8),True)
            x+=dx+rng.uniform(-.65,.65);y+=dy+rng.uniform(-.64,.64)
    for x,y,dx,dy,n in [(9,13,.76,.79,31),(70,4,-.36,1,20),(52,100,.92,-.52,32),(108,55,-.20,1,18)]:
        fissure(x,y,dx,dy,n,False)
    def color(x,y):
        large=noise(x,y,5,235);medium=noise(x,y,12,117);grain=noise(x,y,47,29)
        c=mix((60,65,73),(117,122,119),large*.59+medium*.41)
        v=round((grain-.5)*18)+marks.get((x,y),0)
        if grain>.79 and medium>.55:v+=14
        return tuple(max(0,min(255,t+v)) for t in c)
    return color


def metric_uv(objects):
    """Split at tile boundaries so Blender and the clamped game atlas use the same 128px/block."""
    for obj in objects:
        old=obj.data;verts=[];polys=[];uv=[]
        def clip(poly,axis,value,sign):
            result=[]
            for a,b in zip(poly,poly[1:]+poly[:1]):
                da=(a[axis]-value)*sign;db=(b[axis]-value)*sign
                if da>=0:result.append(a)
                if (da<0<db) or (db<0<da):
                    t=da/(da-db)
                    result.append((a[0].lerp(b[0],t),a[1]+(b[1]-a[1])*t,a[2]+(b[2]-a[2])*t))
            return result
        for face in old.polygons:
            pp=[old.vertices[i].co.copy() for i in face.vertices]
            normal=face.normal.normalized()
            if normal.length<.9:continue
            up=Vector((0,0,1)) if abs(normal.z)<.85 else Vector((0,1,0))
            uaxis=up.cross(normal).normalized();vaxis=normal.cross(uaxis)
            poly=[(p,p.dot(uaxis)+.317,p.dot(vaxis)+.143) for p in pp]
            for u in range(math.floor(min(v[1] for v in poly)),math.ceil(max(v[1] for v in poly))):
                for v in range(math.floor(min(q[2] for q in poly)),math.ceil(max(q[2] for q in poly))):
                    cut=poly
                    for axis,edge,sign in ((1,u,1),(1,u+1,-1),(2,v,1),(2,v+1,-1)):cut=clip(cut,axis,edge,sign)
                    if len(cut)<3:continue
                    polys.append(tuple(range(len(verts),len(verts)+len(cut))))
                    for pos,a,b in cut:verts.append(pos);uv.append((a-u,b-v))
        mesh=bpy.data.meshes.new(old.name+" • 128");mesh.from_pydata(verts,[],polys);mesh.update()
        layer=mesh.uv_layers.new(name="128 px per block")
        for loop in mesh.loops:layer.data[loop.index].uv=uv[loop.vertex_index]
        for mat in old.materials:mesh.materials.append(mat)
        obj.data=mesh;bpy.data.meshes.remove(old)

from pathlib import Path
from math import sin,cos,pi
from random import Random
import json
import bpy
import numpy as np
from mathutils import Matrix,Quaternion,Vector

root=Path(__file__).resolve().parents[2]
art=root/"art/world"
tiles=root/"assets/textures/world/tiles"
blends=art/"blend/desert"
blends.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
images={}
def tile(name,source=None):
    if source:
        original=bpy.data.images.load(str(source))
        w,h=original.size
        data=np.empty(w*h*4,dtype=np.float32)
        original.pixels.foreach_get(data)
        pix=data.reshape(h,w,4)[np.arange(128)[:,None]*h//128,np.arange(128)*w//128]
        result=bpy.data.images.new(name,128,128,alpha=True)
        result.pixels.foreach_set(pix.ravel())
        result.filepath_raw=str(tiles/(name+".png"))
        result.file_format='PNG'
        result.save()
        bpy.data.images.remove(original)
        bpy.data.images.remove(result)
    image=bpy.data.images.load(str(tiles/(name+".png")))
    image.name=name
    image.pack()
    images[name]=image

tile("desert_flower",root/"assets/textures/world/foliage/Cactus/Cacti_Flower.png")
tile("desert_fruit",root/"assets/textures/world/foliage/Shared/Resources/Ingredients/Pink_Fruit_Texture.png")
tile("desert_stick",art/"desert/Stick_Texture.png")
tile("river_sand")
vertices=[];faces=[];uvs=[]
def face(points,uv):
    start=len(vertices)
    vertices.extend(points);faces.append(tuple(range(start,len(vertices))));uvs.append(uv)
def quad(points,region):
    u,v,w,h=region
    face(points,[(u,v),(u+w,v),(u+w,v+h),(u,v+h)])
def tube(a,b,r,s,region=(.02,.42,.09,.53)):
    a,b=Vector(a),Vector(b)
    axis=(b-a).normalized()
    side=axis.cross(Vector((1,0,0)) if abs(axis.x)<.8 else Vector((0,1,0))).normalized()
    up=axis.cross(side)
    ends=[[center+rad*(side*cos(k*pi/2)+up*sin(k*pi/2)) for k in range(4)] for center,rad in ((a,r),(b,s))]
    for k in range(4):quad([ends[0][k],ends[0][(k+1)%4],ends[1][(k+1)%4],ends[1][k]],region)
    quad(ends[0][::-1],region);quad(ends[1],region)
def export(name,tex):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(vertices,[],faces);mesh.update()
    uv=mesh.uv_layers.new(name="Pixel UV")
    for poly,coords in zip(mesh.polygons,uvs):
        for index,point in zip(poly.loop_indices,coords):uv.data[index].uv=point
    obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj)
    mat=bpy.data.materials.new(name);mat.use_nodes=True
    mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 1.
    node=mat.node_tree.nodes.new("ShaderNodeTexImage");node.image=images[tex];node.interpolation="Closest"
    mat.node_tree.links.new(node.outputs["Color"],mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    mesh.materials.append(mat)
    bpy.context.view_layer.objects.active=obj;obj.select_set(True)
    for area in bpy.context.screen.areas:
        if area.type=="VIEW_3D":
            area.spaces.active.region_3d.view_location=(0,0,.36)
            area.spaces.active.region_3d.view_distance=2.2
            area.spaces.active.shading.color_type="TEXTURE"
    bpy.ops.wm.save_as_mainfile(filepath=str(blends/(name+".blend")),compress=True)
    bpy.ops.export_scene.gltf(filepath=str(root/"assets/models/blocks"/(name+".glb")),export_format="GLB",use_selection=True)
    bpy.data.objects.remove(obj,do_unlink=True)
    vertices.clear();faces.clear();uvs.clear()

def blossom():
    for tier in range(2):
        for k in range(7):
            a=(k+tier*.5)*2*pi/7
            r=Vector((cos(a),sin(a),0)); t=Vector((-sin(a),cos(a),0))
            base=Vector((0,0,.02+tier*.028)); length=.265-tier*.09
            tip=base+r*length+Vector((0,0,.11+tier*.045))
            middle=base+r*(length*.57)+Vector((0,0,.035))
            rim=[base,middle-t*.071,tip-t*.028,tip+t*.028,middle+t*.071]
            upper=middle+Vector((0,0,.055))
            u=(10+k%3)/76;v=.67+tier*.04
            for j,p in enumerate(rim):
                face([p,rim[(j+1)%5],upper],[(u,v),(u+.012,v+.018),(u,v+.046)])
                face([upper,rim[(j+1)%5],p],[(u,v+.046),(u+.012,v+.018),(u,v)])
    tube((0,0,0),(0,0,.13),.068,.057,(.475,.70,.016,.065))
blossom();export("desert_blossom","desert_flower")
for x,y,z,size in ((0,0,0,1),(.14,.06,0,.72)):
    rings=[(0,.05),(.07,.125),(.20,.14),(.30,.09),(.32,.05)]
    for (za,r),(zb,s) in zip(rings,rings[1:]):
        for k in range(8):
            points=[(x+rr*size*cos(i*pi/4),y+rr*size*sin(i*pi/4),z+zz*size) for zz,rr,i in ((za,r,k),(za,r,k+1),(zb,s,k+1),(zb,s,k))]
            quad(points,(.018+k%3*.09,.56,.12,.36))
    tube((x,y,z+.31*size),(x,y,z+.345*size),.056*size,.034*size,(.61,.69,.03,.07))
export("prickly_pear","desert_fruit")

rng=Random(3149)
for i in range(24):
    angle=i*2.39996
    elev=rng.uniform(-.9,.92)
    radial=Vector((cos(angle)*cos(elev),sin(angle)*cos(elev),sin(elev)))
    tangent=Vector((-sin(angle),cos(angle),0))
    center=Vector((0,0,.4))
    a=center-radial*.16
    b=center+radial*rng.uniform(.18,.29)+tangent*rng.uniform(-.09,.09)
    c=center+radial*rng.uniform(.34,.4)+tangent*.08
    d=c+tangent*.12-radial*.05
    tube(a,b,.019,.014);tube(b,c,.015,.011);tube(c,d,.011,.006)
    tube(b,b+radial*.08-tangent*.16,.012,.006)
base=min(v.z for v in vertices)
vertices[:]=[(v.x,v.y,v.z-base) for v in vertices]
export("tumbleweed","desert_stick")

def read_node(node,parent):
    p=node["position"];q=node["orientation"];shape=node["shape"]
    transform=parent@Matrix.Translation(Vector(tuple(p[k] for k in "xyz")))@Quaternion(tuple(q[k] for k in "wxyz")).normalized().to_matrix().to_4x4()
    if shape["type"]=="box":
        size=shape["settings"]["size"];off=shape["offset"]
        vs=[transform@Vector(tuple(off[k]+s*size[k]*shape["stretch"][k]*.5 for k,s in zip("xyz",(x,y,z)))) for z in (-1,1) for y in (-1,1) for x in (-1,1)]
        for label,ix,a,b in [('front',(4,5,7,6),'x','y'),('back',(1,0,2,3),'x','y'),('top',(6,7,3,2),'x','z'),('bottom',(0,1,5,4),'x','z'),('left',(0,4,6,2),'z','y'),('right',(5,1,3,7),'z','y')]:
            layout=shape["textureLayout"][label];pts=[]
            turns=layout["angle"]//90
            width,height=(size[b],size[a]) if turns%2 else (size[a],size[b])
            for u,v in ((0,1),(1,1),(1,0),(0,0)):
                if layout['mirror']['x']:u=1-u
                if layout['mirror']['y']:v=1-v
                for _ in range(turns):u,v=1-v,u
                pts.append(((layout['offset']['x']+u*(width-.2)+.1)/32,1-(layout['offset']['y']+v*(height-.2)+.1)/32))
            face([vs[i] for i in ix],pts)
    for child in node.get("children",[]):read_node(child,transform)
for n in json.loads((art/"desert/Stick.blockymodel").read_text())["nodes"]:read_node(n,Matrix.Identity(4))
bounds=[(min(p[i] for p in vertices),max(p[i] for p in vertices)) for i in range(3)]
scale=.87/(bounds[2][1]-bounds[2][0])
vertices[:]=[((p.x-sum(bounds[0])/2)*scale,(p.y-sum(bounds[1])/2)*scale,(p.z-bounds[2][0])*scale) for p in vertices]
export("foraged_stick","desert_stick")
v=[(x,y,z) for z in (0,.5) for y in (-.5,.5) for x in (-.5,.5)]
for indices in ((0,2,3,1),(4,5,7,6),(0,1,5,4),(1,3,7,5),(3,2,6,7),(2,0,4,6)):
    quad([v[i] for i in indices],(0,0,1,1 if indices[0] in (0,4) and indices[1] in (2,5) else .5))
export("dune_slab","river_sand")

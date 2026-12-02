"""Run with Blender 5.3 in background. Build the source, exports and portrait."""
import math
import sys
from pathlib import Path
import bpy
from mathutils import Vector
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from paint import paint, KINDS, COLS, ROWS
from motion import animate, reverse_cycle, TIMINGS

PROJECT=HERE.parents[1]
EXPORT=HERE/"exports"
EXPORT.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene
sc.unit_settings.system="METRIC"
sc.unit_settings.scale_length=.01  # mesh coordinates are centimetres, including bone lengths
sc.render.fps=30
arm=bpy.data.armatures.new("Wayfarer Skeleton")
rig=bpy.data.objects.new("Armature",arm)
sc.collection.objects.link(rig)
bpy.context.view_layer.objects.active=rig
rig.select_set(True)
rig.show_in_front=True
arm.display_type="STICK"
bpy.ops.object.mode_set(mode="EDIT")
def bone(name, a, b, parent=None):
    e=arm.edit_bones.new(name); e.head=a; e.tail=b
    if parent: e.parent=arm.edit_bones[parent]
bone("root",(0,0,0),(0,0,9))
bone("pelvis",(0,0,86),(0,0,99),"root")
bone("spine_01",(0,0,99),(0,0,115),"pelvis")
bone("spine_02",(0,0,115),(0,0,135),"spine_01")
bone("neck",(0,0,135),(0,0,143),"spine_02")
bone("head",(0,0,143),(0,0,183),"neck")
bone("jaw",(0,-11,151),(0,-13,145),"head")
bone("mouth_inner",(0,-17.2,151.4),(0,-17.2,153.4),"head")
for side,s in (("L",1),("R",-1)):
    def b(n,a,c,p):
        bone(n+"."+side,(s*a[0],*a[1:]),(s*c[0],*c[1:]),p if p in ("head","pelvis","spine_02") else p+"."+side)
    b("eye",(10,-16,163),(10,-20,163),"head")
    b("lid",(10,-20.55,167.5),(10,-20.55,170.5),"head")
    b("lip_corner",(4.3,-17.8,151),(5.8,-17.8,151),"head")
    b("brow",(10,-16,169),(10,-16,172),"head")
    # Shoulder, elbow and wrist share a neutral axis. Digit bones remain in the
    # rig for compatibility with existing poses, while the game mesh uses mittens.
    b("clavicle",(3,0,132),(25.7,0,132),"spine_02")
    b("upperarm",(25.7,0,132),(25.7,0,108),"clavicle")
    b("forearm",(25.7,0,108),(25.7,0,86),"upperarm")
    b("hand",(25.7,0,86),(25.7,0,79),"forearm")
    for i,d in enumerate(["index","middle","ring","pinky"]):
        y=-4.0+2.65*i
        b(d,(25.7,y,80),(25.7,y,74+(i==3)*1.4),"hand")
    b("thumb",(24,-4.2,85),(23.5,-6.5,79.5),"hand")
    b("thigh",(10,0,88),(11,0,46),"pelvis")
    b("shin",(11,0,46),(11,0,9),"thigh")
    b("foot",(11,0,9),(11,-9,5),"shin")
    b("ball",(11,-9,5),(11,-15,4),"foot")
bpy.ops.object.mode_set(mode="OBJECT")

paint(HERE/"Wayfarer_Albedo.png")
img=bpy.data.images.load(str(HERE/"Wayfarer_Albedo.png"))
mat=bpy.data.materials.new("M_Wayfarer"); mat.use_nodes=True
bsdf=mat.node_tree.nodes.get("Principled BSDF")
bsdf.inputs["Roughness"].default_value=.82
tex=mat.node_tree.nodes.new("ShaderNodeTexImage"); tex.image=img; tex.interpolation="Closest"
mat.node_tree.links.new(tex.outputs["Color"],bsdf.inputs["Base Color"])
verts=[]; polys=[]; groups={}; face_uv=[]
def piece(joint,center,size,swatch,lower=1.0,corner=.9,front=None):
    """Chamfered rectangular limb. A tiny top and bottom bevel catches the rim light."""
    x,y,z=center; w,d,h=size; start=len(verts)
    edge=min(.65,h*.095,w*.06,d*.06)
    for dz,taper,inset in [(-h/2,lower,edge),(-h/2+edge,lower,0),(h/2-edge,1,0),(h/2,1,edge)]:
        a=w*taper/2-inset; b=d*taper/2-inset; c=min(corner,a*.28,b*.28)
        for vx,vy in ((-a+c,-b),(a-c,-b),(a,-b+c),(a,b-c),(a-c,b),(-a+c,b),(-a,b-c),(-a,-b+c)):
            verts.append((x+vx,y+vy,z+dz))
    groups.setdefault(joint,[]).extend(range(start,len(verts)))
    def face(indices, tile, uvs):
        polys.append(tuple(start+i for i in indices))
        idx=KINDS.index(tile)
        face_uv.append([((idx%COLS+.025+.95*u)/COLS,1-(idx//COLS+.975-.95*v)/ROWS) for u,v in uvs])
    for j in range(3):
        for k in range(8):
            n=(k+1)%8
            face((8*j+k,8*j+n,8*j+8+n,8*j+8+k),front if k==0 and front else swatch,[(0,0),(1,0),(1,1),(0,1)])
    for top in (False,True):
        ids=list(range(24,32)) if top else list(reversed(range(8)))
        face(ids,swatch,[(.5+(verts[start+i][0]-x)/w,.5+(verts[start+i][1]-y)/d) for i in ids])

piece("pelvis",(0,.3,90),(34,21,16),"shorts",.95,2)
piece("spine_01",(0,0,106),(33,21,25),"skin",.92,1.8,"belly")
piece("spine_02",(0,.1,125),(40,23,24),"skin",.84,1.9,"chest")
piece("neck",(0,0,139),(17,16,12),"neck",.96,1.5)
piece("head",(0,0,161.8),(43,33,43.6),"scalp",.97,1.5,"face")
piece("head",(0,-16.9,157.7),(5.3,1.15,5),"nose",1.05,.55)
piece("jaw",(0,-16.75,150.5),(11.5,1.45,2.2),"lip",.82,.45)
piece("jaw",(0,-17.48,151.1),(7.6,.3,.65),"umber",1,.1)
# The inner mouth stretches between the upper lip and the descending jaw.
piece("mouth_inner",(0,-17.2,151.05),(7.5,.42,.7),"umber",.88,.15)
piece("pelvis",(0,0,96),(34,21.8,4.5),"waist",1,1)
piece("pelvis",(0,-11.3,96),(6.8,1.5,4.8),"gold",1,.4)
piece("pelvis",(0,-12.1,96),(4,.5,2.75),"enamel",1,.2)
for side,s in (("L",1),("R",-1)):
    def part(j,x,y,z,w,d,h,t,l=1,c=.85,front=None):
        piece(j if j in ("head","pelvis") else j+"."+side,(s*x,y,z),(w,d,h),t,l,c,front)
    part("head",22,0,158.8,4.8,7.5,10.3,"skin",.88,.8,"ear")
    part("head",22,-3.8,159,2.4,1.4,5.5,"ear")
    part("brow",10,-16.72,169.5,13.1,.28,2.9,"brow")
    part("head",10,-16.69,163.3,12.5,.22,8.7,"umber",.90,.8)
    part("head",10,-16.82,162.9,11.7,.20,7.3,"white",.93,.8)
    # The lid folds into the forehead when open and swings over the entire iris.
    part("lid",10,-16.20,167.5,13.1,.35,.62,"skin",1,.22)
    part("lid",10,-16.40,167.48,12.5,.18,.70,"brow",1,.15)
    part("lip_corner",4.45,-16.84,151.12,2.8,.18,.82,"lip",1,.15)
    part("eye",9.2,-16.90,163,6.25,.20,7.0,"iris",.96,.65)
    part("eye",9.0,-17.02,163.3,3.3,.12,4.9,"pupil")
    part("eye",9.7,-17.10,165.2,1.85,.08,1.7,"glint")
    part("upperarm",25.7,0,120.4,11.5,14,24.8,"shoulder",.86)
    part("forearm",25.7,0,97,9.8,12.0,23,"skin",.73,1.0)
    # One broad, squared palm joins the cuff cleanly; no separate fingers or nails.
    part("hand",25.7,0,80.7,8.6,12.2,12.2,"hand",.94,1.05)
    part("thigh",10,0,70.1,18,20,36.7,"shorts",.90,1.2,"pocket")
    part("thigh",10,0,52.8,16.5,18.4,3.6,"hem",1,1)
    part("thigh",10.6,0,49.4,14.5,15.1,7.8,"knee",.94,1.15)
    part("shin",11,0,27.2,13.7,15.3,37.8,"leg",.8,1.25)
    # A single boot-shaped block keeps the front edge square and finger/toe-free.
    part("foot",11,-3.0,7.0,16.8,22.5,13.0,"foot",1.02,1.5)
    for x in (8,15):
        part("pelvis",x,-10.7,96,2,2.4,5.4,"leather")
mesh=bpy.data.meshes.new("Wayfarer UV Skin"); mesh.from_pydata(verts,[],polys); mesh.update()
char=bpy.data.objects.new("Wayfarer",mesh); sc.collection.objects.link(char)
mesh.materials.append(mat)
uv=mesh.uv_layers.new(name="Atlas")
for poly,coords in zip(mesh.polygons,face_uv):
    for loop,st in zip(poly.loop_indices,coords): uv.data[loop].uv=st
for g,ids in groups.items(): char.vertex_groups.new(name=g).add(ids,1.0,"REPLACE")
char.parent=rig; mod=char.modifiers.new("Wayfarer rig","ARMATURE"); mod.object=rig
acts = {}
for name in TIMINGS:
    if name.endswith("Forward"):
        acts[name] = reverse_cycle(acts[name.replace("Forward", "Backward")], name)
    else:
        acts[name] = animate(rig, name)
def active(name):
    rig.animation_data.action=acts[name]
    rig.animation_data.action_slot=acts[name].slots[0]
    sc.frame_start=1; sc.frame_end=TIMINGS[name]+1; sc.frame_set(1)
active("Idle")
def select_assets():
    bpy.ops.object.select_all(action="DESELECT")
    char.select_set(True); rig.select_set(True)
    bpy.context.view_layer.objects.active=rig
from export_native import export_native, export_fbx
# Studio setup is outside the armature hierarchy and excluded from game exports.
def aim(obj,target):
    obj.rotation_euler=(Vector(target)-obj.location).to_track_quat('-Z','Y').to_euler()
def area(name,p,energy,color,size):
    light=bpy.data.lights.new(name,'AREA'); light.energy=energy; light.color=color; light.shape='DISK'; light.size=size
    o=bpy.data.objects.new(name,light); sc.collection.objects.link(o); o.location=p; aim(o,(0,0,98))
sc.world=bpy.data.worlds.new("Twilight studio"); sc.world.use_nodes=True
sc.world.node_tree.nodes["Background"].inputs[0].default_value=(.22,.27,.34,1)
sc.world.node_tree.nodes["Background"].inputs[1].default_value=.48
area("Warm softbox",(-145,-195,270),900000,(1,.86,.72),160)
area("Cool fill",(160,-140,175),430000,(.69,.82,1),135)
area("Rim",(50,115,228),1200000,(1,.80,.51),110)
bpy.ops.mesh.primitive_plane_add(size=22000,location=(0,0,-.12))
floor=bpy.context.object; floor.name="Studio floor"
floor_mat=bpy.data.materials.new("Slate"); floor_mat.diffuse_color=(.045,.064,.076,1); floor.data.materials.append(floor_mat)
bpy.ops.object.camera_add(location=(110,-500,168)); cam=bpy.context.object; aim(cam,(0,0,94))
cam.data.type='ORTHO'; cam.data.ortho_scale=207; cam.data.clip_end=5000; sc.camera=cam
sc.render.engine='CYCLES'; sc.cycles.samples=10; sc.cycles.use_denoising=True
sc.render.resolution_x=572; sc.render.resolution_y=680; sc.render.resolution_percentage=100
select_assets(); char.select_set(False); rig.show_in_front=False
for screen in bpy.data.screens:
    for a in screen.areas:
        if a.type=='VIEW_3D':
            a.spaces.active.region_3d.view_rotation=cam.rotation_euler.to_quaternion()
            a.spaces.active.region_3d.view_distance=335
            a.spaces.active.region_3d.view_location=(0,0,96)
            a.spaces.active.clip_end=5000
            a.spaces.active.shading.color_type='TEXTURE'
from ik_controls import install_ik
install_ik(rig)
from character_features import install
from face_pixels import write_atlas
write_atlas(HERE/"Wayfarer_Face.png")
install(rig,HERE/"Wayfarer_Face.png")
export_native(PROJECT/"assets/models/player.glb")
export_fbx(EXPORT)
img.pack(); img.filepath="//Wayfarer_Albedo.png"
sc.render.filepath="//Wayfarer_Portrait.png"
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(HERE/"Wayfarer.blend"))
bpy.ops.render.render(write_still=True)

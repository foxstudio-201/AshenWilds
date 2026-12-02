"""Author a windfallen oak branch, buttress root and block impact animation in Blender."""
from pathlib import Path
from mathutils import Vector
from math import radians
import bpy

base=Path(__file__).resolve().parents[2]
models=base/'assets/models/blocks'
bpy.ops.wm.read_factory_settings(use_empty=True)
mat=bpy.data.materials.new('Oak bark');mat.use_nodes=True
mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 1.
tex=mat.node_tree.nodes.new('ShaderNodeTexImage')
tex.image=bpy.data.images.load(str(base/'assets/textures/world/tiles/bark.png'))
mat.node_tree.links.new(tex.outputs['Color'],mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'])

def timber(name,segments):
    vertices=[];faces=[]
    for a,b,r,s in segments:
        a,b=Vector(a),Vector(b)
        axis=(b-a).normalized()
        side=Vector((0,1,0)) if abs(axis.y)<.85 else Vector((1,0,0))
        u=axis.cross(side).normalized();v=axis.cross(u).normalized()
        i=len(vertices)
        for center,radius in ((a,r),(b,s)):
            for p,q in ((-1,-1),(1,-1),(1,1),(-1,1)):
                vertices.append(center+(u*p+v*q)*radius)
        faces.extend([[i+3,i+2,i+1,i],[i+4,i+5,i+6,i+7]])
        for n in range(4):faces.append([i+n,i+(n+1)%4,i+4+(n+1)%4,i+4+n])
    mesh=bpy.data.meshes.new(name);mesh.from_pydata(vertices,[],faces);mesh.update()
    uv=mesh.uv_layers.new(name='Bark')
    for f in mesh.polygons:
        for i,j in enumerate(f.loop_indices):uv.data[j].uv=((0,0),(1,0),(1,1),(0,1))[i]
    obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj);mesh.materials.append(mat)
    bpy.ops.object.select_all(action='DESELECT');obj.select_set(True);bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.gltf(filepath=str(models/(name+'.glb')),use_selection=True,export_format='GLB')
    return obj

branch=timber('oak_bough', [((-.50,0,.14),(.47,0,.81),.16,.10),((.02,0,.49),(.32,.27,.85),.10,.046),((.31,.26,.83),(.41,.34,.94),.047,.026)])
root=timber('buttress_root',[((-.44,0,.72),(-.13,0,.29),.16,.17),((-.14,0,.29),(.46,0,.075),.17,.064),((.04,0,.19),(.33,.27,.055),.10,.046)])
root.location.y=2
bpy.ops.mesh.primitive_cube_add(size=1,location=(0,-2,.5))
block=bpy.context.object;block.name='Block impact reference'
# Angular recoil and translation on each authored contact. Y up in the exported engine data.
scene=bpy.context.scene;scene.render.fps=60
for f,x,z,rx,ry in [(0,0,0,0,0),(3,-.026,-.010,-3.2,2.4),(7,.016,.006,2.1,-1.3),(12,-.009,0,-1.1,.7),(18,.004,0,.42,-.38),(24,0,0,0,0)]:
    block.location=(x,-2,.5+z);block.rotation_euler=(radians(rx),radians(ry),0)
    block.keyframe_insert(data_path='location',frame=f);block.keyframe_insert(data_path='rotation_euler',frame=f)
block.animation_data.action.name='Block impact';scene.frame_start=0;scene.frame_end=24
samples=[]
for f in range(25):
    scene.frame_set(f);samples.append((block.location.x,block.location.z-.5,block.rotation_euler.x,block.rotation_euler.y))
(models/'block_impact.motion').write_text(''.join(' '.join(f'{v:.7f}' for v in s)+'\n' for s in samples))
scene.frame_set(0);bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(base/'art/world/Oak and block impact.blend'))

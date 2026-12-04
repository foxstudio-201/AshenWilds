"""Fit the revised source head to an existing Wayfarer rig, or update the editable base."""
import sys
from pathlib import Path
import bpy
import bmesh
from mathutils import Matrix,Vector
from mathutils.bvhtree import BVHTree

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
from pixel_body import body_uv
from pixel_hair import base,cut,ears,tone,STYLE_COUNT
from hair_mesh import replace_mesh,split_tied_sections,add_hair_colliders,add_original_hair_base
from hair_layers import rig_hair_layers

mode,male,output=sys.argv[sys.argv.index("--")+1:]
scene=bpy.context.scene
if bpy.context.object and bpy.context.object.mode!='OBJECT':bpy.ops.object.mode_set(mode='OBJECT')
deps=bpy.context.evaluated_depsgraph_get()
rig=bpy.data.objects.get('Armature')
def image(path):
    img=bpy.data.images.load(str(here/path),check_existing=False)
    img.pack()
    return img
def material(name,img):
    m=bpy.data.materials.new(name);m.use_nodes=True
    t=m.node_tree.nodes.new('ShaderNodeTexImage');t.image=img;t.interpolation='Closest'
    bs=m.node_tree.nodes.get('Principled BSDF');bs.inputs['Roughness'].default_value=1
    m.node_tree.links.new(t.outputs['Color'],bs.inputs['Base Color'])
    return m
skin_image=image('Wayfarer_Albedo.png')
skin=material('Skin 32px',skin_image)
def hair_materials():
    mats=[]
    for val in (172,183,195,205,213,225,238,251):
        m=bpy.data.materials.new('Hair pixel '+str(val))
        rgb=tuple(((ch*val/255/255+.055)/1.055)**2.4 for ch in (68,46,48))
        m.diffuse_color=(*rgb,1);m.use_nodes=True
        node=m.node_tree.nodes['Principled BSDF'];node.inputs['Base Color'].default_value=(*rgb,1);node.inputs['Roughness'].default_value=1
        mats.append(m)
    return mats
def style_object(name,points,faces,collection,scale):
    mesh=bpy.data.meshes.new(name);mesh.from_pydata([tuple(i*scale for i in p) for p in points],[],faces);mesh.update()
    obj=bpy.data.objects.new(name,mesh);collection.objects.link(obj)
    return obj
def hair_colors(obj,local_points,mats):
    obj.data.materials.clear()
    for m in mats:obj.data.materials.append(m)
    for p in obj.data.polygons:p.material_index=tone(p.vertices,local_points)
def styles():
    col=bpy.data.collections.new("Pixel hair and ears");scene.collection.children.link(col)
    palette=hair_materials()
    if rig:
        for prop,limit in [('Hair',STYLE_COUNT),('Ears',4)]:
            rig[prop]=1 if prop=='Hair' else 0;rig.id_properties_ui(prop).update(min=0,max=limit)
    def bind_style(obj,prop,value):
        if not rig:
            obj.hide_set(value!=1);obj.hide_render=value!=1;return
        obj.parent=rig;obj.vertex_groups.new(name='head').add(list(range(len(obj.data.vertices))),1,'REPLACE')
        obj.modifiers.new('Head','ARMATURE').object=rig
        for key in ('hide_viewport','hide_render'):
            drv=obj.driver_add(key).driver;var=drv.variables.new();var.name='style';var.targets[0].id=rig;var.targets[0].data_path='["'+prop+'"]'
            drv.expression='style != '+str(value)
    for i in range(1,STYLE_COUNT+1):
        pts,faces=cut(i)
        if not rig and i==1:
            obj=bpy.data.objects.get('toc_mau')
            if obj:
                replace_mesh(obj,i,1,palette);obj.hide_set(False);obj.hide_render=False;continue
        obj=style_object('Hair %02d'%i,pts,faces,col,100 if rig else 1)
        hair_colors(obj,pts,palette);bind_style(obj,'Hair',i)
        split_tied_sections(obj,i,100 if rig else 1,palette)
    add_original_hair_base(rig)
    if rig:
        add_hair_colliders(rig)
        rig_hair_layers(rig)
        for i,name in enumerate(ears[1:],1):
            geom=base[name];obj=style_object(name,geom['points'],geom['faces'],col,100)
            obj.data.materials.append(skin);body_uv(obj.data,'tai',Matrix.Identity(4));bind_style(obj,'Ears',i)
        for obj in rig.children:
            if str(obj.get('source_part','')).lower()!='tai':continue
            # Gender is already controlled by this object's visibility drivers.
            for fc in obj.animation_data.drivers if obj.animation_data else []:
                if fc.data_path not in ('hide_viewport','hide_render'):continue
                var=fc.driver.variables.new();var.name='ear_style';var.targets[0].id=rig;var.targets[0].data_path='["Ears"]'
                fc.driver.expression='('+fc.driver.expression+') or ear_style != 0'
def head_sources():
    required=['dau','Co',*ears,'toc_mau']
    with bpy.data.libraries.load(male) as (avail,load):
        load.objects=required[:]
    for key,obj in zip(required,load.objects):
        assert obj is not None,key
        old=next((o for o in scene.objects if o.name.lower()==('head' if key=='dau' else key.lower())),None)
        if old:bpy.data.objects.remove(old,do_unlink=True)
        scene.collection.objects.link(obj);obj.name='head' if key=='dau' else key
        obj.hide_set(key in ears[1:]);obj.hide_render=key in ears[1:]
    bpy.context.view_layer.update()
def update_rig():
    face=next(o for o in rig.children if 'Pixel face' in o.name)
    # Restore neutral source matrices before fitting sprites and writing skin UVs.
    prev=rig.data.pose_position;rig.data.pose_position='REST';bpy.context.view_layer.update()
    with bpy.data.libraries.load(male) as (avail,src):
        names=['dau','Co','Tai','Than_tren'];src.objects=names[:]
    for key,source in zip(names,src.objects):
        scene.collection.objects.link(source);source.hide_set(False);bpy.context.view_layer.update()
        ev=source.evaluated_get(deps)
        template=bpy.data.meshes.new_from_object(ev,depsgraph=deps);template.transform(Matrix.Scale(100,4)@ev.matrix_world)
        for obj in list(rig.children):
            part=str(obj.get('source_part','')).lower()
            if part=='head':part='dau'
            if part!=key.lower() or (part=='than_tren' and obj.get('source_body')!='Male'):continue
            mesh=template.copy()
            if obj.name.endswith(('.L','.R')):
                bm=bmesh.new();bm.from_mesh(mesh);direction=1 if obj.name.endswith('.L') else -1
                bmesh.ops.delete(bm,geom=[f for f in bm.faces if f.calc_center_median().x*direction<0],context='FACES')
                bm.to_mesh(mesh);bm.free()
            group=obj.vertex_groups[0].name;mesh.transform(obj.matrix_world.inverted())
            old=obj.data;obj.data=mesh
            if not old.users:bpy.data.meshes.remove(old)
            g=obj.vertex_groups.get(group) or obj.vertex_groups.new(name=group);g.add(list(range(len(mesh.vertices))),1,'REPLACE')
        bpy.data.meshes.remove(template);bpy.data.objects.remove(source,do_unlink=True)
    for obj in rig.children:
        if obj.get('source_part'):
            obj.data.materials.clear();obj.data.materials.append(skin);body_uv(obj.data,obj['source_part'],obj.matrix_world)
    head=next(o for o in rig.children if str(o.get('source_part','')).lower() in ('dau','head'))
    surface=BVHTree.FromPolygons([head.matrix_world@v.co for v in head.data.vertices],[p.vertices[:] for p in head.data.polygons])
    # The aperture and moving iris use matching 16-pixel planes.
    old=face.matrix_world;inv=old.inverted();groups=[]
    for v in face.data.vertices:
        names=[face.vertex_groups[g.group].name for g in v.groups]
        group=next((s for s in names if s.startswith('Sprite.')),'nose')
        groups.append((group,1 if (old@v.co).x>0 else -1) if group in ('Sprite.3','Sprite.4','Sprite.5','Sprite.6') else (group,0))
    original=[old@v.co for v in face.data.vertices]
    bounds={}
    for g in set(groups):
        coords=[p for p,tag in zip(original,groups) if tag==g]
        bounds[g]=(Vector(tuple(map(min,zip(*coords)))),Vector(tuple(map(max,zip(*coords)))))
    for block in face.data.shape_keys.key_blocks:
        for i,v in enumerate(block.data):
            group,side=groups[i];lo,hi=bounds[groups[i]];p=old@v.co
            cx,z,w,h={'Sprite.3':(10.4,163.6,12.4,12.4),'Sprite.5':(10.1,163.6,12.4,12.4),
                      'Sprite.4':(10.5,173,8.7,5.0),'Sprite.6':(10.4,169.45,12.4,.86),
                      'Sprite.0':(0,154.7,7.4,2.6),'nose':(0,160.3,3.25,3.1)}[group]
            x=cx*side+(p.x-(lo.x+hi.x)*.5)*w/max(.01,hi.x-lo.x)
            z=z+(p.z-(lo.z+hi.z)*.5)*h/max(.01,hi.z-lo.z)
            hit=surface.ray_cast((x,-100,z),(0,1,0))[0]
            assert hit is not None,(group,x,z)
            relief=(p.y-hi.y)*.52 if group=='nose' else -.02
            v.co=inv@Vector((x,hit.y+relief-.12,z))
    for v,p in zip(face.data.vertices,face.data.shape_keys.reference_key.data):v.co=p.co
    face.data.update()
    face.data.materials[0]=skin
    fm=face.data.materials[1];tex=next(n for n in fm.node_tree.nodes if n.type=='TEX_IMAGE')
    tex.image=image('Wayfarer_Face_Overlay.png');tex.interpolation='Closest'
    for side in ('L','R'):
        # Rest of the eyelid is now just below the top edge of the square aperture.
        rig.pose.bones['lid.'+side].constraints['Wayfarer board LOCATION'].to_min_y=-7.0
        gaze=rig.pose.bones['eye.'+side].constraints['Wayfarer board LOCATION']
        gaze.to_min_x,gaze.to_max_x=2.8,-2.8
        gaze.to_min_z,gaze.to_max_z=-1.95,1.3
    bpy.context.view_layer.objects.active=rig;rig.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    for side,sign in [('L',1),('R',-1)]:
        for name,x,z in [('eye',10.1,163.6),('lid',10.4,169.45),('brow',10.5,173),('lip_corner',3.3,154.7)]:
            point=surface.ray_cast((x*sign,-100,z),(0,1,0))[0]
            bone=rig.data.edit_bones[name+'.'+side];delta=point-bone.head
            bone.head+=delta;bone.tail+=delta
    rig.data.edit_bones['head'].tail.z=191.68
    bpy.ops.object.mode_set(mode='OBJECT')
    rig.data.pose_position=prev
    styles()
if mode=='rig':update_rig()
else:
    if mode=='female':head_sources()
    for obj in scene.objects:
        if obj.name in ears:
            obj.hide_set(obj.name!=ears[0]);obj.hide_render=obj.name!=ears[0]
        if obj.type=='MESH' and obj.name!='toc_mau':
            obj.data.materials.clear();obj.data.materials.append(skin);body_uv(obj.data,obj.name,obj.matrix_world)
    styles()
bpy.context.view_layer.update()
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=output,compress=True,copy=True,relative_remap=False)


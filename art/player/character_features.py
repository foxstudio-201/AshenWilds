import bpy
import bmesh

from pose_board import set_shape, widget
from math import cos, sin, pi


def drive(owner, path, index, rig, inputs, expression):
    curve = owner.driver_add(path,index) if index is not None else owner.driver_add(path)
    driver = curve.driver
    driver.type = "SCRIPTED"
    for name,source in inputs:
        var = driver.variables.new()
        var.name, var.type = name,"SINGLE_PROP"
        var.targets[0].id, var.targets[0].data_path = rig,source
    driver.expression = expression


def remove_old_face(obj):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    remaining = set(bm.verts)
    remove = []
    while remaining:
        first = remaining.pop()
        stack, island = [first], [first]
        while stack:
            vert = stack.pop()
            for edge in vert.link_edges:
                other = edge.other_vert(vert)
                if other in remaining:
                    remaining.remove(other)
                    stack.append(other)
                    island.append(other)
        original = obj.data.vertices[first.index]
        if not original.groups:
            continue
        group = obj.vertex_groups[original.groups[0].group].name.split(".")[0]
        if group in ("jaw","mouth_inner","lip_corner","brow","eye","lid"):
            remove.extend(island)
        elif group=="head":
            center = [sum(v.co[i] for v in island)/len(island) for i in range(3)]
            if center[1]<-16.4 and 161<center[2]<165 and abs(center[0])>7:
                remove.extend(island)
    if remove:
        bmesh.ops.delete(bm,geom=remove,context="VERTS")
        bm.to_mesh(obj.data)
    bm.free()


def add_rig(rig):
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bones = rig.data.edit_bones
    pelvis = bones["pelvis"]
    hip = bones.new("hips_lower")
    hip.head, hip.tail, hip.roll, hip.parent = pelvis.head.copy(),pelvis.tail.copy(),pelvis.roll,pelvis
    band=bones.new("chest_wrap")
    band.head,band.tail,band.parent=(0,0,124),(0,0,130),bones["spine_02"]
    for side,sign in (("L",1),("R",-1)):
        bones["thigh."+side].parent = hip
        breast = bones.new("breast."+side)
        breast.head, breast.tail = (sign*8.8,-8.5,124),(sign*8.8,-8.5,130)
        breast.parent = bones["spine_02"]
        sway = bones.new("WFR_sway."+side)
        sway.head,sway.tail,sway.use_deform = (0,0,0),(0,0,5),False
    bpy.ops.object.mode_set(mode="OBJECT")
    hidden = rig.data.collections["Wayfarer • Deform bones"]
    visible = rig.data.collections["Wayfarer • Pose board"]
    pb = rig.pose.bones
    for name in ("pelvis","chest_wrap","WFR_sway.L","WFR_sway.R"):
        bone = pb[name].bone
        for collection in list(bone.collections):
            collection.unassign(bone)
        hidden.assign(bone)
    for prop,default,low,high in (("female",False,None,None),("mouth_style",0,0,4),("eye_style",0,0,2),
                                 ("brow_style",0,0,3),("chest_left",1.,.55,1.45),("chest_right",1.,.55,1.45),
                                 ("chest_spring",True,None,None)):
        rig[prop] = default
        if low is not None:
            rig.id_properties_ui(prop).update(min=low,max=high,default=default)
    for name,source in (("hips_lower","pelvis"),("spine_01","spine_02")):
        bone,old = pb[name],pb[source]
        visible.assign(bone.bone)
        set_shape(bone,old.custom_shape,(.98,.73,.23))
        bone.custom_shape_translation = (0,6 if name=="hips_lower" else 7,0)
    pb["pelvis"].custom_shape = None
    for i in range(3):
        drive(pb["chest_wrap"],"scale",i,rig,[("female",'["female"]')],"1 if female else 0.001")
    for side,prop in (("L","chest_left"),("R","chest_right")):
        breast = pb["breast."+side]
        visible.assign(breast.bone)
        ring = [(5*cos(i*pi/16),5*sin(i*pi/16)) for i in range(33)]
        set_shape(breast,widget("Wayfarer chest control",[ring]),(.7,.65,.96))
        breast.custom_shape_translation = (0,0,9)
        drive(breast.bone,"hide",None,rig,[("female",'["female"]')],"not female")
        for i in range(3):
            drive(breast,"scale",i,rig,[("female",'["female"]'),("size",f'["{prop}"]')],"size if female else 0.001")
        c=breast.constraints.new("COPY_LOCATION")
        c.name,c.target,c.subtarget = "Chest spring",rig,"WFR_sway."+side
        c.owner_space=c.target_space="LOCAL"
        c.use_offset=True
        lid=pb["lid."+side].constraints.get("Wayfarer board LOCATION")
        if lid:
            lid.to_min_y=lid.to_min_z=0


def install(rig, atlas):
    if "hips_lower" in rig.pose.bones:
        return
    if bpy.context.mode!="OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    main = bpy.data.objects.get("Wayfarer")
    parts = bpy.data.collections.get("Body and facial features")
    for obj in ([main] if main else list(parts.objects)):
        remove_old_face(obj)
        if not obj.data.vertices:
            bpy.data.objects.remove(obj,do_unlink=True)
    for obj in rig.children:
        if obj.type=="MESH" and obj.vertex_groups.get("pelvis"):
            obj.vertex_groups["pelvis"].name="hips_lower"
    add_rig(rig)
    img = bpy.data.images.load(str(atlas),check_existing=True)
    img.pack()
    img.filepath="//Wayfarer_Face.png"
    mat = bpy.data.materials.new("Wayfarer pixel features")
    mat.use_nodes = True
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image,tex.interpolation=img,"Closest"
    mat.node_tree.nodes.active=tex
    mat.node_tree.links.new(tex.outputs["Color"],mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    created = []
    def piece(name,bone,row,vertices,faces,uvs,mirror=False):
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata(vertices,[],faces)
        mesh.update()
        obj=bpy.data.objects.new(name,mesh)
        (parts or bpy.context.scene.collection).objects.link(obj)
        obj.parent=rig
        mesh.materials.append(mat)
        uv=mesh.uv_layers.new(name="Atlas")
        for poly in mesh.polygons:
            for i,loop in enumerate(poly.loop_indices):
                u,v=uvs[i%len(uvs)]
                uv.data[loop].uv=((.025+.95*(1-u if mirror else u))/8,1-(row+.025+.95*v)/8)
        ids=list(range(len(vertices)))
        obj.vertex_groups.new(name=bone).add(ids,1,"REPLACE")
        if row<7:
            obj.vertex_groups.new(name="Sprite."+str(row)).add(ids,1,"REPLACE")
        obj.modifiers.new("Wayfarer rig","ARMATURE").object=rig
        created.append(obj)
    def patch(name,bone,row,x,z,w,h,forward,thickness=0,mirror=False):
        coords=[(x-w/2,z-h/2),(x+w/2,z-h/2),(x+w/2,z+h/2),(x-w/2,z+h/2)]
        verts=[(u,-16.005-(v-140.65)*.495/42.3-forward,v) for u,v in coords]
        faces=[(0,1,2,3)]
        if thickness:
            verts += [(u,y+thickness,v) for u,y,v in verts]
            faces += [(7,6,5,4)]+[(i,i+4,(i+1)%4+4,(i+1)%4) for i in range(4)]
        piece(name,bone,row,verts,faces,[(0,1),(1,1),(1,0),(0,0)],mirror)
    patch("Mouth • pixel","head",0,0,151.1,15.5,6,.09)
    for side,sign in (("L",1),("R",-1)):
        x=sign*9.6
        patch("Eye white."+side,"head",3,x,163,13,8.8,.11,mirror=sign<0)
        patch("brow."+side+" - pixel","brow."+side,4,x,170,13.4,3.5,.14,mirror=sign<0)
        patch("eye."+side+" - pixel iris","eye."+side,5,x,163,5.8,6.4,.36,.14)
        patch("lid."+side+" - pixel film","lid."+side,6,x,167.05,13.4,.78,.56,.12,sign<0)
    section=[(-1,-.80),(-.94,-1),(-.73,-1),(-.43,-1),(-.18,-1),(0,-1),(.18,-1),
             (.43,-1),(.73,-1),(.94,-1),(1,-.80),(1,.82),(.91,1),(-.91,1),(-1,.82)]
    rings=[(117.2,0),(118.4,.35),(121.6,.92),(125.3,1),(128.5,.78),(130.6,.31),(131.6,0)]
    verts,weights,faces=[],[],[]
    for iz,(z,profile) in enumerate(rings):
        half_width=(17.25+.132*(z-113))*.925
        depth=9.9+.072*(z-113)+.23
        for j,(u,v) in enumerate(section):
            fullness=max(0,1-abs(abs(u)-.43)*1.8) if v==-1 else 0
            w=fullness*profile
            verts.append((u*(half_width+.32),v*depth-w*5.6+.1,z))
            weights.append((w,u))
            if iz:
                n=len(section); a=(iz-1)*n+j; b=(iz-1)*n+(j+1)%n
                faces.append((a,b,b+n,a+n))
    piece("Chest wrap","chest_wrap",7,verts,faces,[(0,1),(1,1),(1,0),(0,0)])
    cloth=created[-1]
    anchor=cloth.vertex_groups["chest_wrap"]
    left,right=[cloth.vertex_groups.new(name="breast."+side) for side in ("L","R")]
    for i,(w,u) in enumerate(weights):
        if w<=0: continue
        anchor.add([i],1-w,"REPLACE")
        if u>=0: left.add([i],w if u else w*.5,"REPLACE")
        if u<=0: right.add([i],w if u else w*.5,"REPLACE")
    uv=cloth.data.uv_layers.active.data
    for poly in cloth.data.polygons:
        for loop in poly.loop_indices:
            i=cloth.data.loops[loop].vertex_index
            u=section[i%len(section)][0]*.48+.5
            v=(verts[i][2]-rings[0][0])/(rings[-1][0]-rings[0][0])
            uv[loop].uv=(u/8,(.025+.95*v)/8)
    if main:
        bpy.ops.object.select_all(action="DESELECT")
        main.select_set(True)
        for obj in created: obj.select_set(True)
        bpy.context.view_layer.objects.active=main
        bpy.ops.object.join()
    for obj in ([main] if main else created):
        for row,prop in ((0,"mouth_style"),(3,"eye_style"),(4,"brow_style"),(5,"eye_style"),(6,"eye_style")):
            group="Sprite."+str(row)
            if not obj.vertex_groups.get(group): continue
            mod=obj.modifiers.new(group,"UV_WARP")
            mod.vertex_group,mod.uv_layer=group,"Atlas"
            drive(mod,"offset",0,rig,[("style",f'["{prop}"]')],"style/8")
            if row==0:
                drive(mod,"offset",1,rig,[("jaw",'pose.bones["WFR_jaw"].location[2]')],"-min(2,max(0,floor(-jaw/3+0.5)))/8")
    for obj in ([main] if main else list(parts.objects)):
        width={"spine_02":-.075,"spine_01":-.075*.45,"hips_lower":.085}
        groups={g.index:width[g.name] for g in obj.vertex_groups if g.name in width}
        if not groups: continue
        scaled=[(v,sum(groups.get(g.group,0)*g.weight for g in v.groups)) for v in obj.data.vertices]
        if not any(factor for _,factor in scaled): continue
        if not obj.data.shape_keys: obj.shape_key_add(name="Basis")
        key=obj.shape_key_add(name="Female proportions",from_mix=False)
        for v,factor in scaled: key.data[v.index].co.x=v.co.x*(1+factor)
        drive(key,"value",None,rig,[("female",'["female"]')],"female")
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.context.view_layer.objects.active=rig
    bpy.ops.object.mode_set(mode="POSE")
    bpy.context.view_layer.update()

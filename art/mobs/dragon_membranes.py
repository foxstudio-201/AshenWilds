import math
from dataclasses import dataclass

import bpy
import numpy as np
from mathutils import Vector


@dataclass
class Wing:
    flank: tuple
    upper: str
    fore: str
    claw: str
    elbow_finger: str
    fingers: str


wings = {
    "deadly_nadder": Wing(("Chest",0,"Body",0),"leftWingArm","leftWingFArm:1","leftWingClaw","leftWingFArm:2",
        "left1Finger left2Finger left2Finger:1 left2Finger:2 left3Finger left3Finger:1 left3Finger:2 left4Finger"),
    "gronckle": Wing(("Chest",0,"Chest",0),"leftWingArm","","","",
        "leftWingArm:1 leftWing1 leftWing1:1 leftWing2:1 leftWing2"),
    "night_fury": Wing(("Chest",0,"Chest",1),"leftWingArm","righWingFarm2|righWingFarm3","","",
        "leftWingFArmM:1 leftWFHalf leftWFa leftWFb leftWFc leftWFd+fightWFdTip2|fightWFdTip3"),
    "nightmare": Wing(("Chest",0,"Body",0),"leftWArm","leftWFArm","leftWingClaws","leftWFArm:3",
        "leftWFArm:2 leftWFArm:1 leftWHalf leftWHalf:1 leftWHalf:2 leftWing4|rightWing2 leftWing4|rightWing2:1 leftWing4|rightWing2:2 leftWing5|rightWing3:2 leftWing5|rightWing3:1 leftWing5|rightWing3:3 leftWing5|rightWing3:4 leftWing5|rightWing3"),
    "skrill": Wing(("Chest",0,"Body",0),"leftWingArm","leftWingFArm","leftWingClaw","",
        "leftWingF leftWingF7|rightWingF3 leftWingF8|rightWingF4 leftWingF9|rightWingF5 leftWingF10|rightWingF6+leftWingF11|rightWingF1"),
    "stinger": Wing(("Chest1",0,"Body",0),"leftWingArm","leftWingFArm","","",
        "leftWF1|rightWF5 leftWF2|rightWF6 leftWF3|rightWF7+leftWF4|rightWF8"),
    "terrible_terror": Wing(("Chest",0,"Body",0),"leftWingArm","leftWingFArm","leftWingClaw","",
        "leftWingF5|rightWingF leftWingF6|rightWingF3 leftWingF8|rightWingF9 leftWingF7|rightWingF4"),
    "triple_stryke": Wing(("main",0,"main",0),"WingAL|WingAR","WingFAL|WingFAR","WClawL|WClawR","WFingerAddL|WFingerAddR",
        "WFinger1L|WFinger1R WFinger2L|WFinger2R WFinger3L|WFinger3R WFinger4L|WFinger4R+WFinger4L|WFinger4R:1"),
    "zippleback": Wing(("Body",0,"Body",1),"leftWingArm|rightWingArm3:1","leftWingArm|rightWingArm3:2","leftWingArm|rightWingArm3:3","",
        "leftWingArm|rightWingArm3:4 leftWingHalf leftWingHalf:1 leftWingF:2 leftWingF:1 leftWingFTip:3 leftWingFTip:2 leftWingFTip"),
}
for name in ("light_fury","night_light"):
    wings[name] = wings["night_fury"]
wings["terrible_terror_titan_wing"] = wings["terrible_terror"]


def cube_frame(bone,cube,bind):
    from mathutils import Euler,Matrix
    rot = Euler(tuple(math.radians(v) for v in cube["rotation"])).to_matrix().to_4x4()
    center = Vector(cube["origin"])+Vector(cube["size"])*.5
    pivot = cube["pivot"]
    rot.translation = pivot+rot.to_3x3()@(center-pivot)-bone["pivot"]
    return bind @ Matrix.Scale(1/16,4) @ rot


def attachment_rails(plan,bones,bind,left,register=None):
    names = {b["name"]:i for i,b in enumerate(bones)}

    def rod(ref,near):
        label,_,number = ref.partition(":")
        pair = label.split("|")
        joint = names[pair[0] if left else pair[-1].replace("left","right")]
        cube = bones[joint]["cubes"][int(number or 0)]
        frame = cube_frame(bones[joint],cube,bind[joint])
        dims = cube["size"]
        axis = dims.index(max(dims))
        offset = Vector((0,0,0))
        offset[axis] = dims[axis]*.495
        a,b = frame@offset,frame@-offset
        if (b-near).length_squared<(a-near).length_squared: a,b=b,a
        if "arm_joint" in cube:
            offset=cube["arm_offset"]
            return names[cube["arm_joint"]],a+offset,b+offset
        return names.get(cube.get("rib_joint"),joint),a,b

    upper,shoulder,elbow = rod(plan.upper,Vector((0,0,0)))
    wrist = elbow
    palm = upper
    fore_base=elbow
    if plan.fore: palm,fore_base,wrist=rod(plan.fore,elbow)
    fore,wrist_end=palm,wrist
    if plan.claw:
        palm,base,tip=rod(plan.claw,wrist)
        wrist=base.lerp(tip,.20)

    def flank(label,index,front):
        j=names[label]
        cube=bones[j]["cubes"][index]
        frame=cube_frame(bones[j],cube,bind[j])
        half=Vector(cube["size"])*.5
        p=frame.inverted()@shoulder
        side=-1 if left else 1
        p.x=side*.91*half.x
        p.y=min(.78*half.y,max(-.65*half.y,p.y)) if front else .55*half.y
        p.z=min(.25*half.z,max(-.92*half.z,p.z)) if front else .90*half.z
        return j,frame@p

    chest,a,back,b=plan.flank
    body=[flank(chest,a,True),flank(back,b,False)]
    fingers=[]
    for rank,refs in enumerate(plan.fingers.split()):
        path=[(palm,wrist)]
        for ref in refs.split("+"):
            j,start,end=rod(ref,path[-1][1])
            if register:
                register(j,int(ref.partition(":")[2] or 0),start,end,rank,len(path)>1)
            path.extend(((j,start.lerp(end,.045)),(j,end)))
        fingers.append(path)
    rails=[body]
    if plan.fore:
        if plan.elbow_finger:
            j,start,end=rod(plan.elbow_finger,elbow)
            rails.append([(upper,elbow),(j,start.lerp(end,.08)),(j,end)])

    rims=[[body[0],(upper,shoulder),(upper,elbow)]]
    if plan.fore:
        outer=[(fore,fore_base),(fore,wrist_end),(palm,wrist)]
        if plan.elbow_finger:rims.append([(upper,elbow),*outer])
        else:rims[0].extend(outer)
    else:rims[0].append((palm,wrist))
    colliders=[]
    for label,index in ((chest,a),(back,b)):
        j=names[label]
        cube=bones[j]["cubes"][index]
        frame=cube_frame(bones[j],cube,bind[j])
        colliders.append((j,frame,frame.inverted(),Vector(cube["size"])*.485))
    def flank_sample(t):
        p=body[0][1].lerp(body[1][1],t)
        candidates=[]
        for j,frame,inv,extent in colliders:
            local=inv@p
            on=frame@Vector([min(h,max(-h,c)) for c,h in zip(local,extent)])
            candidates.append(((p-on).length_squared,j,on))
        _,j,on=min(candidates,key=lambda value:value[0])
        return j,on
    return rails+fingers,rims,flank_sample


def rail_sample(path,t):
    spans=[(b[1]-a[1]).length for a,b in zip(path,path[1:])]
    along=t*sum(spans)
    for idx,length in enumerate(spans):
        a,b=path[idx:idx+2]
        if along<=length or idx+1==len(spans):
            f=min(1,max(0,along/max(1e-9,length)))
            return (a[0] if f<.5 else b[0]),a[1].lerp(b[1],f)
        along-=length


def opaque_rectangle(mask,face):
    height,width=mask.shape
    uv=[v[2] for v in face]
    x0=max(0,round(min(u for u,v in uv)*width)); x1=min(width,round(max(u for u,v in uv)*width))
    y0=max(0,round(min(v for u,v in uv)*height)); y1=min(height,round(max(v for u,v in uv)*height))
    best=0;rect=None
    bars=[0]*(x1-x0)
    for y in range(y0,y1):
        stack=[]
        for i in range(len(bars)+1):
            h=0
            if i<len(bars):
                h=bars[i]+1 if mask[y,x0+i] else 0
                bars[i]=h
            begin=i
            while stack and stack[-1][1]>h:
                begin,old=stack.pop()
                area=(i-begin)*old
                if area>best:
                    best=area
                    rect=((x0+begin+.5)/width,(y-old+1.5)/height,(x0+i-.5)/width,(y+.5)/height)
            if h and (not stack or stack[-1][1]<h):stack.append((begin,h))
    return rect


def alpha_mask(images):
    mask=None
    for image in images:
        w,h=image.size
        rgba=np.empty(w*h*4,dtype=np.float32)
        image.pixels.foreach_get(rgba)
        alpha=rgba.reshape(h,w,4)[::-1,:,3]>.75
        if mask is None:mask=alpha.copy()
        elif alpha.shape==mask.shape:mask &= alpha
        else:
            height,width=mask.shape
            if h%height==0 and w%width==0:
                mask &= alpha.reshape(height,h//height,width,w//width).all(axis=(1,3))
            else:
                for y in range(height):
                    row=alpha[y*h//height:math.ceil((y+1)*h/height)].all(axis=0)
                    mask[y] &= [row[x*w//width:math.ceil((x+1)*w/width)].all() for x in range(width)]
    return mask



def bind_panel_anchors(obj,rig,axes,bones,weights):
    """Pose the three edge anchors first, then span the membrane between them."""
    points=[]
    joints=[]
    for a,b,w,r,rw,*coords in weights:
        points.extend(axes@Vector(coords[i:i+3]) for i in (0,3,6))
        joints.extend((a,b,r))
    mesh=bpy.data.meshes.new(obj.name+" anchors")
    mesh.from_pydata(points,[],[])
    anchors=bpy.data.objects.new(mesh.name,mesh)
    bpy.context.collection.objects.link(anchors)
    anchors.parent=rig
    anchors.hide_set(True)
    anchors.hide_render=True
    for joint in set(joints):
        group=anchors.vertex_groups.new(name=bones[joint]["name"])
        group.add([i for i,j in enumerate(joints) if j==joint],1,"REPLACE")
    anchors.modifiers.new("Skeleton","ARMATURE").object=rig
    tree=bpy.data.node_groups.new(obj.name+" bindings","GeometryNodeTree")
    for io in ("INPUT","OUTPUT"):
        tree.interface.new_socket(name="Geometry",in_out=io,socket_type="NodeSocketGeometry")
    node=tree.nodes.new
    link=tree.links.new
    geo=node("NodeGroupInput")
    result=node("NodeGroupOutput")
    source=node("GeometryNodeObjectInfo")
    source.inputs["Object"].default_value=anchors
    index=node("GeometryNodeInputIndex").outputs[0]
    pos=node("GeometryNodeInputPosition").outputs[0]
    parts=[]
    for n in range(3):
        sample=node("GeometryNodeSampleIndex");sample.data_type="FLOAT_VECTOR"
        offset=node("ShaderNodeMath");offset.operation="MULTIPLY_ADD"
        link(index,offset.inputs[0]);offset.inputs[1].default_value=3;offset.inputs[2].default_value=n
        link(source.outputs["Geometry"],sample.inputs["Geometry"])
        link(offset.outputs[0],sample.inputs["Index"]);link(pos,sample.inputs["Value"])
        parts.append(sample.outputs["Value"])
    current=parts[0]
    for label,k,part in (("Between ribs",2,parts[1]),("Leading edge",4,parts[2])):
        obj.data.attributes.new(label,"FLOAT","POINT").data.foreach_set("value",[v[k] for v in weights])
        attr=node("GeometryNodeInputNamedAttribute");attr.data_type="FLOAT";attr.inputs["Name"].default_value=label
        mix=node("ShaderNodeMix");mix.data_type="VECTOR"
        link(attr.outputs["Attribute"],mix.inputs[0]);link(current,mix.inputs[4]);link(part,mix.inputs[5])
        current=mix.outputs[1]
    deform=node("GeometryNodeSetPosition")
    link(geo.outputs["Geometry"],deform.inputs["Geometry"]);link(current,deform.inputs["Position"])
    link(deform.outputs["Geometry"],result.inputs["Geometry"])
    obj.modifiers.new("Span animated ribs","NODES").node_group=tree

def build_wing(name,left,bones,bind,rig,mat,axes,patches,triangles,bindings):
    rails,rims,flank=attachment_rails(wings[name],bones,bind,left)
    outline=(rails[-1][-1][1]-rails[0][0][1]).cross(rails[0][-1][1]-rails[0][0][1])
    if outline.y<0:outline.negate()
    path_lengths=[sum((a[1]-b[1]).length for a,b in zip(p,p[1:])) for p in rails]
    rows=max(6,min(18,math.ceil(max(path_lengths)*2.8)))
    knots={j/rows for j in range(rows+1)}
    for rail,length in zip(rails,path_lengths):
        d=0
        for a,b in zip(rail[:-2],rail[1:-1]):
            d+=(a[1]-b[1]).length
            knots.add(round(d/length,6))
    knots=sorted(knots)
    verts=[]; faces=[]; loops=[]; weights=[]; pins=[]; shared={}
    for bay,(a,b) in enumerate(zip(rails,rails[1:])):
        middle=(a[0][1]+a[-1][1]+b[0][1]+b[-1][1])*.25
        owner,_,uv=min(patches,key=lambda patch:(patch[1]-middle).length_squared)
        inv=bind[owner].inverted()
        start=len(triangles[owner]); records=[]
        width=(a[-1][1]-b[-1][1]).length
        cols=max(4,min(12,math.ceil(width*3)))
        across={k/cols for k in range(cols+1)}
        rim=rims[bay] if bay<len(rims) else []
        if rim:
            lengths=[(y[1]-x[1]).length for x,y in zip(rim,rim[1:])]
            for k in range(1,len(lengths)):across.add(round(sum(lengths[:k])/sum(lengths),6))
        across=sorted(across)
        cols=len(across)-1
        grid=[]
        for row,v in enumerate(knots):
            line=[]
            for col,u in enumerate(across):
                wave=0 if col in (0,cols) else math.sin(math.pi*u)
                span=v-.12*wave*v**3
                ja,pa=flank(span) if bay==0 else rail_sample(a,span)
                jb,pb=rail_sample(b,span)
                pos=pa.lerp(pb,u)
                front=pa
                rim_joint=ja
                rim_weight=0.
                if rim and wave:
                    rim_joint,front=rail_sample(rim,u)

                    reach=wave*(1-v)
                    rim_weight=reach/(reach+3*v) if reach else 0.
                    pos=pos.lerp(front,rim_weight)
                joint=ja if col==0 else jb
                common=(pa-pb).length_squared<1e-12 and ja==jb
                key=(joint,tuple(round(c,6) for c in pos)) if common or not wave else (bay,row,col)
                flex=.16*min(width,path_lengths[bay],1.8)*wave*math.sin(math.pi*.80*v)
                if row==0:flex=0.
                if key not in shared:
                    shared[key]=len(verts);verts.append(axes@pos);weights.append((ja,jb,u,rim_joint,rim_weight,*pa,*pb,*front));pins.append(not wave or row==0)
                idx=shared[key]
                tex=(uv[0]+u*(uv[2]-uv[0]),uv[1]+v*(uv[3]-uv[1]))
                line.append((idx,pos,tex,flex,weights[idx]))
            grid.append(line)
        for row in range(len(knots)-1):
            for col in range(cols):
                quad=[grid[row][col],grid[row][col+1],grid[row+1][col+1],grid[row+1][col]]
                poly=list({p[0]:p for p in quad}.values())
                if len(poly)<3:continue
                normal=(poly[1][1]-poly[0][1]).cross(poly[-1][1]-poly[0][1])
                if normal.length_squared<1e-18:continue
                if normal.dot(outline)<0:poly.reverse()
                faces.append([p[0] for p in poly]);loops.extend((u,1-v) for _,_,(u,v),_,_ in poly)
                n=(inv.to_3x3()@outline).normalized()
                for k in range(1,len(poly)-1):
                    for tri,direction in (([poly[0],poly[k],poly[k+1]],1),([poly[0],poly[k+1],poly[k]],-1)):
                        for _,p,tex,flex,tie in tri:
                            triangles[owner].append((inv@p,n*direction,tex,flex))
                            records.append(tie)
        bindings.append((owner,start,records))
    label="Wing membrane."+("L" if left else "R")
    mesh=bpy.data.meshes.new(label)
    mesh.from_pydata(verts,[],faces)
    mesh.uv_layers.new().data.foreach_set("uv",[c for pair in loops for c in pair])
    mesh.materials.append(mat)
    obj=bpy.data.objects.new(label,mesh)
    bpy.context.collection.objects.link(obj)
    obj.parent=rig
    groups={}
    for idx,(a,b,w,rim,rw,*_) in enumerate(weights):
        for j,amount in ((a,(1-w)*(1-rw)),(b,w*(1-rw)),(rim,rw)):
            if amount<=0:continue
            if j not in groups:groups[j]=obj.vertex_groups.new(name=bones[j]["name"])
            groups[j].add([idx],amount,"ADD")
    pin=obj.vertex_groups.new(name="Membrane pins")
    pin.add([i for i,fixed in enumerate(pins) if fixed],1,"REPLACE")
    bind_panel_anchors(obj,rig,axes,bones,weights)
    cloth=obj.modifiers.new("Wing membrane","CLOTH").settings
    cloth.vertex_group_mass=pin.name
    cloth.use_dynamic_mesh=True
    cloth.effector_weights.gravity=0
    cloth.quality=6
    cloth.mass=.12

"""Cube sculptures and UV layouts for the four additional dragon rigs."""
from dataclasses import replace
import math
import zlib
from copy import deepcopy

import numpy as np

from dragon_membranes import wings


# The shoulder and finger chains come from the articulated dragons in the game.
# Measure reach from the shoulder, so the wings fit the new body independently.
FLIGHTS = {
    "hotburple": ("gronckle", 1.48, (14, 12, -6)),
    "rumblehorn": ("deadly_nadder", 1.18, (11.6, 7, -8)),
    "changewing": ("skrill", .88, (7.8, 5, -5)),
    "thunderdrum": ("deadly_nadder", 1.30, (15, 4, -7)),
}

# Each row is an authored coat: hide, flank markings, underbelly, wing leather.
COATS = {
    "hotburple": [
        ("775144","ba8058","cba77e","9e755b"), ("595663","8c8180","b8a79c","827985"),
        ("57624a","8a8756","b6a47f","7c8256"), ("874739","bd714c","ce9d71","a96347")],
    "rumblehorn": [
        ("34574e","a34f39","aa9b70","79533f"), ("485563","916853","b2aa86","65717a"),
        ("47583d","8c7244","b5aa78","6b8151"), ("665842","aa7844","c6ad79","91684a")],
    "changewing": [
        ("a33d36","f09c55","e3c79b","c86042"), ("594b74","bc7992","c7adba","98627c"),
        ("aa643f","d9aa66","dfc89e","c88750"), ("497787","a0bbb4","c7d3c1","739baa")],
    "thunderdrum": [
        ("304f75","719398","c1c8b4","526b87"), ("396f71","a1ba8b","d0d1b4","578e88"),
        ("393951","727d99","b4c4c8","565776"), ("5b546f","ae92aa","cfbec8","756983")],
}

REGIONS = { # x, y, width, height, in texels
    "hide":(0,0,64,48), "plate":(64,0,40,48), "ridge":(104,0,24,48),
    "belly":(0,48,50,32), "mask":(50,48,42,32), "horn":(92,48,24,32),
    "tooth":(116,48,12,16), "mouth":(116,64,12,16),
    "wing":(0,80,78,48), "spar":(78,80,31,48), "claw":(109,80,19,25),
    "eye":(109,105,9,14), "pupil":(118,105,10,14), "glint":(109,119,19,9),
}

def paint_coat(species, variant, source):
    """Paint at final texel density, sampling the tonal grain of the reference rig."""
    colors = [np.array(list(bytes.fromhex(c)),dtype=float) for c in COATS[species][variant]]
    hide, mark, belly, wing = colors
    bases = dict(hide=hide, plate=hide*1.12, ridge=mark, belly=belly, mask=mark, wing=wing,
                 spar=hide*.83, horn=belly*.79, tooth=[222,208,172], mouth=[78,35,43],
                 claw=[76,65,58], eye=[210,169,70], pupil=[31,27,32], glint=[243,225,174])
    atlas=np.full((128,128,4),255,np.uint8)
    for role,(x,y,w,h) in REGIONS.items():
        v,u=np.indices((h,w))
        rng=np.random.default_rng(zlib.crc32((species+role).encode()))
        grain = source[(v*2+y)%source.shape[0],(u+x)%source.shape[1],:3].mean(axis=2)
        grain = np.clip((grain-np.median(grain))*.10,-5,5)
        value=rng.choice([-3.,0.,0.,0.,3.],(h,w))+grain
        tint=np.zeros((h,w,1))
        if role in ("hide","plate","ridge","mask","spar"):
            row=v//4
            scale_x=(u+row*3)%7
            scale_y=v%4
            value+=np.where((scale_y==3)&(scale_x>1)&(scale_x<6),-10,0)
            value+=np.where((scale_y==0)&(scale_x>1)&(scale_x<5),7,0)
            if role in ("hide","plate","mask"):
                if species=="hotburple":
                    motif=(np.sin(u*.35+np.cos(v*.24))*np.cos(v*.42)>.59)
                elif species=="rumblehorn":
                    motif=(np.cos((u+abs(v-h*.5)*.54)*.33)>.68)&(v<h*.66)
                elif species=="changewing":
                    motif=(np.sin((u+.7*v)*.29+np.sin(v*.29))>.62)&(v<h*.73)
                else:
                    motif=(np.sin(u*.52+v*.31)*np.cos(v*.45)>.69)&(v<h*.62)
                tint[:,:,0]=motif*(.63 if role=="hide" else .35) if role!="mask" else 0
        elif role=="wing":
            # Veins branch toward the scalloped trailing edge on each finger bay.
            edge=np.minimum(u,w-1-u)/(w-1)
            value+=(.31-edge)*26 + (v/h-.45)*12
            stripe=(u-(w*.49+(v-h*.5)*.48+3*np.sin(v*.15)))%19
            value+=np.where(stripe<1.1,-9,np.where(stripe<2.1,4,0))
            tint[:,:,0]=np.clip((v/h-.65)*2.1,0,.55)
            value+=np.where(v/h>.77,7,0)
        elif role in ("horn","claw","belly"):
            value+=np.where((v+(u//9))%8==0,-9,0)+np.where((v+(u//9))%8==1,5,0)
        elif role in ("eye","pupil","glint"):
            value=(.5-v/h)*10
        base=np.array(bases[role])
        atlas[y:y+h,x:x+w,:3]=np.clip(base*(1-tint)+mark*tint+value[:,:,None],0,255).astype(np.uint8)
    return atlas


def map_faces(cube,role,seed):
    x,y,w,h=REGIONS[role]
    a,b,c=cube["size"]
    uv={}
    for face,du,dv in (("east",c,b),("west",c,b),("north",a,b),("south",a,b),
                       ("up",a,c),("down",a,c)):
        if not du or not dv: continue
        if role=="wing":
            uv[face]={"uv":[x+1,y+1],"uv_size":[w-2,h-2]}
            continue
        sw=min(w,max(1,round(du*1.8))); sh=min(h,max(1,round(dv*1.8)))
        off=zlib.crc32((str(seed)+face).encode())
        uv[face]={"uv":[x+off%(w-sw+1),y+(off//127)%(h-sh+1)],"uv_size":[sw,sh]}
    cube["uv"]=uv


def box(bone,center,size,role="hide",rotation=None):
    center=[v+p for v,p in zip(center,bone["pivot"])]
    cubes=bone.setdefault("cubes",[])
    c={"origin":[v-s/2 for v,s in zip(center,size)],"size":list(size),"pivot":center}
    if rotation: c["rotation"]=list(rotation)
    map_faces(c,role,bone["name"]+str(len(cubes)))
    cubes.append(c)


def hull(bone,z,y,width,height,depth,role="hide"):
    # The inner box gives the membrane solver a solid flank. Inclined closed
    # cuboids describe the ribs, crown and taper at each end of the section.
    box(bone,(0,y,z),(width*.86,height*.64,depth*.82),role)
    box(bone,(0,y+height*.19,z),(width*.59,height*.60,depth*.78),role)
    box(bone,(0,y-height*.29,z),(width*.63,height*.44,depth*.79),"belly")
    for side in (-1,1):
        box(bone,(side*width*.325,y+height*.22,z),(width*.30,height*.32,depth*.77),
            role,(0,0,side*27))
        box(bone,(side*width*.352,y-height*.22,z),(width*.28,height*.31,depth*.80),
            "belly" if role=="belly" else role,(0,0,-side*26))
        for end in (-1,1):
            box(bone,(side*width*.28,y,z+end*depth*.31),
                (width*.38,height*.62,depth*.31),role,(0,-end*side*24,0))
    for end in (-1,1):
        box(bone,(0,y,z+end*depth*.365),(width*.52,height*.64,depth*.27),role,(end*12,0,0))


def horn(bone,points,widths,role="horn"):
    for a,b,width in zip(points,points[1:],widths):
        dx,dy,dz=[j-i for i,j in zip(a,b)]
        length=math.sqrt(dx*dx+dy*dy+dz*dz)
        # Orient the long Z axis along the segment in Bedrock coordinates.
        rot=(math.degrees(math.atan2(dy,math.hypot(dx,dz))),math.degrees(math.atan2(dx,dz)),0)
        center=[(i+j)/2 for i,j in zip(a,b)]
        box(bone,center,(width,width*.88,length+width*.25),role,rot)


def eyes(bones,half,y,z,size,sleepy=False):
    head=bones["head"]
    for side in (-1,1):
        name="leftEye" if side==1 else "rightEye"
        joint={"name":name,"parent":"head","pivot":[head["pivot"][0]+side*half,head["pivot"][1]+y,head["pivot"][2]+z]}
        bones[name]=joint
        def part(dx,dy,dz,dims,role,tilt=0):
            box(joint,(side*dx,dy,dz),dims,role,(0,side*16,side*tilt))
        part(0,0,0,(1.5*size,4.1*size,4.6*size),"spar")
        part(.48*size,-.02*size,-.2*size,(1.4*size,3.1*size,3.5*size),"eye")
        part(.85*size,0,-.47*size,(1.05*size,2.75*size,1.08*size),"pupil")
        part(1.34*size,.65*size,-.7*size,(.42*size,.66*size,.64*size),"glint")
        part(.38*size,(.86 if sleepy else 1.72)*size,-.06*size,
             (1.95*size,1.25*size,4.7*size),"plate",10 if sleepy else -8)


def dentition(jaw,width,front,back,y,count):
    for side in (-1,1):
        for i in range(count):
            t=i/max(1,count-1); s=1.05 if i!=1 else 1.55
            box(jaw,(side*width*(.89+.11*t),y,front+(back-front)*t),
                (s,s*1.5,s*1.06),"tooth",(8,0,side*5))


def sculpt(species,bones,donor):
    body,head,jaw=[bones[k] for k in ("Body","head","Jaw")]
    for b in (body,head,jaw): b["cubes"]=[]
    body["rotation"]=[0,0,0]; head["rotation"]=[0,0,0]
    jaw["pivot"]=head["pivot"][:]
    jaw["rotation"]=[-11 if species=="thunderdrum" else -3,0,0]
    # Primary flank cube is also the inner anchor for the wing membrane.
    if species=="hotburple":
        hull(body,1,-1,31,26,34); hull(body,12,0,24,21,17)
        # Gronckle has an underbite: the cheeks hinge below a narrow upper muzzle.
        # Widen that assembly and carry the lower lip forward for the Hotburple.
        for target in (head,jaw):
            source=next(b for b in donor["bones"] if b["name"]==target["name"])
            for i,original in enumerate(source["cubes"]):
                if min(original["size"])==0:continue
                c=deepcopy(original)
                dims=(1.29,.84,1.02 if target==head else 1.09)
                def point(p):return [t+(v-o)*s for t,v,o,s in zip(target["pivot"],p,source["pivot"],dims)]
                c["origin"]=point(c["origin"]); c["size"]=[d*s for d,s in zip(c["size"],dims)]
                if "pivot" in c:c["pivot"]=point(c["pivot"])
                role=("plate" if i==3 else "hide") if target==head else ("tooth" if i in (5,6) else "belly" if i in (2,3,7) else "hide")
                map_faces(c,role,source["name"]+str(i)); target["cubes"].append(c)
        eyes(bones,6.4,5.0,-7.3,1.43,True)
        for side in (-1,1):
            for i,(z,y) in enumerate([(-9,3),(-3,8),(4,9),(11,7),(15,2)]):
                box(body,(side*(13.8 if i%2==0 else 12.3),y,z),(4.3,3.2,4.6),"plate",(0,side*12,side*15))
            box(head,(side*5.1,2.4,-17.45),(2.2,1.5,1.4),"pupil")
            for z in (-6,0,6):
                box(body,(side*6.5,12,z),(4.6,2.7,4.9),"plate",(0,side*17,0))
        for side in (-1,1):
            horn(head,[(side*6,5,1),(side*7.4,7,3),(side*8,8,6.4)],[2.8,1.55])
        dentition(jaw,9.0,-17,-2,.4,5)
        tail=bones["Tail5"];hull(tail,5,0,13,10,13,"plate")
        for side in (-1,1):
            box(tail,(side*5.2,1.5,5),(3.8,3.6,4.4),"ridge")
    elif species=="rumblehorn":
        hull(body,-3,0,26,23,25); hull(body,10,-2,20,17,22)
        for i,(z,width,h) in enumerate([(-14,17,18),(-10,23,22),(-4,26,24),(3,24,21)]):
            box(body,(0,3,z),(width*.73,h*.76,4.8),"plate",(-11,0,0))
            for side in (-1,1):
                box(body,(side*width*.39,2,z),(width*.25,h*.66,5.3),"plate",(-11,0,side*18))
        hull(head,-6,-1,16,12,17,"mask"); hull(head,-15,-2.1,19,8,8,"mask")
        hull(jaw,-8,-7.1,17,6,20,"belly"); eyes(bones,7.2,2.4,-8,1.11)
        for side in (-1,1):
            horn(head,[(side*4.3,3,-12),(side*4.9,7.4,-16),(side*6,10.9,-20),(side*6.7,11.8,-24)],
                 [3.9,2.6,1.3])
            box(head,(side*6.4,-.65,-18.9),(2.4,1.6,1.2),"pupil")
        dentition(jaw,6.5,-15,-3,-4.0,4)
        for side in (-1,1):
            horn(head,[(side*5.8,4.2,-4),(side*8.1,7.3,-1),(side*8.5,8.5,2.3)],[2.8,1.6],"plate")
        hull(bones["Tail4"],4,-1,14,9,10,"plate")
    elif species=="changewing":
        hull(body,-1,-1,16,12.5,22); hull(body,9,-1.7,12,10,14)
        hull(head,-4,-.3,13,7.8,12); hull(head,-11,-1.3,9,5.1,8)
        hull(jaw,-6.8,-4.2,11,3.2,16,"belly"); eyes(bones,6,1.5,-6,1.02)
        for side in (-1,1):
            horn(head,[(side*4.5,0,-1),(side*9.5,1,2),(side*14.3,3,7.5)],
                 [3.4,1.85],"mask")
            horn(head,[(side*4,2.1,1),(side*7,5.5,7),(side*9,8.5,11),(side*11.5,9.6,14)],
                 [1.65,1.2,.85],"ridge")
            box(head,(side*11.4,9.7,14.8),(2.35,1.18,4.4),"ridge",(-18,side*26,0))
            for i,z in enumerate((-8,-2,4,10)):
                box(body,(side*(4.3-i*.34),6.4-i*.24,z),(1.5,4.7-i*.35,3.5),
                    "ridge",(-30,side*10,side*-17))
        horn(head,[(0,1.5,-12),(0,4,-13),(0,5.4,-14)],[1.9,1.1],"ridge")
        dentition(jaw,4.1,-12,-2,-2.6,3)
    else:
        hull(body,0,-1,34,13,33); hull(body,13,-.8,24,11.5,21)
        hull(head,-5,1.8,33,10.2,18); hull(head,-14,-.1,35,6.2,9)
        hull(jaw,-9,-6.2,36,7.4,22,"belly"); box(jaw,(0,-2.35,-9.3),(29,1.2,17),"mouth")
        eyes(bones,15.3,4.1,-6,1.23)
        dentition(jaw,14.7,-16,1,-2.0,7)
        for i in range(-4,5):
            box(jaw,(i*3.1,-2.4,-18.6+.12*abs(i)),(1.15,2.7 if abs(i)%2 else 1.9,1.28),"tooth")
        for side in (-1,1):
            for i in range(4):
                box(jaw,(side*10.8,-5.2+i*.2,-12+i*3.2),(7.3,1.3,1.5),"belly",(0,side*19,side*12))
            box(head,(side*10,1.35,-18.45),(2.5,1.1,1.25),"pupil")
        horn(head,[(0,3.3,-15),(0,5.8,-15.9),(0,6.8,-17.8)],[2.4,1.2],"ridge")
        for i in range(1,5):
            tail=bones["Tail"+str(i)]
            box(tail,(0,4.1-i*.4,3),(1.6,4.8-i*.55,4.4),"ridge",(-28,0,0))
    # Position the rider on the sculpted back. Keep the socket in the skin.
    saddle=bones["Saddle"]; saddle["cubes"]=[]
    saddle["pivot"]=[0,body["pivot"][1]+{"hotburple":13,"rumblehorn":13,"changewing":6.2,"thunderdrum":6.3}[species],-1]
    box(saddle,(0,-.5,0),(3,1,3),"plate")


def rebuild_geometry(species,geometry,donor,animations,wing_clips):
    template,reach,anchor=FLIGHTS[species]
    original=geometry["bones"]
    bones={b["name"]:b for b in original if "wing" not in b["name"].lower() and b["name"]!="Bags"}
    for b in bones.values():
        # Replace cutout spines and ornaments with individually sculpted solids.
        b["cubes"]=[c for c in b.get("cubes",[]) if min(c["size"])>0]
        for i,c in enumerate(b["cubes"]):
            n=b["name"].lower()
            role="claw" if "foot" in n and i else "horn" if "horn" in n else "hide"
            map_faces(c,role,n+str(i))
        if "horn" in b["name"].lower() or "spike" in b["name"].lower():
            b["cubes"]=[]
    # Keep the animated skeleton; lower each species' stance before sculpting.
    factor={"hotburple":.68,"rumblehorn":.82,"changewing":.65,"thunderdrum":.53}[species]
    for b in bones.values():
        b["pivot"][1]*=factor
        for c in b["cubes"]:
            c["origin"][1]*=factor;c["size"][1]*=factor
            if "pivot" in c:c["pivot"][1]*=factor
    sculpt(species,bones,donor)
    body_y=bones["Body"]["pivot"][1]
    for clip in animations.values():
        clip["bones"]={n:v for n,v in clip.get("bones",{}).items() if n in bones}
    wing_names=set()
    for prefix,side in (("left",1),("right",-1)):
        root=prefix+"WingArm"
        root_obj=next(b for b in donor["bones"] if b["name"]==root)
        target=[side*anchor[0],body_y+anchor[1],anchor[2]]
        origin=root_obj["pivot"][:]
        def transform(point): return [t+(v-o)*reach for t,v,o in zip(target,point,origin)]
        children=set()
        for b in donor["bones"]:
            if b["name"]!=root and b.get("parent") not in children:continue
            children.add(b["name"])
            b["pivot"]=transform(b["pivot"])
            if b["name"]==root:b["parent"]="Body"
            for i,c in enumerate(b.get("cubes",[])):
                c["origin"]=transform(c["origin"])
                c["size"]=[d*reach for d in c["size"]]
                if "pivot" in c:c["pivot"]=transform(c["pivot"])
                if "inflate" in c:c["inflate"]*=reach
                map_faces(c,"wing" if min(c["size"])==0 else "spar",b["name"]+str(i))
            bones[b["name"]]=b
        wing_names.update(children)
    ref={k.split(".")[-1].lower():v for k,v in wing_clips.items()}
    for title,clip in animations.items():
        state=title.split(".")[-1].lower()
        source=ref.get(state) or ref.get({"flap":"fly","fly":"flap","takeoff":"hover","land":"hover",
                                        "flyup":"flap","run":"walk"}.get(state,"idle")) or ref["idle"]
        # Resample reference timing in the receiving clip's time domain.
        ratio=clip.get("animation_length",1)/max(source.get("animation_length",1),.01)
        for n,channels in source.get("bones",{}).items():
            if n not in wing_names:continue
            converted={}
            for k,values in channels.items():
                if k not in ("rotation","position","scale"):continue
                if isinstance(values,dict) and "vector" not in values:
                    values={str(float(t)*ratio):v for t,v in values.items()}
                converted[k]=values
            clip["bones"][n]=converted
    if species=="thunderdrum":
        for prefix,s in (("left",1),("right",-1)):
            label=prefix+"HindWingArm"
            fin={"name":label,"parent":"Body","pivot":[s*9,body_y+1,13],"cubes":[]}
            # The shorter rear hydrofoils have a solid, stepped, swept outline.
            for i,(chord,z) in enumerate(((11,3),(11.5,4.5),(10,6),(8.2,7.7),(5.5,9.4),(2.6,10.5))):
                box(fin,(s*(1.5+i*3),-.20*i,z),(3.12,1.45-i*.13,chord),"wing")
            horn(fin,[(s*.5,0,-2),(s*8,-.45,1.8),(s*16,-.92,9.4)],[1.5,1],"spar")
            bones[label]=fin
            for title,clip in animations.items():
                flying=title.split(".")[-1].lower() in ("flap","fly","hover","flyup","takeoff","land","glide","dive")
                end=clip.get("animation_length",1)
                clip["bones"][label]={"rotation":{str(t*end):[0,s*(-12 if flying else -44),s*(a if flying else 21)]
                                                 for t,a in ((0,-7),(.5,12),(1,-7))}}
    geometry["description"].update(texture_width=128,texture_height=128)
    geometry["bones"]=list(bones.values())
    wings[species]=replace(wings[template],flank=("Body",0,"Body",0))

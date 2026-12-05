"""Bake the playable dragon coats. Blender -b -P this_file -- <isleofberk assets> <dragon asset folder>."""
import math
from pathlib import Path
import struct
import sys
import zlib

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector


SIZE = 128
# Accent, shadow, scale spacing along the body, marking family.
STYLES = {
    "night_fury": ("7896ad", "293344", 19, "stars"),
    "light_fury": ("a1cfe0", "837eaa", 20, "pearl"),
    "night_light": ("9ebbd1", "494663", 18, "pearl"),
    "deadly_nadder": ("f2c46b", "343f66", 17, "ocelli"),
    "gronckle": ("d99c6c", "51434d", 13, "basalt"),
    "nightmare": ("ffa754", "4e2936", 17, "ember"),
    "skrill": ("b8a9f3", "3d365a", 18, "thunder"),
    "speed_stinger": ("9bd1ac", "304d4d", 16, "bands"),
    "speed_stinger_leader": ("f4b274", "514250", 15, "bands"),
    "stinger": ("ceb669", "41374e", 14, "bands"),
    "terrible_terror": ("d0d782", "47405d", 19, "ocelli"),
    "terrible_terror_titan_wing": ("f9cb79", "52445c", 16, "ocelli"),
    "triple_stryke": ("e3ae79", "483953", 16, "armour"),
    "zippleback": ("b3d983", "3a514f", 15, "marble"),
}
SOURCE_NAME = {"night_light":"dart", "nightmare":"hookfang", "stinger":"wildroar",
               "terrible_terror_titan_wing":"titan_wing", "zippleback":"fart_n_sniff"}
FAMILY = {"speed_stinger_leader":"speed_stinger", "terrible_terror_titan_wing":"terrible_terror"}


def read_image(path):
    image=bpy.data.images.load(str(path))
    try:
        image.colorspace_settings.name="Non-Color"
        image.alpha_mode="CHANNEL_PACKED"
        width,height=image.size
        values=np.empty(width*height*4,np.float32)
        image.pixels.foreach_get(values)
        return values.reshape(height,width,4)[::-1].copy()*255
    finally:
        bpy.data.images.remove(image)


def save_image(path, rgba):
    def chunk(tag, data):
        return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data))
    rows=b"".join(b"\0"+row.tobytes() for row in rgba)
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",SIZE,SIZE,8,6,0,0,0))+
                     chunk(b"IDAT",zlib.compress(rows,9))+chunk(b"IEND",b""))


def area_sample(source):
    # Box coverage with premultiplied color, also for non-integer aspect changes.
    def weights(length):
        edges=np.linspace(0,length,SIZE+1)
        cells=np.arange(length)
        return (np.minimum(edges[1:,None],cells+1)-np.maximum(edges[:-1,None],cells)).clip(0)/(length/SIZE)
    h,w=source.shape[:2]
    premul=source.copy()
    premul[:,:,:3]*=premul[:,:,3:]/255
    sample=np.einsum("yi,ijc,xj->yxc",weights(h),premul,weights(w),optimize=True)
    sample[:,:,:3]*=255/np.maximum(sample[:,:,3:],.001)
    return sample


def role(name):
    n=name.lower()
    if any(s in n for s in ("eye","pupil","teeth","tooth","tongue","mouthinside")):return 6
    if any(s in n for s in ("saddle","bag","belt","strap")):return 6
    if any(s in n for s in ("horn","claw","spike","tusk","stinger","spine")):return 5
    if any(s in n for s in ("rib.","finger","wingarm","wingfarm","wingbone")):return 2
    if any(s in n for s in ("wing","membrane","wmem","fin","flap")):return 4
    if any(s in n for s in ("jaw","head","muzzle","snout","nose","neck")):return 3
    return 1


def map_rig(path):
    # Rasterize the shipped rest mesh so pigment follows the animal across UV islands.
    # Eyes and spines take priority where the model reuses part of a body island.
    ranks=np.zeros((SIZE,SIZE),np.int8)
    coords=np.zeros((SIZE,SIZE,3))
    normal=np.zeros_like(coords)
    matrices=[]
    with path.open("rb") as file:
        magic,count,_=struct.unpack("<4sII",file.read(12))
        assert magic==b"DRG1"
        for _ in range(count):
            name=file.read(int.from_bytes(file.read(2),"little")).decode()
            parent,*pose=struct.unpack("<i10f",file.read(44))
            local=Matrix.LocRotScale(Vector(pose[:3]),Quaternion((pose[6],*pose[3:6])),Vector(pose[7:]))
            world=matrices[parent]@local if parent>=0 else local
            matrices.append(world)
            length=int.from_bytes(file.read(4),"little")
            vertices=np.frombuffer(file.read(36*length),dtype="<f4").reshape(-1,3,9)
            transform=np.asarray(world)
            part=role(name)
            for tri in vertices:
                uv=tri[:,6:8]*SIZE
                lo=np.maximum(0,np.ceil(uv.min(0)-.5).astype(int))
                hi=np.minimum(SIZE,np.floor(uv.max(0)-.5).astype(int)+1)
                if np.any(hi<=lo):continue
                a,b=uv[1]-uv[0],uv[2]-uv[0]
                det=a[0]*b[1]-a[1]*b[0]
                if abs(det)<1.e-7:continue
                y,x=np.mgrid[lo[1]:hi[1],lo[0]:hi[0]]
                u=x+.5-uv[0,0];v=y+.5-uv[0,1]
                s=(u*b[1]-v*b[0])/det;t=(a[0]*v-a[1]*u)/det
                hit=(s>=-.0001)&(t>=-.0001)&(s+t<=1.0001)&(ranks[y,x]<=part)
                if not np.any(hit):continue
                pos=tri[:,:3]@transform[:3,:3].T+transform[:3,3]
                target=(y[hit],x[hit])
                coords[target]=pos[0]+s[hit,None]*(pos[1]-pos[0])+t[hit,None]*(pos[2]-pos[0])
                normal[target]=transform[:3,:3]@tri[0,3:6]
                ranks[target]=part
    # Copy the nearest classified texel into gutters for oblique and narrow faces.
    for _ in range(2):
        previous=ranks.copy()
        for axis,shift in ((0,1),(0,-1),(1,1),(1,-1)):
            rr=np.roll(previous,shift,axis)
            target=(ranks==0)&(rr!=0)
            target[[0,-1],:] = False;target[:,[0,-1]]=False
            coords[target]=np.roll(coords,shift,axis)[target]
            normal[target]=np.roll(normal,shift,axis)[target]
            ranks[target]=rr[target]
    body=coords[(ranks==1)|(ranks==3)]
    lo,hi=np.percentile(body,[2,98],axis=0)
    return ranks,(coords-(hi+lo)*.5)/max(.1,hi[2]-lo[2]),normal


def mix(a,b,mask):
    return a+(b-a)*np.asarray(mask)[...,None]


def paint(source, layout, style):
    parts,p,n=layout
    accent,shadow,freq,motif=style
    accent,shadow=(np.array(list(bytes.fromhex(s)),float) for s in (accent,shadow))
    original=source
    source=area_sample(original)
    base=source[:,:,:3]
    # Preserve tiny high-contrast pupils which would otherwise average into the iris.
    protected=parts==6
    sy=((np.arange(SIZE)+.5)*original.shape[0]/SIZE).astype(int)
    sx=((np.arange(SIZE)+.5)*original.shape[1]/SIZE).astype(int)
    nearest=original[sy[:,None],sx]
    sharp=protected&(nearest[:,:,3]>128)
    base[sharp]=nearest[:,:,:3][sharp]
    xx,y,z=p[:,:,0],p[:,:,1],p[:,:,2]
    x=np.abs(xx)
    # Lay overlapping scales along the length; carry their rows around both flanks.
    across=(x*n[:,:,1] + y*np.abs(n[:,:,0]))
    wy,wx=np.indices(parts.shape)
    along=z*freq+.26*np.sin(across*14)
    row=across*freq*1.6
    col=(along+.5*(np.floor(row)%2))%1
    shield=(row%1)-(.25+.58*(1-np.abs(2*col-1)))
    size=(.85+.15*np.cos(z*12))
    groove=np.exp(-(shield/.17)**2)*size
    glint=np.exp(-((shield+.19)/.15)**2)*(1-col*.62)
    phase=(wx*.43+wy*.17)
    rgb=base.copy()
    luma=base@np.array([.26,.55,.19])
    ink=mix(base*.57,shadow,.28)
    pearl=mix(base,accent,.45)+19
    hide=(parts==1)|(parts==3)
    rgb=mix(rgb,ink,hide*(.10+.68*groove))
    rgb=mix(rgb,pearl,hide*(.12+.61*glint))
    wave=np.sin(z*30+across*33+2*np.sin(z*15))
    if motif=="stars":
        mark=(np.cos(z*100+np.sin(row)*1.9)*np.cos(across*119)>.85)&(y>-.03)
    elif motif=="pearl":
        mark=(np.abs(wave-.45)<.28)&(glint>.26)
    elif motif=="ocelli":
        ring=((along*.44)%1-.5)**2+((row*.44)%1-.5)**2
        mark=(ring>.059)&(ring<.131)
    elif motif=="basalt":
        mark=(groove>.45)&(np.cos(along*1.9-row*2.7)>.47)
    elif motif=="ember":
        mark=np.abs(np.sin(z*35-10*across+1.8*np.sin(across*45)+np.sin(z*12)))<.24
    elif motif=="thunder":
        mark=np.abs((along*.62+(np.abs((across*12)%1-.5))*.98)%1-.48)<.074
    elif motif=="bands":
        mark=np.abs((along*.46+across*2.4)%1-.5)<.093
    elif motif=="armour":
        mark=(glint>.51)&(((np.floor(row)+np.floor(along))%3)==0)
    else:
        mark=np.abs(np.sin(z*47+2.2*np.sin(across*29+z*8)))<.21
    rgb=mix(rgb,accent,hide*mark*(.25+.14*(parts==1)))
    # Broader, pale ventral plates, scored across the belly instead of both sides.
    belly=(n[:,:,1]<-.65)&hide
    band=(along*1.12+.64*x*freq)%1
    ventral=mix(base,base*.76+np.array([45,37,33]),.53)
    ventral=mix(ventral,ink,(band<.21)*.45)
    rgb=mix(rgb,ventral,belly*.84)
    # Thin veins fan toward the wingtip and branch obliquely between the spars.
    theta=np.arctan2(z+.05,x+.035)
    fan=theta*5.6 + .28*np.sin(x*14+z*7)
    vein=np.abs((fan+.5)%1-.5)
    twig=np.abs((2.2*fan+x*13+z*4)%1-.5)
    film=mix(base,shadow,.19)
    film=mix(film,accent,.10+.10*(np.cos(fan*math.tau)*.5+.5))
    film=mix(film,ink,(vein<.05)*.69+(twig<.035)*(vein>.12)*.42)
    film=mix(film,pearl,((vein>=.05)&(vein<.095))*.46)
    rgb=mix(rgb,film,parts==4)
    ridges=(np.cos((z*freq*.63+y*9+x*14)*math.tau)*.5+.5)**3
    rgb=mix(rgb,mix(base*.79,pearl,.14+.59*ridges),(parts==5)|(parts==2))
    # Keep the authored pupils, teeth and tack legible at the smaller atlas size.
    rgb=mix(rgb,base,parts==6)
    rgb+=((parts!=6)*(parts!=0)*(1.5*np.cos(phase)+1.1*np.sin(phase*2)))[:,:,None]
    rgb=mix(rgb,base,(luma<7)*.60)
    # A cutout stays a cutout in Blender as well as in the game's shadow pass.
    alpha=source[:,:,3]
    if np.all((original[:,:,3]<1)|(original[:,:,3]>254)):
        alpha=np.where(alpha>=.4*255,255,0)
    return np.dstack((rgb,alpha)).clip(0,255).round().astype(np.uint8)


def bake(source,game):
    done=set()
    for name,style in STYLES.items():
        family=FAMILY.get(name,name)
        layout=map_rig(game/(name+".rig"))
        options=(game/(name+".skins")).read_text(encoding="utf8").splitlines()
        for target in [Path(name+".png"),*(Path(p) for p in options if p)]:
            if target in done:continue
            done.add(target)
            stem=SOURCE_NAME.get(name,name) if target.parent==Path(".") else target.stem
            if target.parent==Path("skins"):stem=stem.removeprefix(family+"_")
            path=source/"textures/dragons"/family/(stem+".png")
            pixels=read_image(path)
            layer=path.with_stem(stem+"_membranes")
            if family=="deadly_nadder" and layer.is_file():
                top=read_image(layer)
                pixels[:,:,:3]=mix(pixels[:,:,:3],top[:,:,:3],top[:,:,3]/255)
                pixels[:,:,3]=np.maximum(pixels[:,:,3],top[:,:,3])
            save_image(game/target,paint(pixels,layout,style))
        print("Painted",name,len(options)+1,"coats",flush=True)
    print("Painted",len(done),"distinct 128px textures",flush=True)


def pack_model(name, original, destination, game):
    """Replace only playable coat images. Keep all actions, modifiers and rig data."""
    bpy.ops.wm.open_mainfile(filepath=str(original))
    family=FAMILY.get(name,name)
    paths={SOURCE_NAME.get(name,name):game/(name+".png"),name:game/(name+".png")}
    for rel in (game/(name+".skins")).read_text(encoding="utf8").splitlines():
        target=Path(rel)
        key=target.stem.removeprefix(family+"_") if target.parent==Path("skins") else target.stem
        paths[key]=game/target
    for image in list(bpy.data.images):
        key=Path(image.filepath).stem
        if key not in paths:continue
        path=paths[key]
        original_name=image.name
        new=bpy.data.images.load(str(path))
        new.pack();new.use_fake_user=image.use_fake_user
        image.user_remap(new)
        bpy.data.images.remove(image)
        new.name=original_name
    destination.parent.mkdir(parents=True,exist_ok=True)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(destination))


if __name__=="__main__":
    args=[Path(arg).resolve() for arg in sys.argv[sys.argv.index("--")+1:]]
    source,game=args[:2]
    bake(source,game)
    if len(args)==4:
        for name in STYLES:pack_model(name,args[2]/(name+".blend"),args[3]/(name+".blend"),game)

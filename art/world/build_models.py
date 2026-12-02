"""Export placeable, textured glTF 2.0 models with a bottom-centre placement pivot."""
from collections import defaultdict
from pathlib import Path
import json
import math
import struct
from timber_profile import timber_profile

DEST=Path(__file__).resolve().parents[2]/"assets/models/blocks"
# CCW viewed from outside. Right-handed, Y up, +Z towards the viewer.
FACES=(
    ((-1,0,0),(0,1,5,4)), ((1,0,0),(3,2,6,7)),
    ((0,0,-1),(2,0,4,6)), ((0,0,1),(1,3,7,5)),
    ((0,1,0),(4,5,7,6)), ((0,-1,0),(0,2,3,1)),
)


class Model:
    def __init__(self):
        self.parts=defaultdict(list)
        self.leaf_cells=[]

    def box(self, centre, size, sides, top=None, bottom=None, repeat=None):
        x,y,z=centre; w,h,d=size
        corners=[(x+i*w/2,y+j*h/2,z+k*d/2) for j in (-1,1) for i in (-1,1) for k in (-1,1)]
        for (normal,order),mat in zip(FACES,(sides,)*4+(top or sides,bottom or sides)):
            nx,ny,nz=normal
            width, height = (d,h) if nx else (w,d) if ny else (w,h)
            # Whole tiles for an individual dressed stone. Continuous texel density
            # for long walls, foliage clusters, rock faces and timber.
            u,v=(width/repeat,height/repeat) if repeat else (1,1)
            uv=((0,1),(u,1),(u,1-v),(0,1-v))
            if ny:
                uv=[((corners[i][0]-x+w/2)/w*u,(corners[i][2]-z+d/2)/d*v) for i in order]
            self.parts[mat].extend((corners[i],normal,tex) for i,tex in zip(order,uv))
        return self

    def timber(self,width,height):
        # Bottom-centred, four circular corner arcs with uninterrupted grain along each face.
        ring=timber_profile(width)
        for i,(x,z) in enumerate(ring):
            xx,zz=ring[(i+1)%len(ring)]
            length=math.hypot(xx-x,zz-z)
            normal=((zz-z)/length,0,(x-xx)/length)
            u0=(z if abs(normal[0])>.7 else x)/width+.5
            u1=(zz if abs(normal[0])>.7 else xx)/width+.5
            for pos,uv in zip(((x,0,z),(x,height,z),(xx,height,zz),(xx,0,zz)),((u0,1),(u0,1-height/width),(u1,1-height/width),(u1,1))):
                self.parts["bark"].append((pos,normal,uv))
        for level,ny in ((height,1),(0,-1)):
            loop=ring[::-1] if ny==1 else ring
            for i in range(1,len(loop)-2,2):
                for x,z in (loop[0],loop[i],loop[i+1],loop[i+2]):
                    self.parts["endgrain"].append(((x,level,z),(0,ny,0),(x/width+.5,z/width+.5)))
        return self

    def write(self,name):
        data=bytearray()
        gl={"asset":{"version":"2.0","generator":"Ashen Wilds block workshop"},
            "scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":name,"mesh":0}],
            "meshes":[{"name":name,"primitives":[]}],"buffers":[],"bufferViews":[],"accessors":[],
            "materials":[],"textures":[],"images":[],
            "samplers":[{"magFilter":9728,"minFilter":9986,"wrapS":10497,"wrapT":10497}]}
        def accessor(values,kind,fmt,ctype,target,position=False):
            while len(data)%4: data.append(0)
            offset=len(data)
            for v in values: data.extend(struct.pack("<"+fmt,*v))
            view=len(gl["bufferViews"])
            gl["bufferViews"].append({"buffer":0,"byteOffset":offset,"byteLength":len(data)-offset,"target":target})
            item={"bufferView":view,"count":len(values),"componentType":ctype,"type":kind}
            if position:
                item.update(min=list(map(min,zip(*values))),max=list(map(max,zip(*values))))
            gl["accessors"].append(item)
            return len(gl["accessors"])-1
        for slot,(mat,vertices) in enumerate(self.parts.items()):
            png="coals" if mat=="lantern" else mat
            gl["images"].append({"uri":"../../textures/world/tiles/"+png+".png"})
            gl["textures"].append({"sampler":0,"source":slot})
            material={"name":mat,"pbrMetallicRoughness":{"baseColorTexture":{"index":slot},
                      "metallicFactor":0,"roughnessFactor":{"bronze":.4,"lantern":.3}.get(mat,1.)}}
            if mat in ("leaves","needles"):
                material.update(alphaMode="MASK",alphaCutoff=.40,doubleSided=True)
            if mat in ("coals","lantern"):
                strength=3.8 if mat=="coals" else 1.4
                gl["extensionsUsed"]=["KHR_materials_emissive_strength"]
                material.update(emissiveFactor=[1,.25,.04],emissiveTexture={"index":slot},
                                extensions={"KHR_materials_emissive_strength":{"emissiveStrength":strength}})
            gl["materials"].append(material)
            pos,norm,uv=map(list,zip(*vertices))
            attrs={"POSITION":accessor(pos,"VEC3","3f",5126,34962,True),
                   "NORMAL":accessor(norm,"VEC3","3f",5126,34962),
                   "TEXCOORD_0":accessor(uv,"VEC2","2f",5126,34962)}
            indices=[(start+i,) for start in range(0,len(pos),4) for i in (0,1,2,0,2,3)]
            gl["meshes"][0]["primitives"].append({"attributes":attrs,"material":slot,
                    "indices":accessor(indices,"SCALAR","H",5123,34963)})
        for position,size in self.leaf_cells:
            gl["scenes"][0]["nodes"].append(len(gl["nodes"]))
            gl["nodes"].append({"name":"AshenLeafCell","translation":position,"scale":[size]*3})
        gl["buffers"]=[{"byteLength":len(data)}]
        while len(data)%4: data.append(0)
        header=json.dumps(gl,separators=(",",":")).encode("utf-8")
        header+=b" "*(-len(header)%4)
        (DEST/(name+".glb")).write_bytes(struct.pack("<4sIII4s",b"glTF",2,28+len(header)+len(data),
                len(header),b"JSON")+header+struct.pack("<I4s",len(data),b"BIN\0")+data)


def block(mat,top=None,bottom=None):
    return Model().box((0,.5,0),(1,1,1),mat,top,bottom)


def leaf_cell(model,material,x,y,z,size=1,variant=0):
    # Two axial and two diagonal sheets share a voxel. A second, shorter
    # crossing sits lower and leans the opposite way. All corners stay in-cell.
    for layer in range(2):
        for direction in range(4):
            angle=direction*math.pi/4
            dx,dz=math.cos(angle),math.sin(angle)
            nx,nz=-dz,dx
            lean=(1 if (layer+direction+variant)%2 else -1)*(.085 if layer==0 else .12)
            spread=min((.5-abs(lean*n))/abs(d) for d,n in ((dx,nx),(dz,nz)) if abs(d)>.0001)
            mid=(-.065 if direction%2 else .065)*layer
            points=[]
            for side,high in ((-1,0),(1,0),(1,1),(-1,1)):
                offset=lean*(2*high-1)+mid
                half=spread*(.82 if layer else 1)
                yy=(.08+.72*high) if layer else high
                points.append((x+size*(dx*side*half+nx*offset),y+size*yy,
                               z+size*(dz*side*half+nz*offset)))
            a,b,c=points[:3]
            u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]
            n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
            length=math.sqrt(sum(k*k for k in n))
            uv=((0,1),(1,1),(1,0),(0,0))
            if (direction+variant)%2: uv=[(1-u,v) for u,v in uv]
            model.parts[material].extend((p,tuple(k/length for k in n),t) for p,t in zip(points,uv))
    return model


def leaf_cluster():
    return leaf_cell(Model(),"leaves",0,0,0)


def tree(oak):
    m=Model()
    h=6.4 if oak else 7.1
    m.timber(.76,h)
    # Integer-cell crowns preserve the block silhouette while leaving apertures
    # through the sheets. A pine tapers in tiers; the oak has offset shoulders.
    size=1.22
    layers=([(-1,0,1),(0,0,2),(0,0,2),(1,0,1)] if oak else
            [(0,0,2),(0,0,2),(0,0,1),(0,0,1),(0,0,0)])
    for level,(ox,oz,radius) in enumerate(layers):
        for ix in range(-radius,radius+1):
            for iz in range(-radius,radius+1):
                if radius and abs(ix)+abs(iz)>radius+int(oak and level==2):continue
                m.leaf_cells.append(([(ix+ox)*size,(3.2 if oak else 2.2)+level*size,(iz+oz)*size],size))
                leaf_cell(m,"leaves" if oak else "needles",(ix+ox)*size,
                          (3.2 if oak else 2.2)+level*size,(iz+oz)*size,size,(ix+3*iz+level)%4)
    return m


def pier():
    m=Model()
    m.box((0,.17,0),(1.08,.34,1.16),"masonry")
    m.box((0,.395,0),(.90,.11,1.),"carved")
    for i in range(4):
        m.box((0,.45+.173+i*.35,0),(.77,.346,.86),"masonry")
    for side in (-1,1):
        m.box((0,1.27,side*.438),(.43,.91,.02),"masonry")
        m.box((0,1.27,side*.452),(.39,.85,.014),"votive")
    m.box((0,1.91,0),(.87,.12,.97),"masonry")
    m.box((0,2.055,0),(1.07,.17,1.10),"carved")
    m.box((0,2.16,0),(1.12,.04,1.14),"masonry")
    return m


def arch(ruin):
    # A four-metre corbelled bay built of contiguous, square-ended voussoirs.
    m=Model()
    bands=[(0,.46,1.70,2.22),(.46,.88,1.56,2.15),(.88,1.24,1.33,2.0),
           (1.24,1.55,1.06,1.80),(1.55,1.80,.73,1.55),(1.80,1.99,.39,1.18)]
    for side in (-1,1):
        for i,(low,high,inner,outer) in enumerate(bands):
            if ruin and ((side==-1 and i>=2) or (side==1 and i>=5)): continue
            outer=min(outer,2.)
            m.box((side*(inner+outer)*.5,(low+high)*.5,0),(outer-inner,high-low,.82),"masonry")
    if not ruin:
        m.box((0,2.045,0),(1.67,.15,.84),"masonry")
        m.box((0,1.96,0),(.45,.30,.94),"carved")
        m.box((0,2.16,0),(.56,.10,1.),"masonry")
    return m


def retaining():
    m=Model()
    for row in range(4):
        sizes=(.50,.99,.50) if row%2 else (.995,.995)
        start=-1
        for width in sizes:
            low=0 if row==0 else row*.5+.002
            high=2 if row==3 else (row+1)*.5-.002
            m.box((start+width/2,(low+high)/2,0),(width,high-low,1.55),"masonry")
            start+=width+.005
    return m


def tower():
    m=Model()
    m.box((0,5.35,0),(3.5,10.7,3.7),"masonry",repeat=1.85)
    m.box((0,10.84,0),(3.8,.28,4.),"carved")
    m.box((0,11.49,0),(3.6,1.02,3.8),"masonry",repeat=1.85)
    for x in (-.72,.72):
        m.box((x,9.35,1.86),(.44,1.58,.08),"bronze")
        m.box((x,9.36,1.91),(.24,1.18,.04),"lantern")
    for i in range(4):
        w=4.4-i
        m.box((0,12.55+1.1*i,0),(w,1.1,w),"slate",repeat=1.25)
    return m


def brazier():
    m=Model()
    m.box((0,.095,0),(.56,.19,.56),"masonry")
    m.box((0,.2275,0),(.51,.075,.51),"carved"); m.box((0,.29,0),(.39,.05,.39),"bronze")
    m.box((0,.52,0),(.30,.41,.30),"masonry"); m.box((0,.735,0),(.38,.05,.38),"carved")
    m.box((0,.79,0),(.50,.06,.50),"bronze"); m.box((0,.88,0),(.56,.12,.56),"bronze")
    m.box((0,.949,0),(.60,.038,.60),"bronze")
    m.box((0,.972,0),(.46,.026,.46),"coals")
    for k in (-1,1):
        m.box((0,.52,k*.154),(.047,.20,.012),"coals")
        m.box((k*.154,.52,0),(.012,.20,.047),"coals")
    return m


if __name__=="__main__":
    DEST.mkdir(parents=True,exist_ok=True)
    models={"grass_block":block("grass_bank","grass","cliff"),"cliff_block":block("cliff"),"log":Model().timber(1,1),
            "masonry_block":block("masonry"),"roof_block":block("slate"),
            "boulder":Model().box((0,.65,0),(2,1.3,2),"cliff").box((.46,1.68,0),(1,.76,1.82),"cliff"),
            "pine":tree(False),"oak":tree(True),"arcade_pier":pier(),"arcade_arch":arch(False),"broken_arch":arch(True),
            "wall_bay":retaining(),"coping":Model().box((0,.11,0),(2,.22,1.63),"carved","masonry"),
            "watchtower":tower(),"brazier":brazier()}
    for key,top in (("terrace_slab","flagstone"),("weathered_slab","weathered"),("wayfinder_slab","sealstone")):
        models[key]=Model().box((0,.34,0),(1.596,.68,.958),"masonry",top=top)
    for name,model in models.items(): model.write(name)
    (DEST/"catalog.txt").write_text("\n".join(sorted(p.stem for p in DEST.glob("*.glb")))+"\n",encoding="ascii")

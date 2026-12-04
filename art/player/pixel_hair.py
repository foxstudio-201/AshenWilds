"""Player hairstyles in the sculpt's 4 cm grid. Each editable voxel has six outward faces."""
import json
import math
from functools import lru_cache
from pathlib import Path

base=json.loads(Path(__file__).with_name("pixel_head.json").read_text())
ears=("Tai","Tai_elf","Tai_elf_1","Tai_quy","Tai_quy_1")
CELL=.04
STYLE_COUNT=17
# Lower edges in voxel rows for the existing catalog. Styles keep their saved indices.
# The front offsets run left to right over the eleven bang columns.
FRONT=(
    (0,0,0,0,0,0,0,0,0,0,0), (-1,-1,0,1,2,1,0,-1,-1,-2,-2),
    (2,2,1,1,0,-1,-1,-1,-2,-1,0), (0,1,1,0,0,1,1,0,0,1,0),
    (1,2,2,2,1,1,2,2,2,2,1), (2,2,1,1,2,2,2,1,2,2,2),
    (0,0,-1,0,1,1,1,0,-1,0,0), (0,1,2,1,0,1,2,1,0,1,0),
    (-1,0,0,1,2,2,1,0,0,0,-1), (1,0,-1,-2,1,2,1,0,-1,0,1),
    (-1,0,0,-1,0,-1,0,-1,0,0,-1), (1,2,0,1,1,2,0,2,2,1,2),
    (0,-1,-1,0,1,2,1,1,2,1,1),
    (0,0,0,0,0,0,0,0,0,0,0), (0,-1,-2,-1,0,1,2,2,1,1,0),
    (0,1,1,2,2,1,0,0,1,1,0), (-1,0,1,2,2,1,2,2,1,0,-1))
SIDE=(0,0,1,1,1,2,-2,1,0,0,-2,2,-1,0,-1,0,0)
BACK=(0,1,1,1,2,3,-4,2,1,1,-2,2,-1,0,0,0,1)

@lru_cache(maxsize=1)
def crown():
    """Read the silhouette and fringe heights from the reference mesh, in whole cells."""
    mesh=base["toc_mau"];points=mesh["points"]
    columns={}
    for face in mesh["faces"]:
        for i in range(1,len(face)-1):
            a,b,c=(points[k] for k in (face[0],face[i],face[i+1]))
            ux,uy=b[0]-a[0],b[1]-a[1];vx,vy=c[0]-a[0],c[1]-a[1]
            det=ux*vy-uy*vx
            if abs(det)<1e-10:continue
            for x in range(math.ceil(min(a[0],b[0],c[0])/CELL),math.floor(max(a[0],b[0],c[0])/CELL)+1):
                for y in range(math.ceil(min(a[1],b[1],c[1])/CELL),math.floor(max(a[1],b[1],c[1])/CELL)+1):
                    dx,dy=x*CELL+.000117-a[0],y*CELL+.000129-a[1]
                    u,v=(dx*vy-dy*vx)/det,(ux*dy-uy*dx)/det
                    if u>=0 and v>=0 and u+v<=1:
                        columns.setdefault((x,y),[]).append(a[2]+u*(b[2]-a[2])+v*(c[2]-a[2]))
    return {xy:(round(min(z)/CELL),round(max(z)/CELL)-1) for xy,z in columns.items()}

@lru_cache(maxsize=STYLE_COUNT)
def hair_sections(style):
    idx=style-1
    if not 0<=idx<STYLE_COUNT:raise ValueError(style)
    cells=set()
    def column(x,y,bottom,top):
        cells.update((x,y,z) for z in range(bottom,top+1))
    for (x,y),(bottom,top) in crown().items():
        rim=any((x+dx,y+dy) not in crown() for dx,dy in ((1,0),(-1,0),(0,1),(0,-1)))
        if rim:
            if bottom>46:bottom=44 if y<0 else 42
            if y<=-5:bottom+=FRONT[idx][max(0,min(10,x+5))]
            elif y>=4:bottom+=BACK[idx]
            else:bottom+=SIDE[idx]
        else:bottom=min(bottom,47)
        # Run a riser down to the next column so each stepped panel shares an edge.
        adjacent=[crown()[xy][1] for xy in ((x-1,y),(x+1,y),(x,y-1),(x,y+1)) if xy in crown()]
        column(x,y,min(bottom,top,*adjacent),top)
    if style in (14,15,16):
        # Layer the nape in depth. The centre hem hangs lowest. Leave the ears exposed.
        for x in range(-5,6):
            edge=abs(x)
            hem=(25+edge//2 if style==14 else 28+edge+(x+5)//4 if style==15 else 26+edge//2)
            rear=6 if edge<=4 else 5
            for z in range(hem,47):
                # Step inward under the skull to lie against the neck and back at rest.
                depth = rear - int(z<38) - int(z<36)
                cells.add((x,depth,z))
                if z>=hem+1+edge%2:cells.add((x,depth-1,z))
                if style==15 and hem+4+edge//2<=z<=42:cells.add((x,depth+1,z))
        for side in (-1,1):
            column(side*5,-5,29 if style==14 else 32 if style==15 else 36,46)
            column(side*5,-6,31 if style==14 else 35 if style==15 else 38,45)
    sections={"fringe":cells}
    # Ties occupy one horizontal voxel row. A gathered bridge joins the scalp
    # to one face of the tie; the independently sprung lock begins on the other.
    layouts={
        4:[(0,7,44,8)], 5:[(0,4,50,5)], 8:[(0,8,47,14)],
        9:[(-6,6,46,10),(6,6,46,10)], 13:[(-6,6,45,15)],
        16:[(0,8,46,11)], 17:[(-6,6,45,16),(6,6,45,16)]}
    def disk(x,y,z,r):
        return {(x+dx,y+dy,z) for dx in range(-r,r+1) for dy in range(-r,r+1)
                if dx*dx+dy*dy<=(r+.4)**2}
    for x,y,z,length in layouts.get(style,()):
        suffix=(".L" if x>0 else ".R") if len(layouts[style])>1 else ""
        bun=style==5
        side=(x>0)-(x<0)
        near_x=x-side*2
        near_y=max(2,y-3)
        for i in range(5):
            t=i/4
            level=round(48+(z+(-1 if bun else 1)-48)*t)
            cx=round(near_x+(x-near_x)*t);cy=round(near_y+(y-near_y)*t)
            cells.update(disk(cx,cy,level,1))
            if i<4:cells.update(disk(cx,cy,level+1,1))
        band=disk(x,y,z,1)
        lock=set()
        for i in range(length):
            level=z+(i+1 if bun else -i-1)
            if bun:
                lock.update(disk(x,y+int(i>0),level,(1,2,3,2,1)[i]))
            elif style in (4,13,17):
                # Alternating offset lobes give the braid a woven silhouette.
                cy=y+min(2,(i+1)//3);cx=x+side*min(1,i//4)
                lock.update(disk(cx+(i//2)%2,cy,level,0 if i==length-1 else 1))
            else:
                cy=y+min(3,(i+1)//3);cx=x+side*min(2,i//3)
                radius=2 if 2<=i<length-3 else (0 if i==length-1 else 1)
                lock.update(disk(cx,cy,level,radius))
        cells.difference_update(band|lock)
        sections["band"+suffix]=band
        sections[("bun" if bun else "tail")+suffix]=lock
    return sections

def haircut_cells(style):
    return set().union(*hair_sections(style).values())

def cut(style,section="fringe"):
    if section=="lining":
        original=base["toc_mau"]
        return original["points"],original["faces"]
    cells=hair_sections(style)[section];points=[];faces=[]
    for cell in sorted(cells):
        indices={}
        for axis,u,v in ((0,1,2),(1,2,0),(2,0,1)):
            for sign in (-1,1):
                quad=[]
                for du,dv in ((0,0),(1,0),(1,1),(0,1))[::sign]:
                    corner=list(cell);corner[axis]+=int(sign>0);corner[u]+=du;corner[v]+=dv
                    key=tuple(corner)
                    if key not in indices:
                        indices[key]=len(points)
                        points.append(((key[0]-.5)*CELL,(key[1]-.5)*CELL,key[2]*CELL))
                    quad.append(indices[key])
                faces.append(quad)
    return points,faces

def tone(face,points):
    x,y,z=[round(sum(points[i][k] for i in face)/(len(face)*CELL)) for k in range(3)]
    # Neighbouring cells share broader locks of colour with small discrete highlights.
    strand=(x*7+y*11+(z//4)*3)%9
    return max(0,min(7,2+strand//2+((x+2*y+z)%3-1)))

BOUNDS=(tuple(map(min,zip(*base["dau"]["points"]))),tuple(map(max,zip(*base["dau"]["points"]))))

def bind_point(p):
    lo,hi=BOUNDS
    return tuple(c+h*(2*(p[k]-lo[k])/(hi[k]-lo[k])-1)*sign
                 for k,c,h,sign in ((0,0,.212,1),(2,1.618,.218,1),(1,0,.165,-1)))

def hair_bind_point(p):
    lo,hi=BOUNDS
    scale=.424/(hi[0]-lo[0])
    x,y,z=((p[i]-(lo[i]+hi[i])/2)*scale for i in range(3))
    return (x,1.618+z,-y)

def wearables(parts,surface):
    for style in range(1,STYLE_COUNT+1):
        sections=list(hair_sections(style))
        if style==1:sections.insert(0,"lining")  # One shared head mesh for every non-bald style.
        for section in sections:
            pts,faces=cut(style,section);canonical=list(map(hair_bind_point,pts))
            ink="gold" if section.startswith("band") else "dye"
            dest=parts[f"Hair{style}|head|{ink}|{section}"]
            for face in faces:
                shade=tone(face,pts)
                surface(dest,"hair",[canonical[i] for i in face],[((shade+.5)/8,.5)]*4)
    for style,name in enumerate(ears,1):
        src=base[name];pts=src["points"];canonical=list(map(bind_point,pts))
        dest=parts[f"Ear{style}|head|dye"]
        for face in src["faces"]:
            x,y,z=(round(sum(pts[i][a] for i in face)/len(face)*24) for a in range(3))
            level=(31*x+17*y+13*z)%2
            surface(dest,"hair",[canonical[i] for i in face],[((6+level+.5)/8,.5)]*len(face))


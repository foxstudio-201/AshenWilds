"""Export rectilinear timber blocks on a 1/16 grid with square, matching sockets."""
from build_models import Model, DEST

SCALE=16
WIDTH=((6,4,2,1,1),(6,4,2,1))
LEVEL=((7,7,7,7,7),(5,3,2,1))

def link(root,stage,turn,rise,fork=False):
    occupied=set()
    wide,narrow=WIDTH[root][stage:stage+2]
    low,high=LEVEL[root][stage:stage+2]
    high+=rise*SCALE
    dx,dz=((0,1),(1,0),(0,-1))[turn+1]
    def fill(x0,y0,z0,x1,y1,z1):
        occupied.update((x,y,z) for x in range(max(-8,x0),min(8,x1))
                        for y in range(y0,y1) for z in range(max(-8,z0),min(8,z1)))
    def bar(a,b,r):
        # Axis-aligned timber with squared shoulders and broad overlaps at elbows.
        lo=[min(u,v)-r for u,v in zip(a,b)]
        hi=[max(u,v)+r for u,v in zip(a,b)]
        fill(*lo,*hi)
    middle=(wide+narrow)//2
    shelf=low+(high-low)//2
    bar((-8,low,0),(-4,low,0),wide)
    bar((-2,low,0),(-2,shelf,0),middle)
    bar((-2,shelf,0),(0,shelf,0),middle)
    bar((0,shelf,0),(0,high,0),narrow)
    bar((0,high,0),(dx*8,high,dz*8),narrow)
    if fork:
        bar((0,high,0),(8,high,0),narrow)
    return shell(occupied)

def shell(cells):
    # Merge coplanar exposed unit faces into quads. Internal overlaps never reach the GLB.
    model=Model()
    for axis,sign,u,v in ((0,1,1,2),(0,-1,2,1),(1,1,2,0),(1,-1,0,2),(2,1,0,1),(2,-1,1,0)):
        slices={}
        for p in cells:
            adj=list(p);adj[axis]+=sign
            if tuple(adj) in cells:continue
            plane=p[axis]+int(sign>0)
            slices.setdefault(plane,set()).add((p[u],p[v]))
        normal=tuple(sign if k==axis else 0 for k in range(3))
        for plane,surface in sorted(slices.items()):
            while surface:
                x,y=min(surface);width=1
                while (x+width,y) in surface:width+=1
                height=1
                while all((x+i,y+height) in surface for i in range(width)):height+=1
                for i in range(width):
                    for j in range(height):surface.remove((x+i,y+j))
                for a,b in ((x,y),(x+width,y),(x+width,y+height),(x,y+height)):
                    point=[0,0,0];point[axis]=plane;point[u]=a;point[v]=b
                    # Fixed texel density across every step, including partial-height pieces.
                    uv=((a-x)/max(16,width),1-(b-y)/max(16,height))
                    model.parts["bark"].append((tuple(n/SCALE for n in point),normal,uv))
    return model

if __name__=="__main__":
    names=set((DEST/"catalog.txt").read_text().split())
    shapes=[link(r,s,t,h) for r in range(2) for s in range(3) for t in (-1,0,1) for h in (-1,0,1)]
    shapes.extend(link(0,1,t,0,True) for t in (-1,1))
    shapes.extend(link(0,2,t,0,True) for t in (-1,1))
    shapes.append(link(0,3,0,0))
    for i,model in enumerate(shapes):
        name=f"tree_link_{i:02d}";model.write(name);names.add(name)
    (DEST/"catalog.txt").write_text("\n".join(sorted(names))+"\n","ascii")

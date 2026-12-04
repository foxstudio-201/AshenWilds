"""Check that every generated hair style closes the flat crown with an outward cap."""
from pathlib import Path
from collections import Counter
import contextlib
import io
import bpy
import math
import sys

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'art/player'))
from pixel_hair import BOUNDS,CELL,STYLE_COUNT,hair_bind_point,hair_sections
edge=CELL*.424/(BOUNDS[1][0]-BOUNDS[0][0])
asset=root/"assets/models/wardrobe/wardrobe.glb"
bpy.ops.wm.read_factory_settings(use_empty=True)
with contextlib.redirect_stdout(io.StringIO()):
    bpy.ops.import_scene.gltf(filepath=str(asset))

def covers_origin(points):
    a,b,c=points
    ax,az=a;bx,bz=b;cx,cz=c
    area=(bx-ax)*(cz-az)-(bz-az)*(cx-ax)
    if abs(area)<1e-10:return False
    u=((bx)*(cz)-(bz)*(cx))/area
    v=((cx)*(az)-(cz)*(ax))/area
    w=1-u-v
    return u>=-1e-5 and v>=-1e-5 and w>=-1e-5

for style in range(1,STYLE_COUNT+1):
    for section,cells in hair_sections(style).items():
        ink="gold" if section.startswith("band") else "dye"
        name=f"Hair{style}|head|{ink}|{section}"
        obj=next((o for o in bpy.data.objects if o.name==name or o.name.startswith(name+"|")),None)
        assert obj is not None and obj.type=="MESH",f"missing {name}"
        mesh=obj.data;mesh.calc_loop_triangles()
        covered=False
        faces=Counter()
        origin_z=hair_bind_point((0,0,0))[1]
        for triangle in mesh.loop_triangles:
            vertices=[obj.matrix_world @ mesh.vertices[i].co for i in triangle.vertices]
            lengths=sorted((vertices[i]-vertices[(i+1)%3]).length for i in range(3))
            assert max(abs(a-b) for a,b in zip(lengths,(edge,edge,edge*math.sqrt(2))))<1e-5,(name,lengths)
            normal=(vertices[1]-vertices[0]).cross(vertices[2]-vertices[0]).normalized()
            inside=(vertices[0]+vertices[1]+vertices[2])/3-normal*(edge*.25)
            cell=(math.floor(inside.x/edge+.5),math.floor(inside.y/edge+.5),math.floor((inside.z-origin_z)/edge))
            faces[cell,tuple(round(n) for n in normal)]+=1
            # The glTF authoring space is Y-up; Blender imports it as Z-up.
            if min(v.z for v in vertices)<1.836:continue
            normal=obj.matrix_world.to_3x3() @ triangle.normal
            if normal.z<=0:continue
            if covers_origin([(v.x,v.y) for v in vertices]):
                covered=True
        directions=[tuple(s*int(k==axis) for k in range(3)) for axis in range(3) for s in (-1,1)]
        expected={(cell,normal):2 for cell in cells for normal in directions}
        assert faces==expected,f"Hair{style}: a voxel face is missing, duplicated, or inward-facing"
        assert section!="fringe" or covered,f"Hair{style} has no outward-facing scalp cap over crown center"
print(f"PASS: all {STYLE_COUNT} styles have a closed crown and equal square cells.")

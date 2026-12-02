"""Check that every generated hair style closes the flat crown with an outward cap."""
from pathlib import Path
import contextlib
import io
import bpy
import math

root=Path(__file__).resolve().parents[1]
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

for style in range(1,14):
    name=f"Hair{style}|head|dye"
    obj=bpy.data.objects.get(name)
    assert obj is not None and obj.type=="MESH",f"missing {name}"
    mesh=obj.data;mesh.calc_loop_triangles()
    covered=False
    for triangle in mesh.loop_triangles:
        vertices=[obj.matrix_world @ mesh.vertices[i].co for i in triangle.vertices]
        # The glTF authoring space is Y-up; Blender imports it as Z-up.
        if max(abs(v.z-1.868) for v in vertices)>1e-4:continue
        normal=obj.matrix_world.to_3x3() @ triangle.normal
        if normal.z<.9:continue
        if covers_origin([(v.x,v.y) for v in vertices]):
            covered=True;break
    assert covered,f"Hair{style} has no outward-facing scalp cap over crown center"
print("PASS: all 13 hair styles have an outward-facing crown cap.")

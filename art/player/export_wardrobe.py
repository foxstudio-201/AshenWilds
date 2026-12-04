"""Export the worn meshes from an edited Wayfarer-Parts.blend in rest position."""
from pathlib import Path
import sys
import bpy

here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
from build_wardrobe import write_glb

def export(path):
    wardrobe=bpy.data.collections["Wardrobe styles"]
    bpy.data.objects["Armature"].data.pose_position="REST"
    for style in wardrobe.children:
        style.hide_viewport=False
    bpy.context.view_layer.update()
    deps=bpy.context.evaluated_depsgraph_get()
    unit=bpy.context.scene.unit_settings.scale_length
    geometry={}
    for style in wardrobe.children:
        for obj in style.objects:
            if obj.type!="MESH" or not obj.get("attachment_bone"):
                # The loose cloth is a rest-pattern reference for the runtime cloth solver.
                continue
            name=obj.name
            fields=name.split("|")
            if obj.name.endswith("|lining") and fields[0]!=style.name:continue  # Shared collection link.
            if len(fields)<3 or fields[0]!=style.name or fields[1]!=obj["attachment_bone"]:
                raise ValueError(f"Invalid wardrobe attachment name: {name}")
            evaluated=obj.evaluated_get(deps)
            mesh=evaluated.to_mesh()
            try:
                mesh.calc_loop_triangles()
                uv=mesh.uv_layers.active
                if not uv or not mesh.loop_triangles:
                    raise ValueError(f"Missing UV or triangles: {name}")
                transform=evaluated.matrix_world
                normal_matrix=transform.to_3x3().inverted().transposed()
                verts=[]
                for triangle in mesh.loop_triangles:
                    for loop in triangle.loops:
                        point=(transform@mesh.vertices[mesh.loops[loop].vertex_index].co)*unit
                        normal=(normal_matrix@mesh.corner_normals[loop].vector).normalized()
                        u,v=uv.data[loop].uv
                        verts.append(((point.x,point.z,-point.y),(normal.x,normal.z,-normal.y),(u,1-v)))
                geometry[name]=verts
            finally:
                evaluated.to_mesh_clear()
    if not geometry:
        raise ValueError("No clothing meshes in Wardrobe styles")
    temporary=path.with_suffix(".tmp")
    write_glb(geometry,temporary)
    temporary.replace(path)
    print(f"Exported {len(geometry)} attached meshes to {path}")

output=Path(sys.argv[sys.argv.index("--")+1]).resolve() if "--" in sys.argv else here.parents[1]/"assets/models/wardrobe/wardrobe.glb"
export(output)

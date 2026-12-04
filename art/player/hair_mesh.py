"""Build editable Blender hair meshes from the same integer cells as the wardrobe."""
import bpy
from mathutils import Vector
from pixel_hair import cut,tone,hair_sections,STYLE_COUNT

def replace_mesh(obj, style, units, palette, section="fringe"):
    points, faces=cut(style,section)
    mesh=bpy.data.meshes.new(f"Hair {style:02d} • square cells")
    transform=obj.matrix_world.inverted_safe()
    mesh.from_pydata([transform @ (Vector(p)*units) for p in points],[],faces)
    mesh.update()
    for material in palette:mesh.materials.append(material)
    for face in mesh.polygons:face.material_index=tone(face.vertices,points)
    previous=obj.data
    obj.data=mesh
    if not previous.users:bpy.data.meshes.remove(previous)
    if any(m.type=='ARMATURE' for m in obj.modifiers):
        head=obj.vertex_groups.get("head") or obj.vertex_groups.new(name="head")
        head.add(list(range(len(points))),1,'REPLACE')


def split_tied_sections(obj,style,units,palette):
    for section in hair_sections(style):
        if section=="fringe":continue
        name=f"{obj.name} - {section}"
        part=bpy.data.objects.get(name)
        if not part:
            part=obj.copy()
            part.name=name
            obj.users_collection[0].objects.link(part)
            if not obj.parent:part.hide_set(obj.hide_get())
        is_band=section.startswith("band")
        if is_band:
            spring=next((m for m in part.modifiers if m.type=="SOFT_BODY"),None)
            if spring:part.modifiers.remove(spring)
            material=bpy.data.materials.get("Hair tie - ochre")
            if not material:
                material=bpy.data.materials.new("Hair tie - ochre")
                material.diffuse_color=(.49,.31,.105,1)
                material.use_nodes=True
                shader=material.node_tree.nodes.get("Principled BSDF")
                shader.inputs["Base Color"].default_value=material.diffuse_color
                shader.inputs["Roughness"].default_value=.88
        replace_mesh(part,style,units,[material]*8 if is_band else palette,section)

def add_original_hair_base(rig):
    """One copy of the original toc_mau mesh, with the current dye palette."""
    first=bpy.data.objects["Hair 01" if rig else "toc_mau"]
    obj=bpy.data.objects.new("Tóc nền • toc_mau",bpy.data.meshes.new("toc_mau"))
    first.users_collection[0].objects.link(obj)
    palette=list(first.data.materials)
    if rig:
        obj.parent=rig
        obj.modifiers.new("Head","ARMATURE").object=rig
    replace_mesh(obj,1,100 if rig else 1,palette,"lining")
    obj.data.name="toc_mau • original"
    if rig:
        for key in ("hide_viewport","hide_render"):
            drv=obj.driver_add(key).driver
            var=drv.variables.new()
            var.name="style"
            var.targets[0].id=rig
            var.targets[0].data_path='["Hair"]'
            drv.expression="style == 0"
    else:
        # Unrigged reference files switch styles with the Outliner. Append the
        # same editable original to each visible cap, so hiding a cap hides both.
        obj.hide_set(True)
        obj.hide_render=True
        tree=bpy.data.node_groups.new("Hair • original underlayer","GeometryNodeTree")
        for direction in ("INPUT","OUTPUT"):
            tree.interface.new_socket(name="Geometry",in_out=direction,socket_type="NodeSocketGeometry")
        nodes=tree.nodes
        source=nodes.new("GeometryNodeObjectInfo")
        source.transform_space="RELATIVE"
        source.inputs["Object"].default_value=obj
        join=nodes.new("GeometryNodeJoinGeometry")
        tree.links.new(nodes.new("NodeGroupInput").outputs[0],join.inputs[0])
        tree.links.new(source.outputs["Geometry"],join.inputs[0])
        tree.links.new(join.outputs[0],nodes.new("NodeGroupOutput").inputs[0])
        for cap in [first]+[bpy.data.objects[f"Hair {i:02d}"] for i in range(2,STYLE_COUNT+1)]:
            cap.modifiers.new("Original hair base","NODES").node_group=tree


def add_hair_colliders(rig):
    for body in rig.children:
        part=body.get("source_part","").lower()
        if not (part.startswith(("than_","canh_tay")) or part in ("nguc","co","ban_tay")):
            continue
        if not any(m.type=="COLLISION" for m in body.modifiers):
            body.modifiers.new("Hair contact","COLLISION")

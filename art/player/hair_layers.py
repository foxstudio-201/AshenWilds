"""Layer guides for editable voxel hair. Only the guide is soft; cubes follow rigid frames."""
from collections import defaultdict
from mathutils import Vector
import bpy

from pixel_hair import BOUNDS, CELL, STYLE_COUNT, hair_sections


def layer_nodes():
    tree = bpy.data.node_groups.new("Hair • rigid voxel layers", "GeometryNodeTree")
    interface = tree.interface
    interface.new_socket(name="Geometry", in_out="INPUT", socket_type="NodeSocketGeometry")
    guide = interface.new_socket(name="Layer guide", in_out="INPUT", socket_type="NodeSocketObject")
    front = interface.new_socket(name="Front layers", in_out="INPUT", socket_type="NodeSocketBool")
    interface.new_socket(name="Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")
    nodes, link = tree.nodes, tree.links.new
    def node(kind, x, y):
        n = nodes.new(kind)
        n.location = x, y
        return n
    def vector(operation, a, b, x, y):
        n = node("ShaderNodeVectorMath", x, y)
        n.operation = operation
        link(a, n.inputs[0])
        if b:
            link(b, n.inputs["Scale"] if operation == "SCALE" else n.inputs[1])
        return n.outputs[0]

    inputs = node("NodeGroupInput", 0, 500)
    obj = node("GeometryNodeObjectInfo", 210, 350)
    obj.transform_space = "RELATIVE"
    link(inputs.outputs["Layer guide"], obj.inputs["Object"])
    position = node("GeometryNodeInputPosition", 250, 100)
    index = node("GeometryNodeInputNamedAttribute", 0, -100)
    index.data_type = "INT"
    index.inputs["Name"].default_value = "hair_layer"
    points = []
    for i in range(3):
        sample = node("GeometryNodeSampleIndex", 650, 300 - 240*i)
        sample.data_type = "FLOAT_VECTOR"
        link(obj.outputs["Geometry"], sample.inputs["Geometry"])
        link(position.outputs[0], sample.inputs["Value"])
        idx = index.outputs["Attribute"]
        if i:
            add = node("FunctionNodeIntegerMath", 400, -100*i)
            add.operation = "ADD"
            link(idx, add.inputs[0])
            add.inputs[1].default_value = i
            idx = add.outputs[0]
        link(idx, sample.inputs["Index"])
        points.append(sample.outputs["Value"])

    # Orthonormalise each triangle frame before moving the entire voxel.
    # Stretching a guide edge can never stretch a rendered face.
    dx = vector("SUBTRACT", points[1], points[0], 880, 190)
    dy = vector("SUBTRACT", points[2], points[0], 880, -90)
    axis_x = vector("NORMALIZE", dx, None, 1080, 220)
    normal = vector("CROSS_PRODUCT", axis_x, dy, 1250, 50)
    axis_z = vector("NORMALIZE", normal, None, 1440, 50)
    axis_y = vector("CROSS_PRODUCT", axis_z, axis_x, 1620, 160)
    offset = node("GeometryNodeInputNamedAttribute", 1250, -160)
    offset.data_type = "FLOAT_VECTOR"
    offset.inputs["Name"].default_value = "hair_offset"
    xyz = node("ShaderNodeSeparateXYZ", 1480, -160)
    link(offset.outputs["Attribute"], xyz.inputs[0])
    result = points[0]
    for i, axis in enumerate((axis_x, axis_y, axis_z)):
        component = vector("SCALE", axis, xyz.outputs[i], 1820, 190-190*i)
        result = vector("ADD", result, component, 2020+i*180, 400-i*50)
    move = node("GeometryNodeSetPosition", 2580, 540)
    link(inputs.outputs["Geometry"], move.inputs["Geometry"])
    link(result, move.inputs["Position"])
    flag = node("GeometryNodeInputNamedAttribute", 2090, 780)
    flag.data_type = "BOOLEAN"
    flag.inputs["Name"].default_value = "hair_front"
    select = node("FunctionNodeBooleanMath", 2320, 780)
    select.operation = "XNOR"
    link(flag.outputs["Attribute"],select.inputs[0])
    link(inputs.outputs["Front layers"],select.inputs[1])
    link(select.outputs[0],move.inputs["Selection"])
    link(move.outputs[0], node("NodeGroupOutput", 2780, 540).inputs[0])
    return tree, guide.identifier, front.identifier


def build_guide(rig, style, collection, tree, socket, front_socket, head_colliders, front):
    sections = hair_sections(style)
    edge = CELL * 100  # Editable rigs are in centimetres.
    crown = max(z for x, y, z in sections["fringe"])
    groups = defaultdict(list)
    bindings = {}
    for name, cells in sections.items():
        obj = bpy.data.objects[f"Hair {style:02d}" + ("" if name == "fringe" else " - "+name)]
        # cut() emits eight private vertices per cube, including touching faces.
        if len(obj.data.vertices) != 8*len(cells):
            raise ValueError(f"Voxel topology changed on {obj.name}")
        records = []
        for i, (x,y,z) in enumerate(sorted(cells)):
            side = ("right" if x>0 else "left") if abs(x)>abs(y) else ("back" if y>0 else "front")
            key = (side if name == "fringe" else name, z)
            if (key[0]=="front") != front:continue
            groups[key].append(Vector((x*edge, y*edge, (z+.5)*edge)))
            records.append((key, i*8))
        if records:bindings[name] = obj, records
    if not groups:return
    # An off-centre part can start below the highest visible crown voxel.
    # Carry its independent guide up to the same crown anchor.
    if front and ("front",crown) not in groups:
        top=max(z for _,z in groups)
        for z in range(top+1,crown+1):
            groups["front",z]=[p+Vector((0,0,(z-top)*edge)) for p in groups["front",top]]

    vertices, faces, rows, anchors = [], [], {}, []
    def join(a, b):
        for i in range(3):
            j = (i+1)%3
            faces.extend(((a+i,a+j,b+i),(b+i,a+j,b+j)))
    for key, centers in groups.items():
        p = sum(centers, Vector()) / len(centers)
        start = rows[key] = len(vertices)
        vertices.extend([p, p+Vector((edge,0,0)), p+Vector((0,edge,0))])
        faces.append((start,start+1,start+2))
        section, z = key
        cap = section in ("front","back","left","right")
        above_nape = (z+.5)*CELL >= BOUNDS[0][2]+CELL
        # Bind the gathered cap and ties; the hanging length starts at the
        # nape on loose hair or directly at its own band on a tied lock.
        band_name = "band"+section[section.index("."):] if "." in section else "band"
        adjacent = z-1 if section=="bun" else z+1
        tie_root = section.startswith(("tail","bun")) and (band_name,adjacent) in groups
        fixed = (cap and (z==crown or (not front and above_nape))) or section.startswith("band") or tie_root
        weight = 1.0 if fixed else (.50 if cap else .28)
        anchors.extend([weight]*3)

    cap_rows = [key for key in rows if key[0] in ("front","back","left","right")]
    def nearest_cap(key):
        return min(cap_rows, key=lambda k:(vertices[rows[k]]-vertices[rows[key]]).length_squared)
    for key, start in rows.items():
        section, z = key
        if key in cap_rows:
            upper = (section,z+1)
            if upper in rows:
                join(start,rows[upper])
            elif z<crown:
                # Asymmetric cuts can begin one sector below the highest crown row.
                above = [k for k in cap_rows if k[1]>z]
                join(start,rows[min(above,key=lambda k:(vertices[rows[k]]-vertices[start]).length_squared)])
        elif section.startswith("band"):
            join(start,rows[nearest_cap(key)])
        else:
            band = "band"+section.partition(".")[1]+section.partition(".")[2]
            toward_tie = z-1 if section=="bun" else z+1
            parent = (section,toward_tie) if (section,toward_tie) in rows else (band,toward_tie)
            join(start,rows[parent])

    mesh = bpy.data.meshes.new(f"Layer guide {style:02d} "+("bangs" if front else "back"))
    mesh.from_pydata(vertices,[],faces)
    mesh.update()
    guide = bpy.data.objects.new(mesh.name,mesh)
    collection.objects.link(guide)
    guide.parent = rig
    guide.display_type = "WIRE"
    guide.hide_render = True
    guide.hide_set(True)
    head = guide.vertex_groups.new(name="head")
    head.add(list(range(len(vertices))),1,"REPLACE")
    guide.modifiers.new("Head motion","ARMATURE").object = rig
    pins = guide.vertex_groups.new(name="Crown")
    for i,w in enumerate(anchors):
        pins.add([i],w,"REPLACE")
    soft = guide.modifiers.new("Layer springs","CLOTH")
    settings = soft.settings
    settings.vertex_group_mass = pins.name
    settings.quality = 8
    settings.mass = .18
    settings.tension_stiffness = 80
    settings.compression_stiffness = 80
    settings.shear_stiffness = 50
    settings.bending_stiffness = 2
    soft.collision_settings.distance_min = .05
    if front:soft.collision_settings.collection = head_colliders
    settings.effector_weights.gravity = 0
    # Idle wardrobe entries do not need to simulate.
    for prop in ("show_viewport","show_render"):
        driver = soft.driver_add(prop).driver
        var = driver.variables.new()
        var.name = "style"
        var.targets[0].id = rig
        var.targets[0].data_path = '["Hair"]'
        driver.expression = f"style == {style}"

    for obj, records in bindings.values():
        for mod in list(obj.modifiers):
            if mod.type in ("ARMATURE","SOFT_BODY"):
                obj.modifiers.remove(mod)
        old = obj.vertex_groups.get("Hair spring anchors")
        if old:
            obj.vertex_groups.remove(old)
        mesh = obj.data
        if "hair_layer" not in mesh.attributes:
            mesh.attributes.new("hair_layer","INT","POINT")
            mesh.attributes.new("hair_offset","FLOAT_VECTOR","POINT")
            mesh.attributes.new("hair_front","BOOLEAN","POINT")
        offsets = mesh.attributes["hair_offset"]
        mask = mesh.attributes["hair_front"]
        ids = mesh.attributes["hair_layer"]
        for key,start in records:
            guide_index = rows[key]
            for i in range(start,start+8):
                mask.data[i].value = front
                ids.data[i].value = guide_index
                offsets.data[i].vector = mesh.vertices[i].co - vertices[guide_index]
        deform = obj.modifiers.new("Rigid voxel layers","NODES")
        deform.node_group = tree
        getattr(deform.properties.inputs,socket).value = guide
        getattr(deform.properties.inputs,front_socket).value = front


def rig_hair_layers(rig):
    collection = bpy.data.collections.new("Hair • spring guides")
    bpy.context.scene.collection.children.link(collection)
    head_colliders = bpy.data.collections.new("Bangs • head collision")
    for part in rig.children:
        if part.get("source_part","").lower() in ("head","dau"):
            head_colliders.objects.link(part)
            if not any(m.type=="COLLISION" for m in part.modifiers):
                part.modifiers.new("Fringe contact","COLLISION")
    tree, socket, front_socket = layer_nodes()
    for style in range(1,STYLE_COUNT+1):
        for front in (False,True):
            build_guide(rig,style,collection,tree,socket,front_socket,head_colliders,front)


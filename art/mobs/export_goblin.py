import math
import struct
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector

source = Path(sys.argv[sys.argv.index("--") + 1])
output = Path(__file__).resolve().parents[2] / "assets/models/mobs/goblin"
output.mkdir(parents=True, exist_ok=True)
basis = Matrix.Rotation(-math.pi / 2, 4, "X")
actions = ("Idle_Ambient", "Walk_Forward", "Run_Forward", "Attack", "Detect",
           "Threaten", "Hop", "Jump", "Swim_Forward", "Idle_Group_Dance",
           "Idle", "Idle_Look_Around", "Idle_Scratch_Head", "Idle_Fidget", "Block_Weapon")


def triangles(obj):
    evaluated = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
    mesh = evaluated.data
    mesh.calc_loop_triangles()
    transform = basis @ evaluated.matrix_world
    normals = transform.to_3x3().inverted().transposed()
    uv = mesh.uv_layers.active.data
    for tri in mesh.loop_triangles:
        vertices = []
        for loop in tri.loops:
            vertex = mesh.vertices[mesh.loops[loop].vertex_index]
            group = max(vertex.groups, key=lambda g: g.weight, default=None)
            joint = obj.vertex_groups[group.group].name if group else None
            u, v = uv[loop].uv
            vertices.append((joint, transform @ vertex.co, (normals @ tri.normal).normalized(), (u, 1-v)))
        yield vertices


def write_vertices(stream, vertices):
    stream.write(struct.pack("<I", len(vertices)))
    for vertex in vertices:
        stream.write(struct.pack("<8f", *vertex))


def pixels(name):
    image = bpy.data.images[name]
    values = np.zeros(len(image.pixels), dtype=np.float32)
    image.pixels.foreach_get(values)
    return values.reshape(32, 32, 4)


def eyes():
    socket = pixels("Goblin eye socket 32")
    iris = pixels("Goblin iris 32")
    mask = pixels("Goblin lid timing 32")
    atlas = np.zeros((32 * 3, 32 * 9, 4), dtype=np.float32)
    for closure, amount in enumerate((0, .53, 1)):
        for row, dy in enumerate((-4, 0, 4)):
            for col, dx in enumerate((-6, 0, 6)):
                pupil = np.roll(iris, (dy, dx), axis=(0, 1))
                eye = socket.copy()
                inside = ((socket[:, :, :3] @ [.2126,.7152,.0722]) > .22) & (pupil[:,:,3] > .5)
                eye[inside,:3] = pupil[inside,:3]
                covered = amount > mask[:,:,0]
                eye[covered,:3] = [.091,.088,.026]
                eye[covered,3] *= ((amount <= mask[:,:,1]) * mask[:,:,2])[covered]
                i = row * 3 + col
                atlas[(2-closure)*32:(3-closure)*32,i*32:(i+1)*32] = eye
    image = bpy.data.images.new("Goblin gaze", 288, 96, alpha=True)
    image.pixels.foreach_set(atlas.ravel())
    image.filepath_raw = str(output / "eyes.png")
    image.file_format = "PNG"
    image.save()


def export_goblin():
    bpy.ops.wm.open_mainfile(filepath=str(source / "mob/Goblin/Goblin_mini_Rigged.blend"))
    rig = bpy.data.objects["Goblin | Rig"]
    body = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.parent == rig]
    (output / "body.png").write_bytes(bpy.data.images["Goblin Body - pixel paint"].packed_file.data)
    eyes()
    rig.data.pose_position = "REST"
    bpy.context.view_layer.update()
    pieces = {}
    for obj in body:
        material = {"Mat.L":1,"Mat.R":2}.get(obj.name, 0)
        for tri in triangles(obj):
            bone = tri[0][0]
            assert all(v[0] == bone for v in tri), (obj.name, bone)
            pieces.setdefault((bone,material), []).extend(tri)
    coords = [v[1].y for piece in pieces.values() for v in piece]
    feet = min(coords)
    scale = 1.58 / (max(coords) - feet)
    bones = sorted({key[0] for key in pieces})
    rest = {n:basis @ rig.matrix_world @ rig.data.bones[n].matrix_local for n in bones}
    grip = basis @ rig.matrix_world @ rig.data.bones["hand.R"].head_local.lerp(rig.data.bones["hand.R"].tail_local, .64)
    with (output / "goblin.rig").open("wb") as out:
        out.write(b"AWG2")
        out.write(struct.pack("<III", len(bones)+1,len(pieces),len(actions)))
        for name in bones + ["grip"]:
            tag = name.encode("ascii")
            length = 0 if name == "grip" else (rest[name].to_3x3() @ Vector((0, rig.data.bones[name].length, 0))).length * scale
            out.write(struct.pack("<B", len(tag)) + tag + struct.pack("<f", length))
        forward = (rest["head"].to_3x3().inverted() @ Vector((0, 0, 1))).normalized()
        out.write(struct.pack("<3f", *forward))
        for (bone, material), vertices in pieces.items():
            out.write(struct.pack("<II",bones.index(bone),material))
            inverse = rest[bone].inverted()
            normal = rest[bone].to_3x3().transposed()
            write_vertices(out, [(*(scale * (inverse @ p)), *(normal @ n).normalized(), *uv) for _,p,n,uv in vertices])
        rig.data.pose_position = "POSE"
        scene = bpy.context.scene
        for name in actions:
            guarding = name == "Block_Weapon"
            action = bpy.data.actions["Attack" if guarding else name]
            rig.animation_data.action = action
            rig.animation_data.action_slot = action.slots[0]
            start,end = map(int,action.frame_range)
            if guarding:
                end = start + 12
            frames = list(range(start,end,2)) + [end]
            duration = (end-start)/24
            out.write(struct.pack("<If",len(frames),duration))
            for frame in frames:
                scene.frame_set(start if guarding else frame)
                pose = {n:basis @ rig.matrix_world @ rig.pose.bones[n].matrix for n in bones}
                if guarding:
                    for joint, descendants, direction in (
                        ("upper_arm.R", ("upper_arm.R","forearm.R","hand.R"), (-.13,-.59,.77)),
                        ("forearm.R", ("forearm.R","hand.R"), (.69,.52,.28)),
                    ):
                        m = pose[joint]
                        current = (m.to_3x3() @ Vector((0,1,0))).normalized()
                        turn = current.rotation_difference(Vector(direction).normalized()).to_matrix().to_4x4()
                        pivot = Matrix.Translation(m.translation)
                        around = pivot @ turn @ pivot.inverted()
                        for child in descendants:
                            pose[child] = around @ pose[child]
                attach = pose["hand.R"] @ rest["hand.R"].inverted() @ Matrix.Translation(grip)
                if guarding:
                    attach = Matrix.Translation(attach.translation) @ Matrix.Rotation(-.71,4,"Z")
                for m in [pose[n] for n in bones]+[attach]:
                    p = (m.translation - Vector((0,feet,0))) * scale
                    q = m.to_quaternion().normalized()
                    out.write(struct.pack("<7f", *p, q.x,q.y,q.z,q.w))
                look = rig.pose.bones["Eye.Look"]
                out.write(struct.pack("<4f",look.location.x/.14,look.location.z/.10,
                    max(look["Blink both"],-rig.pose.bones["Lid.L"].location.z/.16),
                    max(look["Blink both"],-rig.pose.bones["Lid.R"].location.z/.16)))


def export_weapon(file, slug):
    bpy.ops.wm.open_mainfile(filepath=str(source / "Items" / (file+"_Textured.blend")))
    meshes = [o for o in bpy.context.scene.objects if o.type=="MESH" and o.data.uv_layers.active and
              o.data.uv_layers.active.name=="Item Pixel 64"]
    vertices = [v for o in meshes for tri in triangles(o) for v in tri]
    assert vertices, file
    tex = next(n.image for n in meshes[0].active_material.node_tree.nodes if n.type=="TEX_IMAGE" and n.image)
    assert tuple(tex.size)==(64,64)
    (output/(slug+".png")).write_bytes(tex.packed_file.data)
    low, high = min(v[1].y for v in vertices), max(v[1].y for v in vertices)
    handle = [v[1] for v in vertices if v[1].y < low+(high-low)*.16]
    pivot = Vector(((max(v.x for v in handle)+min(v.x for v in handle))*.5, low,
                    (max(v.z for v in handle)+min(v.z for v in handle))*.5))
    with (output/(slug+".mesh")).open("wb") as out:
        write_vertices(out, [(*((p-pivot)/(high-low)),*n,*uv) for _,p,n,uv in vertices])


export_goblin()
export_weapon("Riu_da","stone_axe")
export_weapon("chay","wooden_club")

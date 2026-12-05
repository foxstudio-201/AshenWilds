import ast
import bisect
import json
import math
import shutil
import struct
import subprocess
import tomllib
import sys
from functools import lru_cache
from pathlib import Path

import bpy
sys.path.insert(0,str(Path(__file__).resolve().parent))
import dragon_membranes as membranes
from mathutils import Euler, Matrix, Quaternion, Vector

source, blends, game = map(Path, sys.argv[sys.argv.index("--") + 1:][:3])
source = source / "assets/isleofberk"
blends.mkdir(parents=True, exist_ok=True)
game.mkdir(parents=True, exist_ok=True)
base = {"speed_stinger_leader": "speed_stinger", "terrible_terror_titan_wing": "terrible_terror"}
skin = {"night_light": "dart", "nightmare": "hookfang", "stinger": "wildroar",
        "terrible_terror_titan_wing": "titan_wing", "zippleback": "fart_n_sniff"}
egg_folder = {"night_fury": "nightfury", "gronckle": "gronkle", "nightmare": "monstrous_nightmare",
              "speed_stinger": "speedstinger", "triple_stryke": "triplestryke"}
axes = Matrix.Rotation(math.pi / 2, 3, "X")
fps = 24
zero = (0, 0, 0)
ones = (1, 1, 1)


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def orient(v):
    return Euler(tuple(math.radians(x) for x in v), "XYZ").to_quaternion()


def packed(f, fmt, *v):
    f.write(struct.pack("<" + fmt, *v))


def string(f, name):
    b = name.encode()
    packed(f, "H", len(b))
    f.write(b)


def transform(f, p, q, s):
    packed(f, "10f", *p, q.x, q.y, q.z, q.w, *s)


@lru_cache(None)
def expression(s):
    if s == "20+o":
        s = "20"
    tree = ast.parse(s.lower().replace("query.anim_time", "t").replace("math.", "").strip(), mode="eval")
    for node in ast.walk(tree):
        if not isinstance(node, (ast.Expression, ast.UnaryOp, ast.BinOp, ast.USub, ast.UAdd, ast.Constant,
                                 ast.Mult, ast.Div, ast.Sub, ast.Add, ast.Name, ast.Load, ast.Call)):
            raise ValueError(s)
        if isinstance(node, ast.Name) and node.id not in ("sin", "cos", "t"):
            raise ValueError(s)
    return compile(tree, "<animation>", "eval")


env = {"__builtins__": {}, "sin": lambda x: math.sin(math.radians(x)), "cos": lambda x: math.cos(math.radians(x))}


def vector(v, t):
    return Vector([eval(expression(x), env, {"t": t}) if isinstance(x, str) else x for x in v])


def keys(channel):
    if isinstance(channel,list):
        return [(0,channel,"")]
    if "vector" in channel:
        return [(0, channel["vector"], "")]
    return sorted((float(k), v.get("vector",v.get("post")) if isinstance(v, dict) else v,
                   v.get("easing",v.get("lerp_mode","")) if isinstance(v, dict) else "") for k, v in channel.items())


def sample(k, t, default):
    if not k:
        return Vector(default)
    right = bisect.bisect_right(k, t, key=lambda value: value[0])
    if not right or right == len(k):
        return vector(k[0 if not right else -1][1], t)
    a, b = k[right - 1:right + 1]
    u = (t - a[0]) / (b[0] - a[0])
    if b[2] == "catmullrom":
        p0,p1,p2,p3=(vector(k[i][1],t) for i in (max(0,right-2),right-1,right,min(len(k)-1,right+1)))
        return .5*(2*p1+(p2-p0)*u+(2*p0-5*p1+4*p2-p3)*u*u+(3*(p1-p2)+p3-p0)*u**3)
    if b[2] == "easeInSine":
        u = 1 - math.cos(u * math.pi / 2)
    elif b[2] == "easeOutSine":
        u = math.sin(u * math.pi / 2)
    elif b[2] == "easeInOutSine":
        u = (1 - math.cos(u * math.pi)) / 2
    return vector(a[1], t).lerp(vector(b[1], t), u)


def reflect_x(v):
    return Vector((-v[0],v[1],v[2]))


def bedrock_rotation(v):
    return (-v[0],-v[1],v[2])


def restore_axes(bones):
    for bone in bones:
        bone["pivot"] = reflect_x(bone.get("pivot",zero))
        bone["rotation"] = bedrock_rotation(bone.get("rotation",zero))
        for cube in bone.get("cubes",[]):
            cube["origin"] = reflect_x(cube["origin"])
            cube["origin"].x -= cube["size"][0]
            cube["rotation"] = bedrock_rotation(cube.get("rotation",zero))
            cube["pivot"] = reflect_x(cube.get("pivot",zero))
            if isinstance(cube["uv"],dict):
                for f in ("up","down"):
                    face = cube["uv"].get(f)
                    if face and "uv_size" in face:
                        a,b = face["uv_size"]
                        face["uv"] = [face["uv"][0]+a,face["uv"][1]+b]
                        face["uv_size"] = [-a,-b]


def surface(c, bone, size, quads=False):
    x, y, z = c["size"]
    lo = Vector(c["origin"]) - Vector(ones) * c.get("inflate", 0)
    hi = Vector(c["origin"]) + Vector(c["size"]) + Vector(ones) * c.get("inflate", 0)
    corners = [Vector((hi.x if i & 1 else lo.x, hi.y if i & 2 else lo.y, hi.z if i & 4 else lo.z))
               for i in range(8)]
    origin = Vector(c.get("pivot", zero))
    rot = orient(c.get("rotation", zero))
    pivot = Vector(bone.get("pivot", zero))
    corners = [(origin + rot @ (p - origin) - pivot) / 16 for p in corners]
    faces = {"north": (2, 3, 1, 0), "east": (3, 7, 5, 1), "south": (7, 6, 4, 5),
             "west": (6, 2, 0, 4), "up": (6, 7, 3, 2), "down": (0, 1, 5, 4)}
    uv = c["uv"]
    if isinstance(uv, list):
        u, v = uv
        uv = {face: {"uv": (u + a, v + b), "uv_size": (w, h)} for face, a, b, w, h in (
            ("east", 0, z, z, y), ("north", z, z, x, y), ("west", z+x, z, z, y),
            ("south", 2*z+x, z, x, y), ("up", z+x, z, -x, -z), ("down", z+2*x, 0, -x, z))}
    flex = any(n in bone["name"].lower() for n in ("wing", "wmem", "membrane", "finger")) and min(x, y, z) <= 1
    mirror = c.get("mirror", bone.get("mirror", False))
    for face, ids in faces.items():
        mapped = {"west": "east", "east": "west"}.get(face, face) if mirror else face
        if mapped not in uv:
            continue
        p = [corners[i] for i in ids]
        n = (p[1] - p[0]).cross(p[2] - p[0])
        if n.length_squared < 1e-14:
            continue
        n.normalize()
        u, v = uv[mapped]["uv"]
        w, h = uv[mapped].get("uv_size", (x, y))
        if mirror:
            u, w = u+w, -w
        order = ((0,1),(1,1),(1,0),(0,0)) if face in ('up','down') else ((1,0),(0,0),(0,1),(1,1))
        tex = [((u + a*w)/size[0], (v + b*h)/size[1]) for a,b in order]
        vertices = [(pt,n,tc,0.) for pt,tc in zip(p,tex)]
        if quads:
            yield vertices
        elif flex:
            vertices.append((sum(p,Vector(zero))/4, n, ((u+w/2)/size[0], (v+h/2)/size[1]), min(.18, max(x,y,z)/180)))
            for i in range(4):
                yield [vertices[i],vertices[(i+1)%4],vertices[4]]
        else:
            for tri in ((0,1,2),(0,2,3)):
                yield [vertices[i] for i in tri]


def add_mesh(name, vertices, mat):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([v[0] for v in vertices], [], [tuple(range(i,i+3)) for i in range(0,len(vertices),3)])
    uv = mesh.uv_layers.new()
    uv.data.foreach_set("uv", [k for _,(u,v) in vertices for k in (u,1-v)])
    mesh.materials.append(mat)
    obj = bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def wing_ribs(bones, rest):
    wing = {}
    segments = {}
    lookup = {b["name"]:i for i,b in enumerate(bones)}
    for i,b in enumerate(bones):
        name = b["name"].lower()
        parent = lookup.get(b.get("parent"))
        if parent in wing:
            wing[i] = wing[parent]
        elif name.startswith(("leftwing","rightwing","leftarmbase","rightarmbase")) or name in ("wingal","wingar"):
            wing[i] = i
            segments[i] = []
        if i not in wing:
            continue
        for cube in b.get("cubes",[]):
            if "rib_joint" in cube: continue
            dims = sorted(cube["size"])
            if dims[0]<=0 or (dims[2]<2*dims[1] and "claw" not in name):
                continue
            axis = cube["size"].index(dims[2])
            center = Vector(cube["origin"])+Vector(cube["size"])*.5
            extent = Vector(zero)
            extent[axis] = dims[2]*.5
            pivot = Vector(cube["pivot"])
            rot = orient(cube["rotation"])
            def point(p):
                return rest[i] @ ((pivot + rot @ (p-pivot) - b["pivot"])/16)
            a,bound = point(center-extent),point(center+extent)
            owner=lookup.get(cube.get("arm_joint"),i)
            a+=cube.get("arm_offset",Vector(zero))
            bound+=cube.get("arm_offset",Vector(zero))
            segments[wing[i]].append((owner,a,bound-a,(bound-a).length_squared))
    return {i:segments[root] for i,root in wing.items()}


def dragon_cubes(bones,rest,size,rig,mat):
    ribs = wing_ribs(bones,rest) if rig.name in membranes.wings else {}
    rib_controls(rig,bones,ribs)
    triangles, bindings = [[] for _ in bones], []
    patches = {True:[],False:[]}
    index = {b["name"]:i for i,b in enumerate(bones)}
    if ribs:
        image = next(n.image for n in mat.node_tree.nodes if n.type=="TEX_IMAGE")
        images = [image]
        for variant in (game/(rig.name+".skins")).read_text(encoding="utf-8").splitlines():
            if not variant: continue
            path = game/variant
            if not path.exists(): path = source/variant
            images.append(bpy.data.images.load(str(path),check_existing=True))
        mask = membranes.alpha_mask(images)
    for i,b in enumerate(bones):
        for number,cube in enumerate(b.get("cubes",[]),1):
            if "rib_joint" in cube: continue
            plane = 0 in cube["size"]
            quads = list(surface(cube,b,size,quads=True))
            if plane and i in ribs and "claw" not in b["name"].lower():
                for face in quads:
                    center = rest[i] @ (sum((v[0] for v in face),Vector(zero))/4)
                    uv = membranes.opaque_rectangle(mask,face)
                    if uv: patches[center.x<0].append((i,center,uv))
                continue
            owner = index[cube["arm_joint"]] if "arm_joint" in cube else i
            if owner!=i:
                matrix=rest[owner].inverted() @ Matrix.Translation(cube["arm_offset"]) @ rest[i]
                quads=[[(matrix@p,matrix.to_3x3()@n,uv,flex) for p,n,uv,flex in quad] for quad in quads]
            verts,faces,uvs,indices = [],[],[],{}
            for side,quad in enumerate(quads):
                polygon = []
                for p,n,uv,flex in quad:
                    key = (side if plane else 0,*(round(t,6) for t in p))
                    if key not in indices:
                        indices[key] = len(verts)
                        verts.append(axes @ (rest[owner] @ p))
                    polygon.append(indices[key])
                    uvs.extend((uv[0],1-uv[1]))
                faces.append(polygon)
                if i in ribs:
                    triangles[owner].extend(quad[k] for k in (0,1,2,0,2,3))
            if not faces: continue
            if i not in ribs:
                triangles[i].extend(v for tri in surface(cube,b,size) for v in tri)
            label = f'{b["name"]}.cube.{number:02d}'
            center = sum(verts,Vector(zero))/len(verts)
            mesh = bpy.data.meshes.new(label)
            mesh.from_pydata([p-center for p in verts],[],faces)
            mesh.uv_layers.new().data.foreach_set("uv",uvs)
            mesh.materials.append(mat)
            obj = bpy.data.objects.new(label,mesh)
            bpy.context.collection.objects.link(obj)
            obj.location = center
            obj.parent = rig
            obj.vertex_groups.new(name=bones[owner]["name"]).add(list(range(len(verts))),1,"REPLACE")
            obj.modifiers.new("Skeleton","ARMATURE").object = rig
    if ribs:
        membrane_mat = mat.copy()
        membrane_mat.name = mat.name+" membrane"
        membrane_mat.use_backface_culling = False
        for left,patch in patches.items():
            membranes.build_wing(rig.name,left,bones,rest,rig,membrane_mat,axes,patch,triangles,bindings)
    return triangles,bindings


def rib_controls(rig,bones,ribs):
    visited = set()
    for spans in ribs.values():
        if id(spans) in visited or not spans:
            continue
        visited.add(id(spans))
        side = "L" if ("left" in bones[spans[0][0]]["name"].lower() or bones[spans[0][0]]["name"].endswith("L")) else "R"
        collection = rig.data.collections.new("Wing ribs."+side)
        segments = {}
        for joint,a,delta,_ in spans:
            segments.setdefault(joint,[]).append((a,a+delta))
        for joint,lines in segments.items():
            name = bones[joint]["name"]
            pb = rig.pose.bones[name]
            inverse = pb.bone.matrix_local.inverted()
            verts,edges = [],[]
            for a,b in lines:
                a,b = (inverse @ (axes @ p) for p in (a,b))
                direction = b-a
                width = direction.orthogonal().normalized()*min(.07,direction.length*.045)
                cross = direction.normalized().cross(width)
                mid = a+direction*.30
                start = len(verts)
                verts.extend((a,b,mid+width,mid+cross,mid-width,mid-cross))
                edges.extend((start+n,start+k) for n in (0,1) for k in (2,3,4,5))
            mesh = bpy.data.meshes.new(name+" control")
            mesh.from_pydata(verts,edges,[])
            pb.custom_shape = bpy.data.objects.new(mesh.name,mesh)
            pb.use_custom_shape_bone_size = False
            pb.bone.color.palette = "THEME04" if side=="L" else "THEME03"
            collection.assign(pb.bone)


def material(texture):
    im = bpy.data.images.load(str(texture))
    im.pack()
    mat = bpy.data.materials.new(texture.stem)
    mat.use_nodes = True
    bs = mat.node_tree.nodes.get("Principled BSDF")
    bs.inputs["Roughness"].default_value = 1
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = im
    node.interpolation = "Closest"
    mat.node_tree.links.new(node.outputs["Color"],bs.inputs["Base Color"])
    mat.node_tree.links.new(node.outputs["Alpha"],bs.inputs["Alpha"])
    return mat


def ordered(bones):
    names = set()
    for bone in bones:
        if bone['name'] in names:
            bone['name'] += '_' + bone.get('parent','root')
        names.add(bone['name'])
    out, seen = [], set()
    while len(out) < len(bones):
        start = len(out)
        for b in bones:
            if b["name"] not in seen and (not b.get("parent") or b["parent"] in seen):
                out.append(b)
                seen.add(b["name"])
        if len(out) == start:
            raise ValueError("Invalid bone hierarchy")
    return out


def save(path):
    path.parent.mkdir(parents=True,exist_ok=True)
    scene = bpy.context.scene
    scene["asset_source"] = "Isle of Berk 1.1.0"
    scene.render.fps = fps
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            area.spaces.active.shading.color_type = "TEXTURE"
            dragon = bool(scene.get("editable_dragon"))
            area.spaces.active.overlay.show_overlays = dragon
            if dragon:
                area.spaces.active.shading.type = "MATERIAL"
                area.spaces.active.overlay.show_relationship_lines = False
                points = [o.matrix_world @ Vector(p) for o in scene.objects if o.type=="MESH" for p in o.bound_box]
                span = max(max(p[i] for p in points)-min(p[i] for p in points) for i in range(3))
                area.spaces.active.region_3d.view_distance = max(2,span*1.4)
            else:
                area.spaces.active.region_3d.view_distance = max(2,max((max(o.dimensions) for o in scene.objects if o.type=="MESH"),default=2)*2)
            area.spaces.active.region_3d.view_location = (0,0,1)
            area.spaces.active.region_3d.view_rotation = Vector((-7,-8,-4)).to_track_quat("-Z","Y")
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(path),compress=True)


def split_wing_ribs(name,bones):
    by_name={b["name"]:i for i,b in enumerate(bones)}
    bind=[]
    for b in bones:
        parent=by_name.get(b.get("parent"),-1)
        origin=b["pivot"]-(bones[parent]["pivot"] if parent>=0 else Vector(zero))
        local=Matrix.LocRotScale(origin/16,orient(b["rotation"]),Vector(ones))
        bind.append(bind[parent]@local if parent>=0 else local)
    plan=membranes.wings[name]
    for left in (True,False):
        previous={}
        def register(j,number,start,end,rank,terminal):
            source_bone=bones[j]
            cube=source_bone["cubes"][number]
            label=f'Rib.{("L" if left else "R")}.{rank+1:02d}'+(".tip" if terminal else "")
            pivot=source_bone["pivot"]+(bind[j].inverted()@start)*16
            parent=source_bone["name"]
            if terminal:
                base,original=previous[rank]
                if original==j:parent=base
                elif source_bone.get("parent")==bones[original]["name"]:
                    source_bone["parent"]=base
            bone=dict(name=label,parent=parent,pivot=pivot,rotation=zero,cubes=[dict(cube)])
            if not terminal:
                bone["fan"]=(plan.flank[0],(bind[j].inverted().to_3x3()@(end-start)).normalized(),
                    (-1 if left else 1),rank/max(1,len(plan.fingers.split())-1))
                previous[rank]=(label,j)
            cube["rib_joint"]=label
            bones.append(bone)
        membranes.attachment_rails(plan,bones,bind,left,register)
    return ordered(bones)


def folded_tracks(bones,lookup,local,tracks,title,duration):
    state=title.lower().split(".")[-1]
    powered=state in ("flap","fly","flyup","hover","land","takeoff")
    if not powered and state not in ("idle","walk","run","sit","sleep","dive"):return []
    fans=[(i,b["fan"]) for i,b in enumerate(bones) if "fan" in b]
    if not fans:return []
    result={i:[] for i,_ in fans}
    original=dict(tracks)
    parents=[lookup.get(b.get("parent"),-1) for b in bones]
    count=max(3,math.ceil(duration*12)+1)
    for f in range(count):
        t=duration*f/(count-1)
        matrices=[]
        for i,b in enumerate(bones):
            p,q=local[i];tr=original.get(i,{})
            if "rotation" in tr:q=orient(Vector(b["rotation"])+Vector(bedrock_rotation(sample(tr["rotation"],t,zero))))
            scale=sample(tr.get("scale"),t,ones)
            if "arm_poses" in tr:_,q,scale=tr["arm_poses"][f]
            m=q.to_matrix()@Matrix.Diagonal(scale)
            matrices.append(matrices[parents[i]]@m if parents[i]>=0 else m)
        for i,(chest,axis,side,rank) in fans:
            parent=matrices[parents[i]]
            # Fold toward the tail, leaving a narrow fan outside the flank.
            desired=matrices[lookup[chest]]@Vector((side*(.09+.27*rank),-.13+.08*rank,1))
            goal=(parent.inverted_safe()@desired).normalized()
            q=axis.rotation_difference(goal)
            amount=(.12+.30*(.5-.5*math.cos(math.tau*t/duration))) if powered else (.78 if state=="dive" else .89)
            q=Quaternion().slerp(q,amount)
            v=tuple(math.degrees(a) for a in q.to_euler("XYZ"))
            result[i].append((t,bedrock_rotation(v),""))
    return [(i,{"rotation":k}) for i,k in result.items()]


def fury_wing_arms(bones):
    """Build a connected shoulder/elbow/wrist chain for each pair of rigid spars."""
    index = {b["name"]: i for i,b in enumerate(bones)}
    bind = []
    for b in bones:
        parent = index.get(b.get("parent"), -1)
        pivot = b["pivot"] - (bones[parent]["pivot"] if parent >= 0 else Vector(zero))
        m = Matrix.LocRotScale(pivot / 16, orient(b["rotation"]), Vector(ones))
        bind.append(bind[parent] @ m if parent >= 0 else m)
    chains = []
    for side,prefix,fore in (("L","left","righWingFarm2"),("R","right","righWingFarm3")):
        carrier = index[prefix+"WingArmM"]
        owners = (index[prefix+"WingArm"],index[fore])
        near = bind[carrier].translation
        rods = []
        for i in owners:
            cube = bones[i]["cubes"][0]
            frame = membranes.cube_frame(bones[i],cube,bind[i])
            dims = cube["size"]
            v = Vector(zero)
            axis = dims.index(max(dims))
            v[axis] = dims[axis] / 2
            a,b = frame @ v,frame @ -v
            if (b-near).length < (a-near).length: a,b = b,a
            rods.append((a,b))
            near = b
        shoulder,elbow = rods[0]
        base,wrist = rods[1]
        # Keep both mesh lengths and move the forearm's inner cap onto the elbow.
        shift = elbow-base
        pair = []
        parent = carrier
        for label,owner,start,end,offset in zip(("WingUpper.","WingElbow."),owners,
                    (shoulder,elbow),(elbow,wrist+shift),(Vector(zero),shift)):
            y = (end-start).normalized()
            q = Vector((0,1,0)).rotation_difference(y)
            world = Matrix.LocRotScale(start,q,Vector(ones))
            name = label+side
            cube = bones[owner]["cubes"][0]
            cube["arm_joint"],cube["arm_offset"] = name,offset
            joint = len(bones)
            bi = bind[owner].inverted()
            pair.append((joint,owner,bi @ (start-offset),bi @ (end-offset)))
            bones.append(dict(name=name,parent=bones[parent]["name"],rotation=zero,
                              pivot=Vector(zero),arm_local=bind[parent].inverted() @ world,
                              length=(end-start).length,connected=parent!=carrier))
            bind.append(world)
            parent = joint
        # The original forearm animation remains a driver. Parent the real
        # finger roots to the new wrist so editing the elbow carries the fan.
        guide=index[prefix+"WingFArmM"]
        palm=bind[guide].copy()
        palm.translation=wrist+shift
        palm_name="WingWrist."+side
        palm_joint=len(bones)
        for child,b in enumerate(bones):
            if b.get("parent")==bones[guide]["name"] and child!=owners[1]:
                b["parent"]=palm_name
                b["arm_local"]=palm.inverted() @ bind[child]
        bones.append(dict(name=palm_name,parent=bones[parent]["name"],rotation=zero,
                          pivot=Vector(zero),arm_local=bind[parent].inverted() @ palm,
                          length=.14,connected=True))
        bind.append(palm)
        chains.append((carrier,pair,guide,palm_joint))
    names=[b["name"] for b in bones]
    bones[:]=ordered(bones)
    reordered={b["name"]:i for i,b in enumerate(bones)}
    idx=lambda i:reordered[names[i]]
    return [(idx(carrier),[(idx(j),idx(o),a,b) for j,o,a,b in pair],idx(guide),idx(wrist))
            for carrier,pair,guide,wrist in chains]


def arm_tracks(chains,bones,local,rest,tracks,duration):
    if not chains:return []
    animated = dict(tracks)
    index = {b["name"]:i for i,b in enumerate(bones)}
    parents = [index.get(b.get("parent"),-1) for b in bones]
    needed = set()
    for _,pair,_,_ in chains:
        for _,owner,_,_ in pair:
            i=owner
            while i>=0:
                needed.add(i)
                i=parents[i]
    if not any(i in animated for i in needed):return []
    keys = {joint:[] for _,pair,_,_ in chains for joint,_,_,_ in pair}
    keys.update({wrist:[] for _,_,_,wrist in chains})
    count = math.ceil(fps*duration)+1
    for f in range(count):
        t = duration*f/(count-1)
        posed = {}
        for i in sorted(needed):
            tr=animated.get(i,{})
            p,q=local[i]
            if "position" in tr:p=p+reflect_x(sample(tr["position"],t,zero))/16
            if "rotation" in tr:q=orient(Vector(bones[i]["rotation"])+Vector(bedrock_rotation(sample(tr["rotation"],t,zero))))
            m=Matrix.LocRotScale(p,q,sample(tr.get("scale"),t,ones))
            posed[i]=posed[parents[i]] @ m if parents[i]>=0 else m
        for carrier,pair,guide,palm in chains:
            inv=posed[carrier].inverted_safe()
            upper,fore=pair
            upper_frame=inv @ posed[upper[1]]
            lower_frame=inv @ posed[fore[1]]
            shoulder=upper_frame @ upper[2]
            elbow_hint=upper_frame @ upper[3]
            wrist=lower_frame @ fore[3]
            l1,l2=(bones[j]["length"] for j,_,_,_ in pair)
            direction=(wrist-shoulder).normalized()
            reach=max(abs(l1-l2)+.0001,min((wrist-shoulder).length,l1+l2-.0001))
            along=(l1*l1-l2*l2+reach*reach)/(2*reach)
            pole=elbow_hint-shoulder
            pole-=direction*pole.dot(direction)
            if pole.length<.0001:pole=direction.orthogonal()
            elbow=shoulder+direction*along+pole.normalized()*math.sqrt(max(0,l1*l1-along*along))
            wrist=shoulder+direction*reach
            parent=Matrix.Identity(4)
            for (joint,owner,_,_),a,b in zip(pair,(shoulder,elbow),(elbow,wrist)):
                basis=(inv @ posed[owner] @ rest[owner].inverted() @ rest[joint]).to_quaternion()
                aim=(basis @ Vector((0,1,0))).rotation_difference((b-a).normalized()) @ basis
                target=Matrix.LocRotScale(a,aim,Vector(ones))
                p,q,s=(parent.inverted() @ target).decompose()
                keys[joint].append((p,q,s))
                parent=target
            wrist_pose=inv @ posed[guide]
            wrist_pose.translation=wrist
            keys[palm].append((parent.inverted() @ wrist_pose).decompose())
    return [(joint,{"arm_poses":values}) for joint,values in keys.items()]


def convert(name, geometry, tex, animations, blend_path, dragon=False, egg=False):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mat = material(tex)
    bones = ordered(geometry["bones"])
    restore_axes(bones)
    if dragon and name in membranes.wings:bones=split_wing_ribs(name,bones)
    arms = fury_wing_arms(bones) if dragon and name in ("night_fury","light_fury","night_light") else []
    lookup = {b["name"]:i for i,b in enumerate(bones)}
    desc = geometry["description"]
    size = (desc["texture_width"],desc["texture_height"])
    arm = bpy.data.armatures.new(name)
    rig = bpy.data.objects.new(name,arm)
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    rest, local, triangles = [], [], []
    verts, weights = [], []
    for i,b in enumerate(bones):
        parent = lookup.get(b.get("parent"),-1)
        p = (Vector(b.get("pivot",zero)) - Vector(bones[parent].get("pivot",zero) if parent>=0 else zero))/16
        q = orient(b.get("rotation",zero))
        m = Matrix.LocRotScale(p,q,Vector(ones))
        if "arm_local" in b:
            m = b["arm_local"]
            p,q,_ = m.decompose()
        world = rest[parent] @ m if parent >= 0 else m
        rest.append(world)
        local.append((p,q))
        eb = arm.edit_bones.new(b["name"])
        if parent >= 0:
            eb.parent = arm.edit_bones[bones[parent]["name"]]
        eb.length = .14
        eb.matrix = axes.to_4x4() @ world
        if "length" in b:
            eb.length = b["length"]
            eb.use_connect = b.get("connected",False)
        if not dragon:
            tri = [vertex for c in b.get("cubes",[]) for face in surface(c,b,size) for vertex in face]
            triangles.append(tri)
            weights.append(range(len(verts),len(verts)+len(tri)))
            verts.extend((axes @ (world @ pt), uv) for pt,n,uv,flex in tri)
    bpy.ops.object.mode_set(mode="OBJECT")
    if dragon:
        triangles,bindings = dragon_cubes(bones,rest,size,rig,mat)
        mat.use_backface_culling = True
    else:
        obj = add_mesh(name+" skin",verts,mat)
        for i,indices in enumerate(weights):
            if indices:
                obj.vertex_groups.new(name=bones[i]["name"]).add(list(indices),1,"REPLACE")
        mod = obj.modifiers.new("Skeleton","ARMATURE")
        mod.object = rig
        obj.parent = rig
    out = (game/(name+".rig")).open("wb") if dragon else None
    if out:
        out.write(b"DRG1")
        packed(out,"II",len(bones),len(animations))
        for i,b in enumerate(bones):
            string(out,b["name"])
            packed(out,"i",lookup.get(b.get("parent"),-1))
            transform(out,*local[i],ones)
            packed(out,"I",len(triangles[i]))
            for pt,n,uv,flex in triangles[i]:
                packed(out,"9f",*pt,*n,*uv,flex)
    if egg:
        image = next(n.image for n in mat.node_tree.nodes if n.type=="TEX_IMAGE")
        w,h = image.size
        alpha = image.pixels[:][3::4]
        visible = []
        for i,vertices in enumerate(triangles):
            for start in range(0,len(vertices),3):
                tri = vertices[start:start+3]
                u,v = zip(*(vertex[2] for vertex in tri))
                xx = range(max(0,math.floor(min(u)*w)),min(w,math.ceil(max(u)*w)))
                yy = range(max(0,math.floor(min(v)*h)),min(h,math.ceil(max(v)*h)))
                if any(alpha[(h-1-y)*w+x]>.1 for y in yy for x in xx):
                    visible.extend((rest[i] @ pt,rest[i].to_3x3() @ n,uv) for pt,n,uv,_ in tri)
        with (game/(name+".mesh")).open("wb") as f:
            packed(f,"I",len(visible))
            for pt,n,uv in visible:
                packed(f,"8f",*pt,*n,*uv)
    rig.animation_data_create()
    first = None
    tail_joints = set()
    if dragon:
        for i,b in enumerate(bones):
            if "tail" in b["name"].lower() or lookup.get(b.get("parent"),-1) in tail_joints:
                tail_joints.add(i)
    for title,clip in animations.items():
        by_name = {n.lower():i for n,i in lookup.items()}
        tracks = [(by_name[n.lower()],{k:keys(v) for k,v in tr.items()}) for n,tr in clip.get("bones",{}).items() if n.lower() in by_name]
        duration = clip.get("animation_length") or max((k[-1][0] for _,tr in tracks for k in tr.values()),default=0) or 3.6
        tracks = [(joint,tr) for joint,tr in tracks if joint not in tail_joints]
        if dragon:
            tracks.extend(arm_tracks(arms,bones,local,rest,tracks,duration))
            tracks.extend(folded_tracks(bones,lookup,local,tracks,title,duration))
        if out:
            string(out,title)
            packed(out,"fH",duration,len(tracks))
        action = bpy.data.actions.new(title)
        action.use_fake_user = True
        slot = action.slots.new("OBJECT",rig.name)
        bag = action.layers.new("Motion").strips.new(type="KEYFRAME").channelbag(slot,ensure=True)
        if first is None or title.lower().endswith("idle"):
            first = (action,slot,duration)
        for joint,tr in tracks:
            count = len(tr["arm_poses"]) if "arm_poses" in tr else math.ceil(fps*duration)+1 if any(len(k)>1 or any(isinstance(x,str) for _,v,_ in k for x in v) for k in tr.values()) else 1
            if out:
                packed(out,"HH",joint,count)
            p0,q0 = local[joint]
            angles = Vector(bones[joint].get("rotation",zero))
            channels = {"location":[],"rotation_quaternion":[],"scale":[]}
            for frame in range(count):
                t = frame*duration/max(1,count-1)
                delta = reflect_x(sample(tr.get("position"),t,zero))/16
                q = orient(angles+Vector(bedrock_rotation(sample(tr.get("rotation"),t,zero))))
                scale = sample(tr.get("scale"),t,ones)
                if "arm_poses" in tr:
                    p,q,scale = tr["arm_poses"][frame]
                    delta = p-p0
                if out:
                    transform(out,p0+delta,q,scale)
                if "rotation" in tr or "arm_poses" in tr:
                    relative = q0.inverted() @ q
                    if channels["rotation_quaternion"] and relative.dot(Quaternion(channels["rotation_quaternion"][-1]))<0:
                        relative.negate()
                    channels["rotation_quaternion"].append(tuple(relative))
                if "scale" in tr or "arm_poses" in tr:
                    channels["scale"].append(scale)
                if "position" in tr or "arm_poses" in tr:
                    channels["location"].append(q0.inverted() @ delta)
            for prop,values in channels.items():
                if not values:
                    continue
                for axis in range(len(values[0])):
                    curve = bag.fcurves.new(rig.pose.bones[bones[joint]["name"]].path_from_id(prop),index=axis)
                    points = curve.keyframe_points
                    points.add(count)
                    points.foreach_set("co",[v for j,row in enumerate(values) for v in (1+j*duration*fps/max(1,count-1),row[axis])])
                    for point in points:
                        point.interpolation = "LINEAR"
                    curve.update()
    if out:
        if bindings:
            out.write(b"WNG3")
            packed(out,"I",len(bindings))
            for joint,start,records in bindings:
                packed(out,"HII",joint,start,len(records))
                for record in records:
                    packed(out,"HHfHf9f",*record)
        out.close()
    if first:
        action,slot,duration = first
        rig.animation_data.action = action
        rig.animation_data.action_slot = slot
        bpy.context.scene.frame_end = 1+round(duration*fps)
        bpy.context.scene.frame_set(1)
    if dragon:
        arm.display_type = "STICK"
        bpy.context.scene["editable_dragon"] = True
        rig.show_in_front = False
        rig.select_set(False)
        bpy.context.view_layer.objects.active = None
        for path in sorted((source/"textures/dragons"/base.get(name,name)).glob("*.png")):
            if path != tex:
                im = bpy.data.images.load(str(path),check_existing=True)
                im.pack()
                im.use_fake_user = True
    save(blend_path)


def media():
    args = sys.argv[sys.argv.index("--")+4:]
    encoder = next((arg for arg in args if not arg.startswith("--")),None) or shutil.which("ffmpeg")
    if not encoder:
        raise ValueError("Pass the ffmpeg executable after the three directory arguments")
    audio = game.parents[2]/"audio/dragons"
    skipped = []
    for sound in sorted((source/"sounds").rglob("*.ogg")):
        relative = sound.relative_to(source/"sounds")
        if sound.stat().st_size == 0:
            skipped.append(relative.as_posix())
            continue
        target = audio/sound.parent.name/(sound.stem+".wav")
        target.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run([encoder,"-nostdin","-loglevel","error","-y","-i",str(sound),"-ac","1","-c:a","pcm_s16le",str(target)],check=True)
    for image in (source/"textures").rglob("*.psd"):
        target = (game/"textures"/image.relative_to(source/"textures")).with_suffix(".png")
        target.parent.mkdir(parents=True,exist_ok=True)
        subprocess.run([encoder,"-nostdin","-loglevel","error","-y","-i",str(image),"-frames:v","1",str(target)],check=True)
    info = tomllib.loads((source.parents[1]/"META-INF/mods.toml").read_text(encoding="utf-8"))
    (game/"source.json").write_text(json.dumps({"source":"Isle of Berk 1.1.0","authors":info["mods"][0]["authors"],"license":info["license"],"empty_audio_files":skipped},indent=2),encoding="utf-8")


def main():
    if "--berk-port" in sys.argv:
        from import_berk_port import import_breeds
        import_breeds(source.parents[1], blends, game, convert)
        return
    dragons_only = "--dragons-only" in sys.argv
    if not dragons_only: media()
    if "--media-only" in sys.argv:
        return
    if not dragons_only:
        shutil.copytree(source/"textures",game/"textures",dirs_exist_ok=True,ignore=shutil.ignore_patterns("*.bbmodel","*.geo.json","*.psd"))
    eggs = {}
    for f in sorted((source/"geo/dragons").glob("*.geo.json")):
        name = f.name.split(".")[0]
        family = base.get(name,name)
        tex = source/"textures/dragons"/family/(skin.get(name,name)+".png")
        if family=="deadly_nadder":
            tex = game/"deadly_nadder.png"
            composite(source/"textures/dragons"/family/"deadly_nadder.png",source/"textures/dragons"/family/"deadly_nadder_membranes.png",tex)
        else:
            shutil.copyfile(tex,game/(name+".png"))
        skins = []
        folder = source/"textures/dragons"/family
        for variant in sorted(folder.glob("*.png")):
            slug = variant.stem
            if slug == skin.get(name,name) or any(tag in slug for tag in ("equipment","membranes","grogaldr","glow","sleeping","layer","placeholder")):
                continue
            if slug in ("fire","lightning","chest","collar","egg","titan_wing","titanstinger") or (family=="speed_stinger" and ("leader" in slug)!=("leader" in name)):
                continue
            asset = Path("textures/dragons")/family/variant.name
            if family=="deadly_nadder" and (folder/(slug+"_membranes.png")).exists():
                asset = Path("skins")/(family+"_"+slug+".png")
                (game/"skins").mkdir(exist_ok=True)
                composite(variant,folder/(slug+"_membranes.png"),game/asset)
            skins.append(asset.as_posix())
        if name=="speed_stinger":
            first=["textures/dragons/speed_stinger/"+s+".png" for s in ("floutscout","ice_breaker","sweet_sting")]
            skins=first+[s for s in skins if s not in first]
        (game/(name+".skins")).write_text("\n".join(skins)+"\n",encoding="utf-8")
        animfile = source/"animations/dragons"/(("night_fury" if name=="night_light" else family)+".animation.json")
        convert(name,read(f)["minecraft:geometry"][0],tex,read(animfile)["animations"],blends/(name+".blend"),True)
        for t in sorted((source/"textures/egg"/egg_folder.get(family,family)).glob("*.png")):
            eggs[t.stem] = t
    from paint_dragon_skins import bake, pack_model
    bake(source,game)
    for path in sorted((source/"geo/dragons").glob("*.geo.json")):
        name=path.name.split(".")[0]
        model=blends/(name+".blend")
        pack_model(name,model,model,game)
    if dragons_only: return
    for slug,t in eggs.items():
        size = struct.unpack(">II",t.read_bytes()[16:24])
        scale = {(16,16):"small",(64,32):"large",(64,33):"medium"}[size]
        f = next((source/"geo").rglob(scale+"_egg_model.geo.json"))
        convert(slug,read(f)["minecraft:geometry"][0],t,{},blends/"eggs"/(slug+".blend"),egg=True)
    for f in sorted((source/"geo/projectiles").glob("*.geo.json")) if (source/"geo/projectiles").is_dir() else sorted((source/"geo/projectile").glob("*.geo.json")):
        slug = f.name.split(".geo")[0]
        anim = {"fury.bolt":"fury_bolt","projectile.medium":"projectile.medium"}.get(slug)
        tex = "night_fury_blast" if slug=="fury.bolt" else "fireball"
        convert(slug,read(f)["minecraft:geometry"][0],source/"textures/projectile"/(tex+".png"),
                read(next((source/"animations").rglob(anim+".animation.json")))["animations"] if anim else {},
                blends/"projectiles"/(slug+".blend"))
        bpy.ops.export_scene.gltf(filepath=str(game/(slug+".glb")),export_format="GLB")


def composite(base_image,layer_image,target):
    a = bpy.data.images.load(str(base_image))
    b = bpy.data.images.load(str(layer_image))
    import numpy as np
    data = np.array(a.pixels[:]).reshape(-1,4)
    top = np.array(b.pixels[:]).reshape(-1,4)
    alpha = top[:,3:4]
    data[:,:3] = top[:,:3]*alpha + data[:,:3]*(1-alpha)
    data[:,3] = np.maximum(data[:,3],top[:,3])
    a.pixels.foreach_set(data.flatten().astype("float32"))
    a.filepath_raw = str(target)
    a.file_format = "PNG"
    a.save()


if __name__ == "__main__":
    main()


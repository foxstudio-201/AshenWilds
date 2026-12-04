"""Convert a humanoid FBX to a self-contained animated player GLB with Blender."""
import bisect
import json
import struct
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector


def bone_key(name):
    return ''.join(c for c in name.rsplit(':', 1)[-1].lower().removeprefix('mixamorig') if c.isalnum())


def humanoid_names():
    names = {}
    def add(target, *aliases):
        for alias in (target, *aliases):
            names[bone_key(alias)] = target
    add('pelvis', 'Hips')
    add('spine_01', 'Spine')
    add('spine_02', 'Chest', 'Spine2')
    add('neck')
    add('head')
    for side, word in [('L', 'Left'), ('R', 'Right')]:
        for joint, aliases in [('clavicle', ['shoulder']), ('upperarm', ['arm']),
                              ('forearm', ['elbow', 'forearm']), ('hand', ['wrist', 'hand']),
                              ('thigh', ['leg', 'upleg']), ('shin', ['knee', 'leg']),
                              ('foot', ['ankle', 'foot']), ('ball', ['toe', 'toebase'])]:
            add(joint + '.' + side, *(word + a for a in aliases))
        add('eye.' + side, word + 'eye', 'eye_' + side)
    return names


def unpack_glb(path):
    raw = path.read_bytes()
    length, tag = struct.unpack_from('<I4s', raw, 12)
    assert tag == b'JSON'
    return json.loads(raw[20:20 + length]), bytearray(raw[28 + length:])


def save_glb(path, doc, data):
    data.extend(bytes(-len(data) % 4))
    doc['buffers'] = [{'byteLength': len(data)}]
    header = json.dumps(doc, ensure_ascii=False, separators=(',', ':')).encode('utf8')
    header += b' ' * (-len(header) % 4)
    path.write_bytes(struct.pack('<4sIII4s', b'glTF', 2, 28 + len(header) + len(data), len(header), b'JSON')
                     + header + struct.pack('<I4s', len(data), b'BIN\0') + data)


def rotation(values):
    return Quaternion((values[3], *values[:3])).normalized()


def xyzw(q):
    return (q.x, q.y, q.z, q.w)


def skeleton(doc):
    nodes = doc['nodes']
    order = doc['skins'][0]['joints']
    parents = {child: k for k in order for child in nodes[k].get('children', []) if child in order}
    local = {k: (Vector(nodes[k].get('translation', (0, 0, 0))),
                 rotation(nodes[k].get('rotation', (0, 0, 0, 1)))) for k in order}
    def world(locals_):
        pos, rot = {}, {}
        for k in order:
            p = parents.get(k)
            v, q = locals_[k]
            pos[k] = v if p is None else pos[p] + rot[p] @ v
            rot[k] = q if p is None else rot[p] @ q
        return pos, rot
    return order, parents, local, world


def add_game_motion(path, template):
    doc, binary = unpack_glb(path)
    ref, source = unpack_glb(template)
    if len(doc.get('skins', [])) != 1:
        raise ValueError('Expected one shared skeleton')
    order, parents, local, world = skeleton(doc)
    if len(order) > 255:
        raise ValueError('Skin exceeds 255 deform bones')
    ref_order, _, ref_local, ref_world = skeleton(ref)
    pos, rot = world(local)
    rp, rr = ref_world(ref_local)
    target_names = {doc['nodes'][i]['name']: i for i in order}
    ref_names = {ref['nodes'][i]['name']: i for i in ref_order}
    mapped = {i: ref_names[n] for n, i in target_names.items() if n in ref_names}
    # Match the longitudinal axes of the two limbs. This places A/T-pose arms
    # at the gameplay neutral angle without changing the imported mesh or bind pose.
    child = {'pelvis': 'spine_01', 'spine_01': 'spine_02', 'spine_02': 'neck', 'neck': 'head'}
    for side in ('.L', '.R'):
        for a, b in [('upperarm','forearm'), ('forearm','hand'), ('thigh','shin'), ('shin','foot'), ('foot','ball')]:
            child[a+side] = b+side
    correction = {}
    for name, i in target_names.items():
        if i not in mapped:
            continue
        n = child.get(name)
        align = Quaternion()
        if n in target_names:
            align = (pos[target_names[n]]-pos[i]).rotation_difference(rp[ref_names[n]]-rp[mapped[i]])
        elif name.startswith('hand.'):
            parent = parents.get(i)
            if parent in mapped:
                align = (pos[i]-pos[parent]).rotation_difference(rp[mapped[i]]-rp[mapped[parent]])
        correction[i] = rr[mapped[i]].inverted() @ align @ rot[i]
    hip = target_names['pelvis']
    scale = (pos[target_names['head']]-pos[hip]).length / (rp[ref_names['head']]-rp[mapped[hip]]).length

    def read(index):
        acc = ref['accessors'][index]
        view = ref['bufferViews'][acc['bufferView']]
        dims = {'SCALAR':1, 'VEC3':3, 'VEC4':4}[acc['type']]
        fmt = struct.Struct('<' + 'f'*dims)
        offset = view.get('byteOffset',0) + acc.get('byteOffset',0)
        return [fmt.unpack_from(source, offset+i*view.get('byteStride',fmt.size)) for i in range(acc['count'])]

    def write(values, kind):
        binary.extend(bytes(-len(binary)%4))
        offset = len(binary)
        values = list(values)
        fmt = struct.Struct('<' + 'f'*len(values[0]))
        for v in values:
            binary.extend(fmt.pack(*v))
        view = len(doc['bufferViews'])
        doc['bufferViews'].append({'buffer':0, 'byteOffset':offset, 'byteLength':len(binary)-offset})
        acc = {'bufferView':view,'componentType':5126,'count':len(values),'type':kind}
        if kind=='SCALAR':
            acc.update(min=list(values[0]),max=list(values[-1]))
        doc['accessors'].append(acc)
        return len(doc['accessors'])-1

    doc['animations'] = []
    for clip in ref['animations']:
        tracks, times = [], set()
        for ch in clip['channels']:
            target = ch['target']
            if target['path'] not in ('rotation','translation'): continue
            s = clip['samplers'][ch['sampler']]
            ts = [t[0] for t in read(s['input'])]
            values = [(rotation(v) if target['path']=='rotation' else Vector(v)) for v in read(s['output'])]
            tracks.append((target['node'],target['path'],ts,values))
            times.update(ts)
        times = sorted(times)
        output = {i:[] for i in mapped}
        positions = []
        for t in times:
            frame = dict(ref_local)
            for node, channel, ts, values in tracks:
                k = max(0,bisect.bisect_right(ts,t)-1)
                v,q = frame[node]
                frame[node] = (v,values[k]) if channel=='rotation' else (values[k],q)
            sp,sr = ref_world(frame)
            wr = {}
            for i in order:
                p = parents.get(i)
                parent_rot = wr[p] if p is not None else Quaternion()
                if i not in mapped:
                    wr[i] = parent_rot @ local[i][1]
                    continue
                wr[i] = sr[mapped[i]] @ correction[i]
                q = parent_rot.inverted() @ wr[i]
                if output[i] and q.dot(rotation(output[i][-1]))<0: q.negate()
                output[i].append(xyzw(q))
                if i==hip:
                    positions.append(tuple(local[i][0] + parent_rot.inverted() @ ((sp[mapped[i]]-rp[mapped[i]])*scale)))
        samplers,channels = [],[]
        time = write(((t,) for t in times),'SCALAR')
        for i,channel,values in [(i,'rotation',vs) for i,vs in output.items()] + [(hip,'translation',positions)]:
            channels.append({'sampler':len(samplers),'target':{'node':i,'path':channel}})
            samplers.append({'input':time,'interpolation':'LINEAR','output':write(values,'VEC4' if channel=='rotation' else 'VEC3')})
        doc['animations'].append({'name':clip['name'],'channels':channels,'samplers':samplers})
    save_glb(path, doc, binary)


def convert(src, destination, template):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(src), use_anim=False, use_image_search=False)
    rigs = [o for o in bpy.context.scene.objects if o.type=='ARMATURE']
    if len(rigs)!=1: raise ValueError('Expected one humanoid armature')
    rig = rigs[0]
    meshes = [o for o in bpy.context.scene.objects if o.type=='MESH' and o.find_armature()==rig]
    if not meshes: raise ValueError('No rigged meshes')
    aliases = humanoid_names()
    for side, word in [('L','Left'),('R','Right')]:
        # MMD calls the femur "leg"; Mixamo calls the tibia "Leg".
        if any(bone_key(b.name)==bone_key(word+' knee') for b in rig.data.bones):
            aliases[bone_key(word+' leg')] = 'thigh.'+side
    names = {b.name: aliases[bone_key(b.name)] for b in rig.data.bones if bone_key(b.name) in aliases}
    required = {'head','pelvis','spine_01','spine_02','neck'} | {j+s for j in ('upperarm','forearm','hand','thigh','shin','foot') for s in ('.L','.R')}
    if required-set(names.values()) or len(set(names.values()))!=len(names):
        raise ValueError('Ambiguous or unrecognized humanoid bones: '+str(sorted(required-set(names.values()))))
    for old,new in names.items():
        rig.data.bones[old].name=new

    root = src.parent.parent if src.parent.name.lower()=='source' else src.parent
    pictures = {}
    for p in root.rglob('*'):
        if p.is_file() and p.suffix.lower() in ('.jpg','.jpeg','.png','.tga','.bmp'):
            pictures.setdefault(p.name.casefold(), p)
    for image in bpy.data.images:
        if image.packed_file or not image.filepath: continue
        filename=Path(image.filepath.replace('\\','/')).name
        picture=pictures.get(filename.casefold())
        if picture is None: raise ValueError('Missing texture: '+filename)
        image.filepath=str(picture)
        image.reload()
        if not image.has_data: raise ValueError('Cannot read texture: '+filename)
        image.pack()

    # glTF joint animation uses the skeleton root's coordinate space. Bake
    # object transforms so meshes and joint positions share the same space.
    transforms = {o:o.matrix_world.copy() for o in [rig,*meshes]}
    for o,matrix in transforms.items():
        o.parent=None
        o.data.transform(matrix,shape_keys=True) if o.type=='MESH' else o.data.transform(matrix)
        o.matrix_world=Matrix.Identity(4)
    for o in meshes:
        o.parent=rig
        o.animation_data_clear()
    rig.animation_data_clear()
    for b in rig.pose.bones: b.matrix_basis=Matrix.Identity(4)
    bpy.ops.object.select_all(action='DESELECT')
    for o in [rig,*meshes]: o.select_set(True)
    dest=destination
    bpy.ops.export_scene.gltf(filepath=str(dest),export_format='GLB',use_selection=True,export_animations=False,
                              export_morph=True,export_morph_normal=False,export_yup=True,
                              export_all_influences=False,export_texcoords=True)
    add_game_motion(dest,template)


if __name__=='__main__':
    src, out, template = map(Path,sys.argv[sys.argv.index('--')+1:])
    try:
        convert(src,out,template)
    except Exception as error:
        (out.parent/'error.txt').write_text(str(error).splitlines()[0][:200],encoding='utf8')
        raise

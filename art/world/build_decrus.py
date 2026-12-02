from pathlib import Path
import math

import bpy
import numpy as np


root = Path(__file__).resolve().parents[2]
models = root / 'assets/models/decrus'
textures = root / 'assets/textures/decrus'
models.mkdir(parents=True, exist_ok=True)
textures.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0


def noise(x, y, z, seed):
    i, j, k = np.floor(x), np.floor(y), np.floor(z)
    u, v, w = x-i, y-j, z-k
    u, v, w = (a*a*(3-2*a) for a in (u, v, w))
    value = np.zeros_like(x)
    for dz in (0, 1):
        for dy in (0, 1):
            for dx in (0, 1):
                h = np.sin((i+dx)*127.1 + (j+dy)*311.7 + (k+dz)*76.3 + seed*19.7)*43758.5453
                value += (h-np.floor(h))*(u if dx else 1-u)*(v if dy else 1-v)*(w if dz else 1-w)
    return value


def fields(x, y, z, seed):
    warp = noise(x*1.6, y*1.6, z*1.6, seed+2)-.5
    broad = noise(2.6*x+warp, 2.6*y+warp*.8, 2.6*z, seed)
    mid = noise(x*6+warp, y*6, z*6, seed+11)
    grain = noise(x*19, y*19, z*19, seed+23)
    return .64*broad+.24*mid+.12*grain, mid, grain


palettes = {
    'cinder': ['282333','5c4953','9f7565','d6a387','f0c997'],
    'ochre': ['503749','9d5450','bc7956','e1a56d','f2d79b'],
    'ice': ['214963','39798a','78b2b1','b5d1bd','f2e5b8'],
    'giant': ['473452','965c55','d59165','e9b982','f7d6a0'],
    'violet': ['382344','613d78','95618a','c78a9f','dfaebb'],
    'moon': ['323344','605d68','8a8790','b9aead','e2d6bf'],
    'sun-gold': ['db5831','fc8c39','ffb94e','ffdb80','fff1bb'],
    'sun-ice': ['5085da','72b6fc','aedcff','d9f3ff','ffffff'],
    'cloud': ['9aaac6','bdccdb','d4dce0','edf0e9','fff4dc'],
    'ring': ['463555','795a84','b48b9b','e2b8ac','f4dcbb'],
}


def ramp(values, colors, stops=None):
    colors = np.array([tuple(bytes.fromhex(c)) for c in colors])/255.
    if stops is None:
        stops = np.linspace(.12, .88, len(colors))
    return np.stack([np.interp(values, stops, colors[:, i]) for i in range(3)], -1)


def write_map(name, rgb, linear=False):
    h, w, _ = rgb.shape
    image = bpy.data.images.new(name, width=w, height=h, alpha=False)
    image.colorspace_settings.name = 'Non-Color' if linear else 'sRGB'
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[:, :, :3] = rgb
    image.pixels.foreach_set(rgba.ravel())
    image.filepath_raw = str(textures / (name+'.png'))
    image.file_format = 'PNG'
    image.save()
    image.pack()
    return image


def material(name, kind, seed):
    u, v = np.meshgrid((np.arange(256)+.5)/256., (np.arange(128)+.5)/128.)
    lat, lon = (v-.5)*np.pi, (u-.5)*2*np.pi
    x, y, z = np.cos(lat)*np.cos(lon), np.cos(lat)*np.sin(lon), np.sin(lat)
    elevation, mid, grain = fields(x, y, z, seed)
    rough = .7+.23*grain
    metal = .02+.02*mid
    if kind=='earth':
        rgb = ramp(elevation, ['0b284d','174774','19799e','47b9b5','f2cf91','5b995b','377752','697f53','a49879','e4dfd0'],
                   [.12,.29,.412,.474,.495,.504,.548,.60,.664,.748])
        snow = np.clip((abs(z)-.83+(mid-.50)*.27)*12, 0, 1)[..., None]
        rgb = rgb*(1-snow)+np.array([.82,.91,.94])*snow
        rough = np.where(elevation<.488,.20+.12*grain,rough)
    else:
        value = elevation
        if kind=='giant':
            value = .49+.22*np.sin(19*z+3*mid)+.12*np.sin(51*z+2*mid)+.30*(grain-.5)
        if kind=='ring':
            value = .5+.22*np.sin(54*v)+.12*np.sin(210*v)+.14*(grain-.5)
        if kind in ('ochre','violet','moon','cinder'):
            rng = np.random.default_rng(seed)
            for _ in range(26):
                center = rng.normal(size=3)
                center /= np.linalg.norm(center)
                radius = rng.uniform(.045,.23)
                d = np.sqrt(np.maximum(0,2-2*(x*center[0]+y*center[1]+z*center[2])))/radius
                value = value-.13*np.clip(1-d,0,1)+.14*np.exp(-((d-1)*7)**2)
        rgb = ramp(np.round(value*46)/46, palettes[kind])
    color = write_map(name+'_base', np.clip(rgb*(.94+.12*grain[...,None]),0,1))
    packed = write_map(name+'_mr', np.stack([np.ones_like(x),rough,metal],-1),True)
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    bsdf = nodes.get('Principled BSDF')
    def tex(image):
        node=nodes.new('ShaderNodeTexImage')
        node.image=image
        node.interpolation='Closest'
        return node.outputs['Color']
    links.new(tex(color),bsdf.inputs['Base Color'])
    split = nodes.new('ShaderNodeSeparateColor')
    links.new(tex(packed),split.inputs['Color'])
    links.new(split.outputs['Green'],bsdf.inputs['Roughness'])
    links.new(split.outputs['Blue'],bsdf.inputs['Metallic'])
    if kind.startswith('sun-'):
        links.new(bsdf.inputs['Base Color'].links[0].from_socket,bsdf.inputs['Emission Color'])
        bsdf.inputs['Emission Strength'].default_value=1.
    return mat


def mesh_object(name, vertices, quads, uv, mat):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(vertices.tolist(),[],quads.tolist())
    mesh.update()
    mesh.uv_layers.new(name='Surface').data.foreach_set('uv',np.asarray(uv,dtype=np.float32).ravel())
    obj=bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(mat)
    return obj


def sphere(name, kind, seed, resolution):
    span=resolution+4
    coords=np.arange(-span,span+1)
    xx,yy,zz=np.meshgrid(coords,coords,coords,indexing='ij')
    length=np.sqrt(xx*xx+yy*yy+zz*zz)
    safe=np.maximum(length,1)
    x,y,z=xx/safe,yy/safe,zz/safe
    h,mid,grain=fields(x,y,z,seed)
    radius=np.ones_like(h)*resolution
    if kind=='earth': radius+=np.maximum(h-.494,0)*resolution*.23
    if kind=='moon': radius*=.93+.15*(h-.5)-.08*y*y
    filled=length<=radius
    if kind=='cloud':
        storm=noise(x*4+np.sin(z*6),y*4,z*7+mid,seed)
        filled=(length<=resolution+.65)&(length>resolution-.7)&(storm+.21*(grain-.5)>.60)
    faces=[]
    for axis in range(3):
        for sign in (-1,1):
            surface=filled & ~np.roll(filled,-sign,axis=axis)
            cells=np.column_stack(np.nonzero(surface))-span
            a,b=(axis+1)%3,(axis+2)%3
            offsets=np.zeros((4,3),dtype=int)
            offsets[:,axis]=sign
            offsets[:,a]=[-1,1,1,-1]
            offsets[:,b]=[-1,-1,1,1]
            if sign<0:offsets=offsets[::-1]
            faces.append(cells[:,None,:]*2+offsets[None,:,:])
    pts=np.concatenate(faces)
    vertices,indices=np.unique(pts.reshape(-1,3),axis=0,return_inverse=True)
    uvx=np.arctan2(pts[:,:,1],pts[:,:,0])/(2*np.pi)+.5
    uvx+=((np.ptp(uvx,axis=1)>.5)[:,None] & (uvx<.5))
    uvy=np.arcsin(pts[:,:,2]/np.linalg.norm(pts,axis=2))/np.pi+.5
    return mesh_object(name,vertices/(2*resolution),indices.reshape(-1,4),np.stack([uvx,uvy],-1),material(name,kind,seed))


def ring(name, tilt, angle, mat):
    points=[];faces=[];uv=[]
    for inner,outer in ((1.23,1.38),(1.41,1.68),(1.73,1.80)):
        offset=len(points)
        for i in range(129):
            theta=i*math.tau/128
            for r in (inner,outer):
                x,y=r*math.cos(theta),r*math.sin(theta)
                cy=y*math.cos(tilt)
                points.append((x*math.cos(angle)-cy*math.sin(angle),x*math.sin(angle)+cy*math.cos(angle),y*math.sin(tilt)))
        for i in range(128):
            j=offset+2*i
            faces.append([j,j+1,j+3,j+2])
            uv.extend([(i/128,(inner-1.2)/.65),(i/128,(outer-1.2)/.65),((i+1)/128,(outer-1.2)/.65),((i+1)/128,(inner-1.2)/.65)])
    return mesh_object(name,np.asarray(points),np.asarray(faces),uv,mat)


catalog=[('primary','sun-gold',21,18),('companion','sun-ice',45,16),
         ('cinder','cinder',12,13),('ochre','ochre',93,16),('rime','ice',37,18),
         ('giant','giant',52,23),('eaturm-12','earth',16,30),('vesper','violet',75,21),
         ('satellite-a','moon',44,10),('satellite-b','moon',79,11),('satellite-c','moon',15,9)]
for idx,(name,kind,seed,res) in enumerate(catalog):
    objects=[sphere(name,kind,seed,res)]
    if kind=='earth':
        clouds=sphere('Eaturm clouds','cloud',133,28)
        clouds.scale=(1.055,)*3
        objects.append(clouds)
    if kind=='violet':
        bands=material('Vesper rings','ring',29)
        objects.extend([ring('Outer dust belt',.32,.3,bands),ring('Inclined dust belt',-.69,1.35,bands)])
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects:obj.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
    bpy.ops.export_scene.gltf(filepath=str(models/(name+'.glb')),use_selection=True,export_format='GLB',export_yup=True)
    for obj in objects:obj.location.x=(idx%4)*4.5;obj.location.y=(idx//4)*4
bpy.ops.object.select_all(action='DESELECT')
bpy.ops.wm.save_as_mainfile(filepath=str(root/'art/world/Decrus-024.blend'),compress=True)

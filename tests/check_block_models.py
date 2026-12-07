"""Run with Blender -b --python-exit-code 1 -P tests/check_block_models.py -- [asset root]."""
from pathlib import Path
import sys
import json
import struct
import bpy
from mathutils import Vector

args=sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
assets=Path(args[0]).resolve() if args else Path(__file__).resolve().parents[1]/"assets"
blocks=assets/"models/blocks"
ids=(blocks/"catalog.txt").read_text().split()
assert len(ids)==len(set(ids)) and set(ids)=={p.stem for p in blocks.glob("*.glb")}
grasses={e["id"]:e["height"] for e in json.loads((assets.parent/"art/world/grass_species.json").read_text("utf-8"))}
assert grasses.keys()<=set(ids)
all_tiles=set()
def ring(points):
    center=[(min(p[i] for p in points)+max(p[i] for p in points))*.5 for i in (0,1)]
    width=max(p[0] for p in points)-min(p[0] for p in points)
    return {(round((x-center[0])/width,5),round((y-center[1])/width,5)) for x,y in points}

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(blocks/"log.glb"))
log=bpy.context.selected_objects[0]
log_profile=ring([(v.co.x,v.co.y) for v in log.data.vertices if abs(v.co.z)<1.e-5])
cactus_texture=(assets/"textures/world/foliage/Plants/Cactus1_Texture.png").read_bytes()
for id_ in ids:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(blocks/(id_+".glb")))
    meshes=[obj for obj in bpy.context.scene.objects if obj.type=="MESH"]
    assert meshes and all(obj.data.uv_layers.active for obj in meshes),id_
    pts=[obj.matrix_world@Vector(p) for obj in meshes for p in obj.bound_box]
    if id_.startswith("cactus_"):
        assert len(meshes)==1,id_
        points=[meshes[0].matrix_world@v.co for v in meshes[0].data.vertices]
        for z in ([0,1] if id_=="cactus_stem" else [0,.54] if id_=="cactus_crown" else [1]):
            assert ring([(v.x,v.y) for v in points if abs(v.z-z)<1.e-5])==log_profile,id_
        if id_=="cactus_arm":
            assert ring([(v.y,v.z) for v in points if abs(v.x+.74)<1.e-5])==log_profile,id_
        if id_!="cactus_crown":
            assert abs(max(v.z for v in points)-1)<1.e-5,id_
    elif id_ in ("oak_bough","buttress_root"):
        # These legacy models attach from the trunk side. The root penetrates soil.
        assert -.25 < min(p.z for p in pts) < .25 and max(p.z for p in pts) > .6,id_
    elif id_=="torch_wall":
        points=[obj.matrix_world@vertex.co for obj in meshes for vertex in obj.data.vertices]
        assert abs(max(p.y for p in points)-.5)<1.e-5
        assert any(obj.name.startswith("Socket arm") for obj in meshes)
        assert any(obj.name.startswith("Wall socket collar") for obj in meshes)
        assert min(p.y for p in points if p.z>.78)<.13
    elif id_!="leaf_block" and not id_.startswith("tree_link_"):
        assert abs(min(p.z for p in pts))<1.e-5,(id_,"base above/below placement pivot")
    if id_ in grasses:
        corners=[obj.matrix_world@v.co for obj in meshes for v in obj.data.vertices]
        assert len(meshes)>=4 and abs(max(v.z for v in corners)-grasses[id_])<1.e-4,id_
    for obj in meshes:
        assert all(p.area>0 for p in obj.data.polygons),id_
        if id_ in ("leaf_block","oak","pine"):
            cards=[p for p in obj.data.polygons if obj.material_slots[p.material_index].name in ("leaves","needles")]
            assert cards and any(max(abs(v) for v in p.normal)<.98 for p in cards),(id_,"missing angled foliage")
        if id_=="leaf_block":
            assert len(cards)>=8 and len(obj.data.vertices)>=12,id_
            assert min(p.z for p in pts)<.5<max(p.z for p in pts),id_
        if id_ in ('wildflower','fern'):
            assert len(obj.data.polygons)>20 and min(obj.dimensions)>.15,id_
        for slot in obj.material_slots:
            tex=[node.image for node in slot.material.node_tree.nodes if node.type=="TEX_IMAGE"]
            assert tex,(id_,slot.name)
            for im in tex:
                path=Path(bpy.path.abspath(im.filepath)).resolve()
                assert im.packed_file or (path.parent==assets/"textures/world/tiles" and path.exists()),(id_,path)
                if id_.startswith("cactus_"):
                    assert im.packed_file and bytes(im.packed_file.data)==cactus_texture,id_
                    assert tuple(im.size)==struct.unpack_from(">II",cactus_texture,16),id_
                else:
                    assert tuple(im.size)==(128,128),(id_,path,tuple(im.size))
                if path.stem in ("leaves","needles"):
                    alpha=im.pixels[3::4]
                    coverage=sum(a>.4 for a in alpha)/len(alpha)
                    assert all(alpha[y*128+x]==0 for x in (0,127) for y in (0,127)),path
                    assert .52<coverage<.90 and not slot.material.use_backface_culling,(id_,path,coverage)
                if id_ in grasses:
                    assert im.packed_file and not slot.material.use_backface_culling
                    assert any(a==0 for a in im.pixels[3::4]) and any(a==1 for a in im.pixels[3::4])
                all_tiles.add(path.name)
assert {"wildflower.png","fern.png","bark.png","needles.png","grass.png"}<=all_tiles
print(f"Passed Blender import, pivot, geometry, UVs and material images for {len(ids)} block models and {len(all_tiles)} tiles.")

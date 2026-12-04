"""Box-project each body segment into its painted 32-pixel swatch."""
def body_uv(mesh, name, transform):
    from mathutils import Vector
    uv = mesh.uv_layers.active or mesh.uv_layers.new(name="Atlas")
    coords = [transform @ v.co for v in mesh.vertices]
    low = list(map(min,zip(*coords)))
    span = [max(.00001,hi-lo) for hi,lo in zip(map(max,zip(*coords)),low)]
    normal_matrix = transform.to_3x3().inverted_safe().transposed()
    part = name.lower()
    for poly in mesh.polygons:
        normal = (normal_matrix @ poly.normal).normalized()
        axis = max(range(3),key=lambda k:abs(normal[k]))
        front = axis==1 and normal.y<0
        if part in ("head","dau"): tile = 1 if front else 2
        elif part.startswith("tai"): tile = 4
        elif part=="co": tile = 3
        elif part=="nguc" or part=="than_tren": tile = 14 if front else 16
        elif part=="than_giua" or part=="than_duoi": tile = 15
        elif "tay" in part: tile = 9 if "ban" in part else 17
        elif "dui" in part or "cang_chan" in part: tile = 19
        elif "chan" in part: tile = 13 if normal.z<-.7 else 12
        else: tile = 0
        for loop in poly.loop_indices:
            p = coords[mesh.loops[loop].vertex_index]
            xyz = [(p[k]-low[k])/span[k] for k in range(3)]
            u,v = (xyz[1],xyz[2]) if axis==0 else (xyz[0],xyz[2]) if axis==1 else (xyz[0],xyz[1])
            if (axis==0 and normal.x<0) or (axis==1 and normal.y>0): u=1-u
            uv.data[loop].uv=((tile%8+(.5+31*u)/32)/8,1-(tile//8+(.5+31*(1-v))/32)/4)


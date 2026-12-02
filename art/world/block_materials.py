MINERAL_ROUGHNESS = {
    "copper": .38, "iron": .57, "tin": .34, "silver": .23, "cobalt": .42,
    "sunstone": .32, "moonquartz": .18, "starveil": .21, "ember": .67,
    "malachite": .44, "pyrite": .27, "garnet": .30, "verdantite": .33,
    "azurglass": .14, "duskrose": .39, "coal": .85,
}


def roughness(name):
    if name.startswith("mineral_"):
        return MINERAL_ROUGHNESS[name.removeprefix("mineral_")]
    return {"river_water": .12, "bronze": .4, "lantern": .3,
            "Painted ash, black iron, bronze and linen": .5}.get(name, 1.)


def unwrap_host(mesh):
    uv = mesh.uv_layers.active
    for face in mesh.polygons:
        normal = face.normal
        for loop in face.loop_indices:
            x, y, z = mesh.vertices[mesh.loops[loop].vertex_index].co
            if abs(normal.z) > .5:
                u, v = x, y if normal.z > 0 else -y
            elif abs(normal.x) > .5:
                u, v = y if normal.x > 0 else -y, z
            else:
                u, v = -x if normal.y > 0 else x, z
            uv.data[loop].uv = (u + .5, v + .5)

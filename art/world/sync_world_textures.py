from collections import deque
from io import BytesIO
from pathlib import Path, PurePosixPath
from tempfile import NamedTemporaryFile
from zipfile import ZipFile
import argparse
import json
import os
import struct

from PIL import Image

from import_hytale_media import TILES
from paint_realm import pack_atlas


def texture_refs(value):
    if isinstance(value, dict):
        for child in value.values():
            yield from texture_refs(child)
    elif isinstance(value, list):
        for child in value:
            yield from texture_refs(child)
    elif isinstance(value, str) and value.lower().endswith(".png"):
        yield "Common/" + value


def source_files(archive):
    names = archive.namelist()
    files = {p for p in names if p.startswith(("Common/BlockTextures/", "Common/Blocks/Foliage/")) and p.lower().endswith(".png")}
    items = {PurePosixPath(p).stem: p for p in names if p.startswith("Server/Item/Items/") and p.endswith(".json")}
    pending = [p for p in names if p.startswith("Server/Item/Items/Plant/") and p.endswith(".json")]
    visited = set()
    while pending:
        item = pending.pop()
        if item in visited:
            continue
        visited.add(item)
        definition = json.loads(archive.read(item))
        files.update(texture_refs(definition.get("BlockType", {})))
        if definition.get("Parent"):
            pending.append(items[definition["Parent"]])
    return sorted(files)


def library_path(source):
    path = PurePosixPath(source).relative_to("Common")
    if not path.parts or any(part in ("..", ".") or ":" in part or "\\" in part for part in path.parts):
        raise ValueError(f"Invalid texture path: {source}")
    if path.parts[0] == "BlockTextures":
        return Path("blocks", *path.parts[1:])
    if path.parts[:2] == ("Blocks", "Foliage"):
        return Path("foliage", *path.parts[2:])
    return Path("foliage", "Shared", *path.parts)


def png(image):
    data = BytesIO()
    image.save(data, "PNG", optimize=True)
    return data.getvalue()


def write_changed(path, data):
    if path.is_file() and path.read_bytes() == data:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=path.parent, delete=False) as output:
        pending = Path(output.name)
        try:
            output.write(data)
        except BaseException:
            output.close()
            pending.unlink(missing_ok=True)
            raise
    try:
        os.replace(pending, path)
    finally:
        pending.unlink(missing_ok=True)
    return True


def opaque_patch(source, bounds):
    image = source.crop(bounds)
    pixels = image.load()
    queue = deque((x,y) for y in range(image.height) for x in range(image.width) if pixels[x,y][3] == 255)
    if not queue:
        raise ValueError(f"Empty UV patch at {bounds}")
    while queue:
        x,y = queue.popleft()
        for i,j in ((x-1,y),(x+1,y),(x,y-1),(x,y+1)):
            if 0 <= i < image.width and 0 <= j < image.height and pixels[i,j][3] != 255:
                pixels[i,j] = pixels[x,y]
                queue.append((i,j))
    return image


def runtime_plants(textures):
    sources = {
        "leaves": ("Leaves/Ball_Textures/Oak.png", (8,10,56,58)),
        "needles": ("Leaves/PineShape_NSEW_Textures/Pine.png", (0,0,42,41)),
        "fern": ("Grass/Fern_Texture.png", (0,9,11,32)),
        "wildflower": ("Flowers/Chrysanthemum_Texture.png", (0,2,41,30)),
        "marsh_reed": ("Plants/Reeds_Textures/Reeds_Marsh.png", (0,17,32,64)),
        "pondweed": ("Water/Seaweed_Green.png", (1,15,31,64)),
    }
    patches = {
        "wildflower": [((10,7,18,22),(35,86,55,115)), ((23,8,31,22),(59,105,67,114)),
                      ((10,23,18,30),(16,50,32,62)), ((1,23,9,30),(48,11,63,24)),
                      ((19,23,27,30),(65,18,73,26))],
        "marsh_reed": [((11,32,21,63),(18,24,81,120)), ((14,17,19,32),(91,19,111,41))],
        "pondweed": [((2,16,15,62),(18,21,97,122))],
    }
    for name,(source,card) in sources.items():
        with Image.open(textures/"foliage"/source) as original:
            image = original.convert("RGBA")
        tile = image.crop(card).resize((128,128), Image.Resampling.NEAREST)
        for bounds,uv in patches.get(name, []):
            patch = opaque_patch(image,bounds)
            tile.paste(patch.resize((uv[2]-uv[0],uv[3]-uv[1]), Image.Resampling.NEAREST), uv[:2])
        yield name,tile


def embedded_tile(model, name, tile):
    data = model.read_bytes()
    json_size, = struct.unpack_from("<I", data, 12)
    document = json.loads(data[20:20+json_size])
    start = 28+json_size
    image, = (img for img in document["images"] if img.get("name") == name and img.get("mimeType") == "image/png")
    views = document["bufferViews"]
    view = views[image["bufferView"]]
    offset = view.get("byteOffset",0)
    old_size = view["byteLength"]
    if data[start+offset:start+offset+old_size] == tile:
        return data
    buffer = data[start:start+document["buffers"][0]["byteLength"]]
    old_end = offset+old_size
    tail_start = min((v.get("byteOffset",0) for v in views if v.get("byteOffset",0) >= old_end), default=len(buffer))
    replacement = tile + bytes((-len(tile))%4)
    binary = buffer[:offset] + replacement + buffer[tail_start:]
    for other in views:
        if other.get("byteOffset",0) >= tail_start:
            other["byteOffset"] += offset+len(replacement)-tail_start
    view["byteLength"] = len(tile)
    document["buffers"][0]["byteLength"] = len(binary)
    header = json.dumps(document,separators=(",",":")).encode("utf-8")
    header += b" "*(-len(header)%4)
    binary += bytes(-len(binary)%4)
    return (struct.pack("<4sIII4s",b"glTF",2,28+len(header)+len(binary),len(header),b"JSON") + header
            + struct.pack("<I4s",len(binary),b"BIN\0") + binary)


def sync(source, assets):
    world = assets/"textures/world"
    tiles_dir = world/"tiles"
    if source:
        with ZipFile(source) as archive:
            sources = source_files(archive)
            destinations = {library_path(p):p for p in sources}
            if len(destinations) != len(sources):
                raise ValueError("Multiple source textures map to the same destination")
            changed = sum(write_changed(world/rel,archive.read(path)) for rel,path in destinations.items())
            print(f"{len(sources)} source PNGs ({changed} updated).")
    tiles = dict(runtime_plants(world))
    for name,original in TILES.values():
        with Image.open(world/"blocks"/(original+".png")) as image:
            tiles[name] = image.convert("RGBA").resize((128,128), Image.Resampling.NEAREST)
    for name,image in tiles.items():
        write_changed(tiles_dir/(name+".png"), png(image))
    for model,name in (("leaf_block","leaves"),("buttress_root","bark"),("oak_bough","bark")):
        path = assets/"models/blocks"/(model+".glb")
        write_changed(path, embedded_tile(path,name,(tiles_dir/(name+".png")).read_bytes()))
    write_changed(tiles_dir/"realm_atlas.png", png(pack_atlas(tiles_dir)))
    print(f"{len(tiles)} runtime tiles, 3 embedded materials and realm atlas verified.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path, nargs="?", help="Optional source archive to refresh the world library before baking")
    parser.add_argument("--assets", type=Path, default=Path(__file__).resolve().parents[2]/"assets")
    args = parser.parse_args()
    sync(args.archive, args.assets)

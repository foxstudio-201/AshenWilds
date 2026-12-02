"""Paint the 128 px gameplay tiles and pack them with the shared block artwork."""
import argparse
from pathlib import Path
from random import Random
from PIL import Image, ImageDraw

root = Path(__file__).resolve().parents[2] / "assets/textures/world/tiles"
def pack_atlas(directory):
    atlas = Image.new("RGBA",(512,1024))
    names = (directory/"atlas.txt").read_text("ascii").split()
    if len(names) != 26:
        raise ValueError("Expected 26 base world tiles")
    for slot,name in enumerate(names):
        with Image.open(directory/(name+".png")) as tile:
            if tile.size != (128,128):
                raise ValueError(f"{name}: expected 128 × 128")
            atlas.paste(tile.convert("RGBA"),(slot%4*128,slot//4*128))
    return atlas


def substrate(name,base,shades,rng):
    """Tile edges wrap, including the cut faces of stones and the bands of silt."""
    tile=Image.new('RGB',(32,32),base)
    d=ImageDraw.Draw(tile)
    for i in range(22):
        x,y=rng.randrange(32),rng.randrange(32)
        width=rng.randrange(3,10);rise=rng.randrange(1,4)
        for dx in (-32,0,32):
            for dy in (-32,0,32):
                a,b=x+dx,y+dy
                d.polygon([(a,b),(a+3,b-rise),(a+width,b-rise),(a+width-2,b),(a+2,b+1)],fill=shades[i%len(shades)])
                if i%4==0:d.line((a+3,b-rise,a+width-1,b-rise),fill=shades[-1])
    tile=tile.resize((128,128),Image.Resampling.NEAREST)
    tile.save(root/(name+'.png'),optimize=True)
    return tile

def paint_materials():
    rng=Random(2411)
    substrate('loam',(111,85,70),[(94,70,59),(124,94,73),(135,105,84)],rng)
    substrate('river_sand',(188,171,135),[(171,155,124),(198,181,143),(209,192,155)],rng)
    substrate('wind_snow',(210,220,222),[(187,204,211),(218,228,227),(231,235,230)],rng)
    ore=Image.open(root/'slate.png').convert('RGB').resize((32,32),Image.Resampling.NEAREST)
    d=ImageDraw.Draw(ore)
    for x,y,s in [(7,6,1),(12,13,2),(19,19,1),(25,25,2),(4,23,1)]:
        d.polygon([(x-2,y),(x,y-3*s),(x+2,y-2*s),(x+3,y),(x+1,y+2)],fill=(127,83,56))
        d.line((x-1,y,x,y-2*s,x+2,y-2*s),fill=(205,153,93))
    ore=ore.resize((128,128),Image.Resampling.NEAREST);ore.save(root/'ember_ore.png',optimize=True)
    inset=Image.open(root/'carved.png').convert('RGBA')
    inset.paste(Image.open(root/'bronze.png').resize((82,82),Image.Resampling.NEAREST),(23,23))
    inset.paste(Image.open(root/'coals.png').resize((60,60),Image.Resampling.NEAREST),(34,34))
    inset.save(root/'hearth_grate.png',optimize=True)


if __name__ == "__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--paint",action="store_true",help="Regenerate the procedural soil, sand, snow, ore and hearth tiles before packing")
    if parser.parse_args().paint:
        paint_materials()
    pack_atlas(root).save(root/"realm_atlas.png",optimize=True)

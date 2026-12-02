"""Prepare a local block-texture and sound pack from an installed game's Assets.zip."""
import argparse
import hashlib
import json
import os
import shutil
import tempfile
from io import BytesIO
from pathlib import Path, PurePosixPath
from zipfile import ZipFile
from PIL import Image

TILES = {
    0: ("grass", "Soil_Grass_Sunny"), 1: ("loam", "Soil_Dirt"),
    2: ("cliff", "Rock_Stone"), 3: ("slate", "Rock_Basalt"),
    4: ("river_sand", "Soil_Sand"), 5: ("wind_snow", "Soil_Snow"),
    6: ("bark", "Wood_Trunk_Oak_Side"), 12: ("endgrain", "Wood_Trunk_Oak_Top"),
    13: ("masonry", "Rock_Stone_Brick"), 14: ("votive", "Rock_Basalt_Brick_Ornate"),
    15: ("grass_bank", "Soil_Grass_Sunny_Side"), 17: ("flagstone", "Rock_Stone_Cobble_Top"),
    18: ("carved", "Rock_Stone_Brick_Decorative"), 19: ("ember_ore", "Rock_Basalt_Iron_Cracks"),
    21: ("gravel", "Soil_Gravel"), 22: ("mud", "Soil_Mud"),
}
STEPS = {
    "stone":"Footstep_Stone", "gravel":"Footstep_Gravel", "sand":"Walk_Sand",
    "mud":"Walk_Mud", "loam":"Walk_Dirt", "grass":"Walk_Grass", "snow":"Footstep_Snow",
    "wood":"Walk_Wood", "leaves":"Walk_Leaves_Ground", "metal":"Walk_Metal", "deep":"Footstep_Stone",
    "bedrock":"Footstep_Stone", "pine":"Walk_Leaves_Ground", "shrine":"Footstep_Stone",
    "flagstone":"Footstep_Stone", "carved":"Footstep_Stone",
}
SOUNDS = {
    "ui":"UI_Buttons_Main_Activate_Stereo", "jump":"Player_Jump", "strike":"Stone_Hit",
    "damage":"Player_Hurt", "brush":"Foley_PL_TallGrass_Move", "petals":"Walk_Bush",
    "splash":"Water_Splash_Medium", "stroke":"Swim",
    **{"step_"+name:source for name,source in STEPS.items()}
}
LOOPS = {"wind":"Z1_Wind_Base_Low_Stereo_LOOP", "submerged":"Underwater_Stereo_LOOP"}

MEADOW_SOURCE = "Common/Blocks/Foliage/Plants/Cross_25px_Textures/Grassplant_Dry_GS.png"

def meadow_tile(archive):
    with archive.open(MEADOW_SOURCE) as source:
        sprite=Image.open(source).convert("RGBA")
    sprite=sprite.crop(sprite.getchannel("A").getbbox())
    colors=[]
    for y in range(sprite.height):
        height=1-y/max(1,sprite.height-1)
        for x in range(sprite.width):
            r,g,b,a=sprite.getpixel((x,y))
            light=(.26*r+.62*g+.12*b)/255
            tone=max(0.,min(1.,(light-.44)*1.28+.36*height))
            low,high=(34,65,39),(150,185,79)
            colors.append(tuple(round(lo+(hi-lo)*tone) for lo,hi in zip(low,high))+(a,))
    sprite.putdata(colors)
    tile=Image.new("RGBA",(128,128))
    tile.paste(sprite.resize((120,120),Image.Resampling.NEAREST),(4,8))
    return tile

def install(source, atlas_path, destination):
    if source.is_dir():
        source=source/"install/release/package/game/latest/Assets.zip"
    destination.mkdir(parents=True, exist_ok=True)
    with ZipFile(source) as archive:
        files = [i for i in archive.infolist() if
                 (i.filename.startswith("Common/BlockTextures/") and i.filename.lower().endswith(".png")) or
                 (i.filename.startswith("Common/Sounds/") and i.filename.lower().endswith(".ogg"))]
        digest=hashlib.sha256(Path(__file__).read_bytes()+atlas_path.read_bytes())
        for info in files:
            digest.update(info.filename.encode());digest.update(info.CRC.to_bytes(4,"little"))
        if MEADOW_SOURCE in archive.namelist():
            digest.update(archive.getinfo(MEADOW_SOURCE).CRC.to_bytes(4,"little"))
        token=digest.hexdigest()[:16]
        target=destination/token
        if not target.exists():
            with tempfile.TemporaryDirectory(dir=destination) as temp:
                stage=Path(temp)/"pack";textures=stage/"textures";audio=stage/"audio"
                textures.mkdir(parents=True);audio.mkdir()
                sounds={}
                for info in files:
                    rel=PurePosixPath(info.filename).relative_to("Common")
                    if any(":" in part or "\\" in part or part==".." for part in rel.parts):raise ValueError(rel)
                    local=stage/"library"/Path(*rel.parts);local.parent.mkdir(parents=True,exist_ok=True)
                    with archive.open(info) as inp,local.open("wb") as out:shutil.copyfileobj(inp,out)
                    if rel.parts[0]=="Sounds":sounds.setdefault(rel.stem,[]).append(local)
                atlas=Image.open(atlas_path).convert("RGBA");assert atlas.size==(512,1024)
                for slot,(name,original) in TILES.items():
                    with Image.open(stage/"library/BlockTextures"/(original+".png")) as image:
                        tile=image.convert("RGBA").resize((128,128),Image.Resampling.NEAREST)
                    tile.save(textures/(name+".png"));atlas.paste(tile,(slot%4*128,slot//4*128))
                if MEADOW_SOURCE in archive.namelist():
                    tile=meadow_tile(archive)
                    tile.save(textures/"meadow_grass.png")
                    atlas.paste(tile,(128,256))
                atlas.save(textures/"realm_atlas.png")
                mapping={}
                def use(cue,stem):
                    candidates=sounds.get(stem)
                    if not candidates:raise ValueError("Missing sound: "+stem)
                    original=sorted(candidates)[0];shutil.copyfile(original,audio/(cue+".ogg"))
                    mapping[cue]=original.relative_to(stage/"library").as_posix()
                for cue,stem in SOUNDS.items():
                    for n in range(1,4):
                        take=f"{stem}_{n:02}"
                        if take not in sounds:take=stem if stem in sounds else stem+"_01"
                        use(cue if n==1 else f"{cue}_{n}",take)
                for cue,stem in LOOPS.items():use(cue,stem)
                manifest={"source":str(source),"texture_library":sum(i.filename.startswith("Common/BlockTextures/") for i in files),
                          "sound_library":sum(i.filename.startswith("Common/Sounds/") for i in files),
                          "textures":dict(TILES.values()),"sounds":mapping}
                if MEADOW_SOURCE in archive.namelist():manifest["textures"]["meadow_grass"]=MEADOW_SOURCE
                (stage/"manifest.json").write_text(json.dumps(manifest,ensure_ascii=False,indent=2),"utf-8")
                try:stage.rename(target)
                except FileExistsError:pass
        info=json.loads((target/"manifest.json").read_text("utf-8"))
        print(f"{target}\n{info['texture_library']} block textures, {info['sound_library']} sounds. Mapped {len(info['textures'])} tiles and {len(info['sounds'])} sound files.")
if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source",type=Path,help="Game directory or Assets.zip")
    parser.add_argument("--atlas",type=Path,default=Path(__file__).resolve().parents[2]/"assets/textures/world/tiles/realm_atlas.png")
    parser.add_argument("--destination",type=Path,default=Path(os.environ.get("LOCALAPPDATA",Path.home()))/"AshenWilds/media")
    args=parser.parse_args();install(args.source,args.atlas,args.destination)
